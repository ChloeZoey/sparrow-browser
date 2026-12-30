/* The user's data: export to a zip file or folder (one subfolder per kind, so any can be
 * left out), import of such an export, and import from other browsers. The file work is
 * in tools/userdata.py. An import replaces files the engine holds open, so it is staged
 * and carried out at a restart, before anything is opened; what it replaces is kept in a
 * "before-restore" folder. Included by sparrow.c. */

#include <dlfcn.h>

static const struct { const char *id, *label; } data_parts[] = {
    { "bookmarks", "Bookmarks and favorites" },
    { "settings",  "Settings" },
    { "sites",     "Settings for individual sites" },
    { "lists",     "Your own block lists" },
    { "tabs",      "Open tabs" },
    { "cookies",   "Cookies (they keep you signed in to sites)" },
    { "sitedata",  "Data that sites have stored (local storage, databases)" },
};
#define DATA_PARTS G_N_ELEMENTS(data_parts)

static char *userdata_tool(void) {
    char *dir = g_path_get_dirname(B.self);
    char *p = g_build_filename(dir, "tools", "userdata.py", NULL);
    if (!g_file_test(p, G_FILE_TEST_EXISTS)) {
        g_free(p);
        p = g_build_filename(dir, "..", "share", "sparrow", "userdata.py", NULL);
    }
    g_free(dir);
    return p;
}

/* Runs the helper and waits. Returns its output (to be freed), or NULL with *why set. */
typedef struct { GMainLoop *loop; GtkWidget *said; GBytes *out, *err; GError *e; gboolean ok; } DataRun;

static gboolean data_run_shown(gpointer x) {        /* only when it takes a moment */
    DataRun *r = x;
    r->said = gtk_message_dialog_new(front_window(), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
                                     GTK_BUTTONS_NONE, "Working...");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(r->said),
        "Reading and writing the files. With much data this can take some minutes.");
    g_signal_connect(r->said, "delete-event", G_CALLBACK(gtk_true), NULL);
    gtk_widget_show(r->said);
    return G_SOURCE_REMOVE;
}

static void data_run_done(GObject *p, GAsyncResult *res, gpointer x) {
    DataRun *r = x;
    r->ok = g_subprocess_communicate_finish(G_SUBPROCESS(p), res, &r->out, &r->err, &r->e) &&
            g_subprocess_get_successful(G_SUBPROCESS(p));
    g_main_loop_quit(r->loop);
}

/* Waits for the helper with the windows still drawn, but nothing else to press. */
static gboolean data_run_wait(GSubprocess *p, GBytes **out, GBytes **err, GError **e) {
    DataRun r = { g_main_loop_new(NULL, FALSE) };
    GtkWidget *block = gtk_invisible_new();
    gtk_grab_add(block);
    guint timer = g_timeout_add(400, data_run_shown, &r);
    g_subprocess_communicate_async(p, NULL, NULL, data_run_done, &r);
    g_main_loop_run(r.loop);
    if (!r.said) g_source_remove(timer);
    else gtk_widget_destroy(r.said);
    gtk_grab_remove(block);
    gtk_widget_destroy(block);
    g_main_loop_unref(r.loop);
    *out = r.out;
    *err = r.err;
    if (r.e) g_propagate_error(e, r.e);
    return r.ok && B.win;           /* told to end meanwhile: nothing more is started */
}

static char *userdata_run(const char *const *args, char **why) {
    char *python = g_find_program_in_path("python3"), *tool = userdata_tool();
    GPtrArray *argv = g_ptr_array_new();
    g_ptr_array_add(argv, python ? python : "python3");
    g_ptr_array_add(argv, "-I");
    g_ptr_array_add(argv, tool);
    for (int i = 0; args[i]; i++) g_ptr_array_add(argv, (char *)args[i]);
    g_ptr_array_add(argv, NULL);
    GError *e = NULL;
    GSubprocess *p = g_subprocess_newv((const char *const *)argv->pdata,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &e);
    GBytes *out = NULL, *err = NULL;
    char *result = NULL;
    if (p && data_run_wait(p, &out, &err, &e)) {
        gsize n = 0;
        const char *data = out ? g_bytes_get_data(out, &n) : NULL;
        result = g_strndup(data ? data : "", n);
    } else if (why) {
        gsize n = 0;
        const char *data = err ? g_bytes_get_data(err, &n) : NULL;
        char *text = data ? g_utf8_make_valid(data, n) : g_strdup(e ? e->message : "");
        char **lines = g_strsplit(g_strstrip(text), "\n", -1);
        guint count = g_strv_length(lines);
        *why = g_strdup(count ? lines[count - 1] : "python3 is needed for this.");
        g_strfreev(lines);
        g_free(text);
    }
    g_clear_error(&e);
    if (out) g_bytes_unref(out);
    if (err) g_bytes_unref(err);
    if (p) g_object_unref(p);
    g_ptr_array_unref(argv);
    g_free(python);
    g_free(tool);
    return result;
}

