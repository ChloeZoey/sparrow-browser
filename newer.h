/* A newer Sparrow: asks GitHub once a week for the newest version's number, says so in a bar, and
 * installs it when told to. The work is done by tools/update-sparrow.py. Nothing is downloaded
 * or installed without a click. Included by sparrow.c, after updater.h.
 *
 * For tests: SPARROW_UPDATE_SITE (instead of GitHub; also needed for asking at all while
 * SPARROW_SKIP_SETUP is set), SPARROW_ASK_AFTER (seconds instead of a week). */

#define RELEASE_PAGE "https://github.com/ChloeZoey/sparrow-browser/releases/tag/v"

enum { NV_UPDATE = 1, NV_WHATS_NEW, NV_LATER, NV_SKIP, NV_AGAIN, NV_RESTART, NV_CLOSE };

static struct {
    GtkWidget *bar, *text, *spinner, *row, *button[NV_CLOSE + 1];
    GtkWidget *said;                /* the line in Settings */
    char *version;                  /* the one the bar is about */
    char *sha, *file;               /* once it is downloaded */
    gboolean asking, busy, by_hand, done;
} NV;

/* numbers and dots only: it becomes part of an address and of commands */
static gboolean version_ok(const char *v) {
    return v && strlen(v) <= 23 && g_regex_match_simple("^\\d{1,5}(\\.\\d{1,5}){1,3}$", v, G_REGEX_DOLLAR_ENDONLY, 0);
}

static gboolean version_newer(const char *a, const char *b) {
    int x[4] = { 0 }, y[4] = { 0 };
    sscanf(a, "%d.%d.%d.%d", &x[0], &x[1], &x[2], &x[3]);
    sscanf(b, "%d.%d.%d.%d", &y[0], &y[1], &y[2], &y[3]);
    for (int i = 0; i < 4; i++) if (x[i] != y[i]) return x[i] > y[i];
    return FALSE;
}

static char *nv_state(const char *key) {
    char *p;
    GKeyFile *k = state_file(&p);
    char *v = g_key_file_get_string(k, "setup", key, NULL);
    g_key_file_free(k);
    g_free(p);
    return v;
}

static void nv_state_set(const char *key, const char *value) {
    char *p;
    GKeyFile *k = state_file(&p);
    g_key_file_set_string(k, "setup", key, value);
    g_key_file_save_to_file(k, p, NULL);
    g_key_file_free(k);
    g_free(p);
}

/* The newest version GitHub told of, if it is newer than this one; free it */
static char *newer_version(void) {
    char *v = nv_state("version-newest");
    if (version_ok(v) && version_newer(v, SPARROW_VERSION)) return v;
    g_free(v);
    return NULL;
}

static char *nv_tool(void) {
    char *dir = g_path_get_dirname(B.self);
    char *p = g_build_filename(dir, "tools", "update-sparrow.py", NULL);
    if (!g_file_test(p, G_FILE_TEST_EXISTS)) {
        g_free(p);
        p = g_build_filename(dir, "..", "share", "sparrow", "update-sparrow.py", NULL);
    }
    g_free(dir);
    return p;
}

/* Only a Sparrow that install.sh put into its usual place can replace itself. One in /usr/bin came
 * from a package, one elsewhere from somebody's build. */
#define NV_ROOT_TOOL "/usr/local/share/sparrow/update-sparrow.py"
static gboolean nv_can_install(void) {
    GStatBuf st;
    return g_str_equal(B.self, "/usr/local/bin/sparrow-bin") && can_install() &&
           g_lstat(NV_ROOT_TOOL, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == 0 && !(st.st_mode & 022);
}

static void nv_show(const char *text, guint buttons) {
    gtk_label_set_text(GTK_LABEL(NV.text), text);
    for (int i = NV_UPDATE; i <= NV_CLOSE; i++)
        gtk_widget_set_visible(NV.button[i], (buttons >> i) & 1);
    gtk_widget_set_visible(NV.spinner, !buttons);
    if (buttons) gtk_spinner_stop(GTK_SPINNER(NV.spinner));
    else gtk_spinner_start(GTK_SPINNER(NV.spinner));
    gtk_widget_show(NV.bar);
}

static void nv_offer(void) {
    gtk_button_set_label(GTK_BUTTON(NV.button[NV_UPDATE]), "Update now");
    char *s = g_strdup_printf("Sparrow %s is out. You have %s.%s", NV.version, SPARROW_VERSION,
        nv_can_install() ? " Updating downloads about 3 MB from GitHub and asks for your password."
        : g_str_has_prefix(B.self, "/usr/bin/") ? " Update it with your system's package manager." : "");
    nv_show(s, (nv_can_install() ? 1u << NV_UPDATE : 0) | 1u << NV_WHATS_NEW | 1u << NV_LATER | 1u << NV_SKIP);
    g_free(s);
}

/* asked: by the button in Settings, so "Later" and "Skip" do not count */
static void nv_tell(gboolean asked) {
    if (!B.win || NV.busy || NV.done) return;
    char *v = newer_version(), *skip = nv_state("version-skip");
    gint64 now = g_get_real_time() / G_USEC_PER_SEC, later = state_time("version-later");
    gboolean quiet = !cfg_bool("update-reminder", TRUE) || g_strcmp0(v, skip) == 0 ||
                     (later > now && later < now + 8 * 86400);      /* else the clock was wrong */
    if (v && (asked || !quiet)) {
        g_free(NV.version);
        NV.version = g_strdup(v);
        nv_offer();
    }
    g_free(v);
    g_free(skip);
}

static void nv_said(const char *trouble) {
    if (!NV.said) return;
    char *v = newer_version(), *s;
    gint64 last = state_time("version-checked");
    if (NV.asking) s = g_strdup("Asking GitHub...");
    else if (trouble) s = g_strdup(trouble);
    else if (v) s = g_strdup_printf("Sparrow %s is out. You have %s. The bar at the top of the main window "
                                    "has more.", v, SPARROW_VERSION);
    else if (last > 0) {
        GDateTime *t = g_date_time_new_from_unix_local(last);
        char *day = t ? g_date_time_format(t, "%Y-%m-%d") : g_strdup("?");
        s = g_strdup_printf("You have %s, the newest version (asked on %s).", SPARROW_VERSION, day);
        g_free(day);
        if (t) g_date_time_unref(t);
    } else s = g_strdup_printf("You have %s.", SPARROW_VERSION);
    gtk_label_set_text(GTK_LABEL(NV.said), s);
    g_free(s);
    g_free(v);
}

static GSubprocess *nv_run(const char *a, const char *b, const char *c) {
    char *python = g_find_program_in_path("python3"), *tool = nv_tool();
    GSubprocess *p = python ? g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
                                               NULL, python, "-I", tool, a, b, c, NULL) : NULL;
    g_free(python);
    g_free(tool);
    return p;
}

static void nv_asked(GObject *o, GAsyncResult *r, gpointer asked) {
    char *out = NULL;
    g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &out, NULL, NULL);
    gboolean ok = g_subprocess_get_if_exited(G_SUBPROCESS(o)) && g_subprocess_get_exit_status(G_SUBPROCESS(o)) == 0;
    if (out) g_strstrip(out);
    NV.asking = FALSE;
    if (ok && version_ok(out)) {
        nv_state_set("version-newest", out);
        state_set_time("version-checked", g_get_real_time() / G_USEC_PER_SEC);
        nv_said(NULL);
        nv_tell(GPOINTER_TO_INT(asked));
    } else {
        nv_said("GitHub could not be asked. Is there a connection to the internet?");
    }
    g_free(out);
    g_object_unref(o);
}

static void nv_ask(gboolean asked) {
    if (NV.asking) return;
    GSubprocess *p = nv_run("check", NULL, NULL);
    state_set_time("version-tried", g_get_real_time() / G_USEC_PER_SEC);
    if (!p) { nv_said("This needs python3."); return; }
    NV.asking = TRUE;
    nv_said(NULL);
    g_subprocess_communicate_utf8_async(p, NULL, NULL, nv_asked, GINT_TO_POINTER(asked));
}