static void data_message(GtkWindow *over, const char *title, const char *detail) {
    if (!B.win) return;             /* Sparrow is ending */
    GtkWidget *d = gtk_message_dialog_new(over, GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, "%s", title);
    if (detail) {
        char *part = cut_text(detail, 600);         /* its button must stay on the screen */
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", part);
        g_free(part);
    }
    g_object_ref(d);                /* it may go with its window while shown */
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_object_unref(d);
}

/* The caller destroys it and gives back the reference: it may go with its window before that. */
static GtkWidget *data_dialog(const char *title, const char *yes, GtkWidget **box) {
    GtkWidget *d = gtk_dialog_new_with_buttons(title, front_window(),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL, yes, GTK_RESPONSE_ACCEPT, NULL);
    g_object_ref(d);
    *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(*box), 12);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), *box, TRUE, TRUE, 0);
    return d;
}

/* The chosen parts as "a,b,c", or NULL if none are ticked. */
static char *ticked_parts(GtkWidget **checks) {
    GString *s = g_string_new(NULL);
    for (guint i = 0; i < DATA_PARTS; i++)
        if (checks[i] && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(checks[i])))
            g_string_append_printf(s, "%s%s", s->len ? "," : "", data_parts[i].id);
    if (s->len) return g_string_free(s, FALSE);
    g_string_free(s, TRUE);
    return NULL;
}

/* ---------- export ---------- */

static void on_export_data(GtkButton *button, gpointer d) {
    GtkWidget *box, *checks[DATA_PARTS] = { 0 };
    GtkWidget *dlg = data_dialog("Export my data", "_Export...", &box);
    add(box, heading("What to export"));
    for (guint i = 0; i < DATA_PARTS; i++) {
        checks[i] = gtk_check_button_new_with_label(data_parts[i].label);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(checks[i]), TRUE);
        add(box, checks[i]);
    }
    add(box, heading("As"));
    GtkWidget *zip = gtk_radio_button_new_with_label(NULL, "One zip file");
    GtkWidget *folder = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(zip),
        "A folder, with a subfolder for each kind");
    add(box, zip);
    add(box, folder);
    add(box, note("Cookies and stored site data let whoever has them use your signed-in accounts, "
                  "and the export is not encrypted. Keep it somewhere private."));
    gtk_widget_show_all(dlg);
    char *parts = NULL;
    gboolean as_zip = TRUE;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        parts = ticked_parts(checks);
        as_zip = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(zip));
    }
    gtk_widget_destroy(dlg);
    g_object_unref(dlg);
    if (!parts) return;
    GtkWidget *c = gtk_file_chooser_dialog_new(as_zip ? "Save the export" : "Choose where to put the folder",
        front_window(), as_zip ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancel", GTK_RESPONSE_CANCEL, as_zip ? "_Save" : "_Select", GTK_RESPONSE_ACCEPT, NULL);
    if (as_zip) {
        GDateTime *now = g_date_time_new_now_local();
        char *name = g_date_time_format(now, "sparrow-data-%Y-%m-%d.zip");
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(c), name);
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(c), TRUE);
        g_free(name);
        g_date_time_unref(now);
    }
    char *dest = gtk_dialog_run(GTK_DIALOG(c)) == GTK_RESPONSE_ACCEPT
        ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(c)) : NULL;
    gtk_widget_destroy(c);
    if (dest) {
        save_session();                         /* the open tabs as they are now */
        const char *args[] = { "export", B.confdir, B.datadir, dest, as_zip ? "zip" : "folder",
                               parts, NULL };
        char *why = NULL, *out = userdata_run(args, &why);
        if (out) data_message(front_window(), "Your data has been exported.", g_strstrip(out));
        else data_message(front_window(), "The export did not work.", why);
        g_free(out);
        g_free(why);
    }
    g_free(dest);
    g_free(parts);
}