/* Once a minute, from the scheduler of the block lists. A week after the last answer; after a
 * failure, half a day. The bar moves the page, so it comes in a moment without clicks or keys. */
static void nv_tick(gint64 now) {
    if (!cfg_bool("update-reminder", TRUE) || setup_active() || B.ads.busy || NV.asking) return;
    if (g_getenv("SPARROW_SKIP_SETUP") && !g_getenv("SPARROW_UPDATE_SITE")) return;
    gint64 last = state_time("version-checked"), tried = state_time("version-tried");
    if (last > now + 86400) last = 0;           /* the clock was wrong then */
    if (tried > now + 86400) tried = 0;
    long week = env_seconds("SPARROW_ASK_AFTER", 7 * 86400);
    if (now - last < week || now - tried < week / 14) return;
    if (g_get_monotonic_time() - last_input_us < 10 * G_USEC_PER_SEC) return;
    if (meminfo_mb("MemAvailable:") < 60) return;
    nv_ask(FALSE);
}

/* What was found earlier is told soon after a start, without asking anybody. */
static gboolean nv_start(gpointer d) {
    if (B.win && B.ads.busy) return G_SOURCE_CONTINUE;          /* "Please wait" is on show */
    if (B.win && !setup_active() && (!g_getenv("SPARROW_SKIP_SETUP") || g_getenv("SPARROW_UPDATE_SITE")))
        nv_tell(FALSE);
    return G_SOURCE_REMOVE;
}

/* ---------- installing ---------- */

static char *nv_folder(void) { return g_build_filename(B.cachedir, "update", NULL); }

static gboolean nv_installed(void) {
    char *v = NULL;
    gboolean ok = g_file_get_contents("/usr/local/share/sparrow/version", &v, NULL, NULL) &&
                  g_str_equal(g_strstrip(v), NV.version);
    g_free(v);
    return ok;
}

static void nv_trouble(const char *what) {
    NV.busy = FALSE;
    gtk_button_set_label(GTK_BUTTON(NV.button[NV_UPDATE]), "Try again");
    nv_show(what, 1u << NV_UPDATE | 1u << NV_WHATS_NEW | 1u << NV_CLOSE);
}

static void nv_end(void) {
    if (!B.win) return;
    if (!nv_installed()) {
        nv_trouble("The new version was not installed. This one goes on as before.");
        return;
    }
    char *dir = nv_folder();
    delete_tree(dir);
    g_free(dir);
    NV.busy = FALSE;
    NV.done = TRUE;
    char *s = g_strdup_printf("Sparrow %s is installed. Restart Sparrow to use it.", NV.version);
    nv_show(s, 1u << NV_RESTART | 1u << NV_CLOSE);
    g_free(s);
}

static void nv_terminal_closed(GObject *o, GAsyncResult *r, gpointer d) {
    g_subprocess_wait_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    if (!B.win) return;
    if (nv_installed()) { nv_end(); return; }
    /* some terminals return at once and go on by themselves */
    nv_show("When the terminal has finished, press Check again.", 1u << NV_AGAIN | 1u << NV_CLOSE);
}

/* As the user: install.sh compiles where that is needed, and asks for the password itself. */
static void nv_in_terminal(void) {
    char *dir = nv_folder(), *tool = nv_tool(), *top = g_build_filename(dir, "sparrow", NULL);
    char *q[] = { g_shell_quote(tool), g_shell_quote(NV.file), g_shell_quote(dir), g_shell_quote(top) };
    char *script = g_strdup_printf("python3 -I %s unpack %s %s %s && cd %s && sh install.sh; "
                                   "echo; echo 'Press Enter to close.'; read x", q[0], q[1], NV.sha, q[2], q[3]);
    GSubprocess *p = open_terminal(script);
    if (p) {
        nv_show("Go on in the terminal window. It asks for your password.", 0);
        g_subprocess_wait_async(p, NULL, nv_terminal_closed, NULL);
    } else {
        nv_trouble("No password dialog or terminal was found. \"What is new\" has the file and says how to install it.");
    }
    for (guint i = 0; i < G_N_ELEMENTS(q); i++) g_free(q[i]);
    g_free(script);
    g_free(top);
    g_free(tool);
    g_free(dir);
}