/* ---------- import of an export ---------- */

static void restart_sparrow(int how);

static void on_import_data(GtkButton *button, gpointer folder) {
    GtkWidget *c = gtk_file_chooser_dialog_new(folder ? "Choose the exported folder" : "Choose the exported zip file",
        front_window(), folder ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, folder ? "_Select" : "_Open", GTK_RESPONSE_ACCEPT, NULL);
    char *src = gtk_dialog_run(GTK_DIALOG(c)) == GTK_RESPONSE_ACCEPT
        ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(c)) : NULL;
    gtk_widget_destroy(c);
    if (!src) return;
    const char *look[] = { "inspect", src, NULL };
    char *why = NULL, *found = userdata_run(look, &why);
    if (!found || !*g_strstrip(found)) {
        data_message(front_window(), "Nothing to import there.", why);
        g_free(found);
        g_free(why);
        g_free(src);
        return;
    }
    char **have = g_strsplit(found, ",", -1);
    GtkWidget *box, *checks[DATA_PARTS] = { 0 };
    GtkWidget *dlg = data_dialog("Import data", "_Import and restart", &box);
    add(box, heading("What to import"));
    for (guint i = 0; i < DATA_PARTS; i++) {
        if (!g_strv_contains((const char *const *)have, data_parts[i].id)) continue;
        checks[i] = gtk_check_button_new_with_label(data_parts[i].label);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(checks[i]), TRUE);
        add(box, checks[i]);
    }
    add(box, note("Each kind you import replaces what Sparrow has now; the old files are kept in "
                  "folders named \"before-restore\". Sparrow restarts to do it. Only import an "
                  "export you made or trust."));
    gtk_widget_show_all(dlg);
    char *parts = gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT ? ticked_parts(checks) : NULL;
    gtk_widget_destroy(dlg);
    g_object_unref(dlg);
    if (parts) {
        const char *args[] = { "stage", src, B.confdir, B.datadir, parts, NULL };
        char *out = userdata_run(args, &why);
        if (out && !leave_note("restore-requested")) {
            data_message(front_window(), "The import did not work.",
                         "The disk is full or cannot be written to. Nothing was changed.");
        } else if (out) {
            restart_sparrow(AFTER_RESTORE);
        } else {
            data_message(front_window(), "The import did not work.", why);
        }
        g_free(out);
    }
    g_free(parts);
    g_strfreev(have);
    g_free(found);
    g_free(why);
    g_free(src);
}

/* At the restart: move the staged files into place, keeping what they replace. What an earlier
 * import replaced goes only when all of this one is in place. A run that was cut short (power,
 * kill) is carried on with: "older" is still there, and the files already kept stay kept. */
static void restore_area(const char *base) {
    char *pending = g_build_filename(base, "restore-pending", NULL);
    char *kept = g_build_filename(base, "before-restore", NULL);
    char *older = g_build_filename(base, "before-restore.older", NULL);
    GDir *d = g_dir_open(pending, 0, NULL);
    const char *n = d ? g_dir_read_name(d) : NULL;
    if (n) {                /* with nothing to put here, what an earlier import replaced stays */
        g_dir_rewind(d);
        if (!g_file_test(older, G_FILE_TEST_EXISTS)) {
            g_mkdir_with_parents(kept, 0700);           /* so that there is always an "older" */
            if (g_rename(kept, older) != 0) g_printerr("sparrow: could not set aside %s\n", kept);
        }
        g_mkdir_with_parents(kept, 0700);
        while ((n = g_dir_read_name(d))) {
            static const char *const side[] = { "", "-wal", "-shm", NULL };
            for (int i = 0; side[i]; i++) {         /* a database and its journal files */
                if (i && !g_str_has_suffix(n, ".sqlite")) break;
                char *name = g_strconcat(n, side[i], NULL);
                char *now = g_build_filename(base, name, NULL), *old = g_build_filename(kept, name, NULL);
                if (g_file_test(now, G_FILE_TEST_EXISTS)) g_rename(now, old);
                g_free(now);
                g_free(old);
                g_free(name);
            }
            char *from = g_build_filename(pending, n, NULL), *to = g_build_filename(base, n, NULL);
            if (g_rename(from, to) != 0) g_printerr("sparrow: could not restore %s\n", n);
            g_free(from);
            g_free(to);
        }
    }
    if (d) g_dir_close(d);
    delete_tree(pending);
    delete_tree(older);
    g_free(older);
    g_free(pending);
    g_free(kept);
}

static void apply_pending_restore(void) {
    restore_area(B.confdir);
    restore_area(B.datadir);
}

/* ---------- a damaged cookie file ----------
 * It is written without waiting for the disk, so a power cut can damage it. The engine's network
 * process then crashes on an entry that lacks its host or value, again and again: no page opens,
 * at any start. Such a file is deleted before the engine sees it (a copy kept would outlast
 * "Clear browsing data"). SQLite is in this process already, brought by the engine. */
static gboolean cookies_damaged;

static int sql_says_ok(void *ok, int n, char **cell, char **name) {
    if (n && cell[0] && g_str_equal(cell[0], "ok")) *(gboolean *)ok = TRUE;
    return 0;
}

/* A database the engine keeps. missing: a query that says "ok" if no entry lacks a part. */
static gboolean remove_damaged(const char *path, const char *missing) {
    gboolean damaged = FALSE;
    void *self = dlopen(NULL, RTLD_LAZY), *db = NULL;
    int (*sql_open)(const char *, void **, int, const char *);
    int (*sql_run)(void *, const char *, int (*)(void *, int, char **, char **), void *, char **);
    int (*sql_close)(void *);
    *(void **)&sql_open = self ? dlsym(self, "sqlite3_open_v2") : NULL;
    *(void **)&sql_run = self ? dlsym(self, "sqlite3_exec") : NULL;
    *(void **)&sql_close = self ? dlsym(self, "sqlite3_close") : NULL;
    if (sql_open && sql_run && sql_close && g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        enum { READWRITE = 2, CORRUPT = 11, NOT_A_DATABASE = 26 };
        gboolean whole = FALSE, filled = FALSE;
        int r = sql_open(path, &db, READWRITE, NULL);
        if (r == 0) r = sql_run(db, "PRAGMA quick_check(1)", sql_says_ok, &whole, NULL);
        damaged = r == CORRUPT || r == NOT_A_DATABASE || (r == 0 && !whole);
        if (!damaged && r == 0 && missing &&        /* a new file has no table yet: an error, and fine */
            sql_run(db, missing, sql_says_ok, &filled, NULL) == 0) damaged = !filled;
        sql_close(db);
    }
    if (self) dlclose(self);
    static const char *const side[] = { "", "-journal", "-wal", "-shm" };
    for (guint i = 0; damaged && i < G_N_ELEMENTS(side); i++) {
        char *file = g_strconcat(path, side[i], NULL);
        g_unlink(file);
        g_free(file);
    }
    return damaged;
}

static void check_cookie_file(const char *path) {
    cookies_damaged = remove_damaged(path,
        "SELECT CASE WHEN EXISTS (SELECT 1 FROM moz_cookies WHERE name IS NULL OR "
        "value IS NULL OR host IS NULL OR path IS NULL) THEN 'no' ELSE 'ok' END");
}

/* Which sites asked for https only. Damaged, it would never be written again; sites say so
 * anew with each answer. */
static void check_https_file(const char *path) {
    if (remove_damaged(path, NULL))
        g_printerr("sparrow: the list of https-only sites was damaged; it starts anew\n");
}

/* ---------- from other browsers ---------- */

typedef struct { char *name, *kind, *path, *cookies; } Browser;

static void browser_free(gpointer p) {
    Browser *b = p;
    g_free(b->name);
    g_free(b->kind);
    g_free(b->path);
    g_free(b->cookies);
    g_free(b);
}