static void nv_pkexec_done(GObject *o, GAsyncResult *r, gpointer d) {
    g_subprocess_wait_finish(G_SUBPROCESS(o), r, NULL);
    int code = g_subprocess_get_if_exited(G_SUBPROCESS(o)) ? g_subprocess_get_exit_status(G_SUBPROCESS(o)) : 1;
    g_object_unref(o);
    if (!B.win) return;
    if (nv_installed()) nv_end();
    else if (code == 126) { NV.busy = FALSE; nv_offer(); }       /* the password dialog was closed */
    else nv_in_terminal();                                      /* where the reason can be read */
}

/* TRUE: the zip has a ready program for this computer (the same test as in install.sh) */
static gboolean nv_ready_made(void) {
#if defined(__GLIBC__) && (defined(__x86_64__) || defined(__aarch64__)) && defined(__LP64__)
    return TRUE;
#else
    return FALSE;
#endif
}

static void nv_fetched(GObject *o, GAsyncResult *r, gpointer d) {
    char *out = NULL, *err = NULL;
    g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &out, &err, NULL);
    gboolean ok = g_subprocess_get_if_exited(G_SUBPROCESS(o)) && g_subprocess_get_exit_status(G_SUBPROCESS(o)) == 0;
    g_object_unref(o);
    if (out) g_strchomp(out);
    ok = ok && out && strlen(out) > 66 && out[64] == ' ' && strspn(out, "0123456789abcdef") == 64;
    if (B.win && !ok) {
        char *first = err ? cut_text(g_strstrip(err), 200) : g_strdup("");
        char *s = g_strdup_printf("The new version could not be downloaded. %s", first);
        nv_trouble(s);
        g_free(s);
        g_free(first);
    } else if (B.win) {
        g_free(NV.sha);
        g_free(NV.file);
        NV.sha = g_strndup(out, 64);
        NV.file = g_strdup(out + 65);
        GSubprocess *p = NULL;
        if (nv_ready_made() && have_program("pkexec"))
            p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, "pkexec", "--disable-internal-agent",
                                 "/usr/bin/python3", "-I", NV_ROOT_TOOL, "install", NV.file, NV.sha, NULL);
        if (p) {
            nv_show("Downloaded and checked. Installing it: type your password when asked. This can take a "
                    "few minutes.", 0);
            g_subprocess_wait_async(p, NULL, nv_pkexec_done, NULL);
        } else {
            nv_in_terminal();
        }
    }
    g_free(out);
    g_free(err);
}

static void nv_update(void) {
    if (NV.busy) return;
    char *dir = nv_folder();
    GSubprocess *p = nv_run("fetch", NV.version, dir);
    g_free(dir);
    if (!p) { nv_trouble("The new version could not be downloaded: this needs python3."); return; }
    NV.busy = TRUE;
    char *s = g_strdup_printf("Downloading Sparrow %s...", NV.version);
    nv_show(s, 0);
    g_free(s);
    g_subprocess_communicate_utf8_async(p, NULL, NULL, nv_fetched, NULL);
}