/* The helper's list is JSON; JavaScriptCore, already loaded, reads it. */
static GPtrArray *find_browsers(char **why) {
    const char *args[] = { "browsers", NULL };
    char *out = userdata_run(args, why);
    GPtrArray *found = g_ptr_array_new_with_free_func(browser_free);
    if (!out) return found;
    JSCContext *js = jsc_context_new();
    JSCValue *list = jsc_value_new_from_json(js, out);
    JSCValue *len = list ? jsc_value_object_get_property(list, "length") : NULL;
    int n = len ? jsc_value_to_int32(len) : 0;
    for (int i = 0; i < n && i < 60; i++) {
        JSCValue *o = jsc_value_object_get_property_at_index(list, i);
        Browser *b = g_new0(Browser, 1);
        const char *keys[] = { "name", "kind", "path", "cookies" };
        char **into[] = { &b->name, &b->kind, &b->path, &b->cookies };
        for (int k = 0; k < 4; k++) {
            JSCValue *v = jsc_value_object_get_property(o, keys[k]);
            *into[k] = jsc_value_to_string(v);
            g_object_unref(v);
        }
        g_object_unref(o);
        g_ptr_array_add(found, b);
    }
    if (len) g_object_unref(len);
    if (list) g_object_unref(list);
    g_object_unref(js);
    g_free(out);
    return found;
}

/* Adds what is not bookmarked yet. */
static int merge_bookmarks(const char *tsv) {
    GPtrArray *a = bm_load();
    GHashTable *have = bm_addresses(a);
    char **lines = g_strsplit(tsv, "\n", -1);
    int added = 0;
    for (int i = 0; lines[i] && a->len < BM_MOST; i++) {
        if (!g_utf8_validate(lines[i], -1, NULL)) continue;
        char **f = g_strsplit(lines[i], "\t", 4);
        if (g_strv_length(f) == 4 && is_web(f[0]) && g_hash_table_add(have, g_strdup(f[0]))) {
            bm_add(a, f[0], f[1], f[2], f[3][0] == '1');
            added++;
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    g_hash_table_unref(have);
    if (added) bm_save(a);
    g_ptr_array_unref(a);
    bm_changed();
    return added;
}

static int add_cookies(const char *tsv) {
    WebKitCookieManager *cm = webkit_web_context_get_cookie_manager(B.ctx);
    char **lines = g_strsplit(tsv, "\n", -1);
    int added = 0;
    for (int i = 0; lines[i]; i++) {
        if (!g_utf8_validate(lines[i], -1, NULL)) continue;
        char **f = g_strsplit(lines[i], "\t", -1);
        if (g_strv_length(f) == 8 && *f[0] && *f[2]) {
            SoupCookie *k = soup_cookie_new(f[2], f[3], f[0], f[1], -1);
            GDateTime *until = g_date_time_new_from_unix_utc(g_ascii_strtoll(f[4], NULL, 10));
            if (until) {
                soup_cookie_set_expires(k, until);
                soup_cookie_set_secure(k, f[5][0] == '1');
                soup_cookie_set_http_only(k, f[6][0] == '1');
                /* 0 none, 1 lax, 2 strict; 256: the site did not say, which counts as lax.
                 * "None" is only accepted for secure cookies; the engine drops others. */
                int same = atoi(f[7]);
                soup_cookie_set_same_site_policy(k, same == 2 ? SOUP_SAME_SITE_POLICY_STRICT
                    : same == 0 && f[5][0] == '1' ? SOUP_SAME_SITE_POLICY_NONE
                    : SOUP_SAME_SITE_POLICY_LAX);
                webkit_cookie_manager_add_cookie(cm, k, NULL, NULL, NULL);
                added++;
                g_date_time_unref(until);
            }
            soup_cookie_free(k);
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    return added;
}

static struct { GPtrArray *found; GtkWidget *cookies, *about; } Br;

static void browser_picked(GtkComboBox *c, gpointer d) {
    int i = gtk_combo_box_get_active(c);
    if (i < 0 || i >= (int)Br.found->len) return;
    Browser *b = Br.found->pdata[i];
    gboolean can = *b->cookies != 0;
    gtk_widget_set_sensitive(Br.cookies, can);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(Br.cookies), can);
    set_note(Br.about, can
        ? "Cookies keep you signed in to the sites you are signed in to there."
        : "This browser locks its cookies to itself, so they cannot be brought over: you will "
          "need to sign in again here.");
}

static void on_import_browser(GtkButton *button, gpointer d) {
    char *why = NULL;
    GPtrArray *found = find_browsers(&why);
    if (!found->len) {
        data_message(front_window(), "No other browser's data was found.",
            why ? why : "Looked for Firefox, LibreWolf, Waterfox, Pale Moon, SeaMonkey, Chrome, "
                        "Chromium, Brave, Edge, Vivaldi, Opera and Falkon. For any other, export "
                        "its bookmarks to an HTML file and import that from the bookmark window.");
        g_ptr_array_unref(found);
        g_free(why);
        return;
    }
    Br.found = found;
    GtkWidget *box;
    GtkWidget *dlg = data_dialog("Import from another browser", "_Import", &box);
    add(box, heading("From"));
    GtkWidget *combo = gtk_combo_box_text_new();
    for (guint i = 0; i < found->len; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), ((Browser *)found->pdata[i])->name);
    add(box, combo);
    add(box, heading("What to import"));
    GtkWidget *marks = gtk_check_button_new_with_label("Bookmarks (its bookmarks bar becomes Favorites)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(marks), TRUE);
    add(box, marks);
    Br.cookies = gtk_check_button_new_with_label("Cookies");
    add(box, Br.cookies);
    Br.about = note("");
    add(box, Br.about);
    add(box, note("Bookmarks are added to yours; none are replaced. History and saved passwords "
                  "are not imported: Sparrow keeps neither. Close the other browser first for "
                  "the most recent data."));
    g_signal_connect(combo, "changed", G_CALLBACK(browser_picked), NULL);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    gtk_widget_show_all(dlg);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        Browser *b = found->pdata[MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(combo)))];
        gboolean want_marks = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(marks));
        gboolean want_cookies = *b->cookies && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(Br.cookies));
        GString *did = g_string_new(NULL);
        if (want_marks) {
            const char *args[] = { "bookmarks", b->kind, b->path, NULL };
            char *err = NULL, *out = userdata_run(args, &err);
            if (out) {
                int n = merge_bookmarks(out);
                g_string_append_printf(did, "%d new bookmark%s.\n", n, n == 1 ? "" : "s");
            } else {
                g_string_append_printf(did, "Bookmarks could not be read: %s\n", err);
            }
            g_free(out);
            g_free(err);
        }
        if (want_cookies) {
            const char *args[] = { "cookies", b->cookies, NULL };
            char *err = NULL, *out = userdata_run(args, &err);
            if (out) {
                int n = add_cookies(out);
                g_string_append_printf(did, "%d cookie%s.\n", n, n == 1 ? "" : "s");
            } else {
                g_string_append_printf(did, "Cookies could not be read: %s\n", err);
            }
            g_free(out);
            g_free(err);
        }
        data_message(GTK_WINDOW(dlg), did->len ? "Imported:" : "Nothing was chosen.",
                     did->len ? did->str : NULL);
        g_string_free(did, TRUE);
    }
    gtk_widget_destroy(dlg);
    g_object_unref(dlg);
    g_ptr_array_unref(found);
    Br.found = NULL;
    g_free(why);
}

static void data_section(GtkWidget *box) {
    section(box, "Export and import", "backup back up move copy bookmarks firefox chrome chromium");
    add(box, note("Export keeps a copy of your bookmarks, settings, cookies and the rest, or moves "
                  "them to another computer. Each kind can be left out."));
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const struct { const char *label; GCallback cb; gpointer arg; } buttons[] = {
        { "Export...", G_CALLBACK(on_export_data), NULL },
        { "Import zip...", G_CALLBACK(on_import_data), NULL },
        { "Import folder...", G_CALLBACK(on_import_data), GINT_TO_POINTER(1) },
    };
    for (guint i = 0; i < G_N_ELEMENTS(buttons); i++) {
        GtkWidget *b = gtk_button_new_with_label(buttons[i].label);
        g_signal_connect(b, "clicked", buttons[i].cb, buttons[i].arg);
        gtk_box_pack_start(GTK_BOX(row), b, FALSE, FALSE, 0);
    }
    add(box, row);
    GtkWidget *other = gtk_button_new_with_label("Import from another browser...");
    gtk_widget_set_halign(other, GTK_ALIGN_START);
    g_signal_connect(other, "clicked", G_CALLBACK(on_import_browser), NULL);
    add(box, other);
    index_add(other, "Import from another browser", "firefox chrome chromium vivaldi brave falkon");
}