static void on_nv_button(GtkButton *b, gpointer which) {
    switch (GPOINTER_TO_INT(which)) {
    case NV_UPDATE: nv_update(); break;
    case NV_WHATS_NEW: {
        char *u = g_strconcat(RELEASE_PAGE, NV.version, NULL);
        tab_new(u, TRUE);
        g_free(u);
        break;
    }
    case NV_AGAIN: nv_end(); break;
    case NV_RESTART: restart_sparrow(AFTER_RESTART); break;
    case NV_LATER:
        state_set_time("version-later", g_get_real_time() / G_USEC_PER_SEC + 3 * 86400);
        gtk_widget_hide(NV.bar);
        break;
    case NV_SKIP:
        nv_state_set("version-skip", NV.version);
        gtk_widget_hide(NV.bar);
        break;
    case NV_CLOSE:
        NV.busy = FALSE;
        gtk_widget_hide(NV.bar);
        break;
    }
}

static GtkWidget *newer_bar_new(void) {
    static const char *const labels[] = { NULL, "Update now", "What is new", "Later", "Skip",
                                          "Check again", "Restart Sparrow", "Close" };
    static const char *const tips[] = { NULL, NULL, NULL, "Remind me in three days",
                                        "Say nothing more about this version" };
    NV.bar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(NV.bar), GTK_MESSAGE_INFO);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_pack_start(GTK_BOX(gtk_info_bar_get_content_area(GTK_INFO_BAR(NV.bar))), box, TRUE, TRUE, 0);
    NV.text = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(NV.text), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(NV.text), 60);
    gtk_label_set_xalign(GTK_LABEL(NV.text), 0);
    gtk_box_pack_start(GTK_BOX(box), NV.text, FALSE, FALSE, 0);
    NV.spinner = gtk_spinner_new();
    gtk_widget_set_halign(NV.spinner, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), NV.spinner, FALSE, FALSE, 0);
    /* two pairs: beside each other, or below each other on a phone (newer_bar_layout) */
    GtkWidget *half[2];
    NV.row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    for (int i = 0; i < 2; i++) {
        half[i] = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_box_pack_start(GTK_BOX(NV.row), half[i], FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(box), NV.row, FALSE, FALSE, 0);
    for (int i = NV_UPDATE; i <= NV_CLOSE; i++) {
        NV.button[i] = gtk_button_new_with_label(labels[i]);
        if (i < (int)G_N_ELEMENTS(tips)) gtk_widget_set_tooltip_text(NV.button[i], tips[i]);
        g_signal_connect(NV.button[i], "clicked", G_CALLBACK(on_nv_button), GINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(half[i == NV_LATER || i == NV_SKIP || i == NV_CLOSE]), NV.button[i], FALSE, FALSE, 0);
    }
    gtk_widget_show_all(box);
    gtk_widget_show(gtk_info_bar_get_content_area(GTK_INFO_BAR(NV.bar)));
    gtk_widget_set_no_show_all(NV.bar, TRUE);
    return NV.bar;
}

static void newer_bar_layout(gboolean phone) {
    gtk_orientable_set_orientation(GTK_ORIENTABLE(NV.row), phone ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
}

static void on_nv_check(GtkButton *b, gpointer d) { nv_ask(TRUE); }

/* in Settings, General */
static void newer_section(GtkWidget *box) {
    section(box, "New versions of Sparrow", "update updates upgrade version release github");
    global_check(box, "browser", "update-reminder", TRUE, "Tell me when there is a new version",
        "Asks GitHub, where Sparrow is published, once a week for the number of the newest version. "
        "Like any site you visit, GitHub then sees your internet address, and that somebody there "
        "uses Sparrow; nothing else is sent. Nothing is downloaded or installed until you say so.", FALSE);
    NV.said = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(NV.said), 0);
    gtk_label_set_line_wrap(GTK_LABEL(NV.said), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(NV.said), 58);
    gtk_widget_set_margin_start(NV.said, 28);
    g_signal_connect(NV.said, "destroy", G_CALLBACK(gtk_widget_destroyed), &NV.said);
    add(box, NV.said);
    nv_said(NULL);
    GtkWidget *b = gtk_button_new_with_label("Check now");
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    gtk_widget_set_margin_start(b, 28);
    g_signal_connect(b, "clicked", G_CALLBACK(on_nv_check), NULL);
    add(box, b);
    index_add(b, "Check for a new version now", "update upgrade");
}
