/* Bookmarks and favorites. One text file, a line each:
 *     address <TAB> name <TAB> folder <TAB> 1 or 0 (favorite)
 * Favorites are the ones shown on the start page. Lines from earlier versions have only
 * the address and name; the start page listed all of those, so they count as favorites.
 * The order of the lines is the order shown. Included by sparrow.c. */

typedef struct { char *uri, *title, *folder; gboolean fav; } Bm;

static void add_completion(const char *uri, const char *title, void *store);
static void bm_changed(void);
static void bm_manager_fill(gboolean stay);

static char *bookmarks_path(void) { return g_build_filename(B.datadir, "bookmarks", NULL); }

static void bm_free(gpointer p) {
    Bm *b = p;
    g_free(b->uri);
    g_free(b->title);
    g_free(b->folder);
    g_free(b);
}

/* A value as it can be stored: one line, no tabs. */
static char *bm_clean(const char *s) {
    char *out = g_strstrip(g_utf8_make_valid(s ? s : "", -1));
    return g_strdelimit(out, "\t\n\r", ' ');
}

static void bm_add(GPtrArray *a, const char *uri, const char *title, const char *folder, gboolean fav) {
    Bm *b = g_new0(Bm, 1);
    b->uri = bm_clean(uri);
    b->title = bm_clean(title);
    b->folder = bm_clean(folder);
    b->fav = fav;
    g_ptr_array_add(a, b);
}

static gboolean bm_unreadable;          /* there is a file, but the last look could not read it */
static gboolean bm_damaged;             /* it holds lines that are no bookmarks */

static GPtrArray *bm_load(void) {
    GPtrArray *a = g_ptr_array_new_with_free_func(bm_free);
    char *p = bookmarks_path(), *s = NULL;
    gsize size = 0;
    GError *e = NULL;
    gboolean got = g_file_get_contents(p, &s, &size, &e);
    bm_unreadable = !got && !g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    bm_damaged = FALSE;
    g_clear_error(&e);
    /* line by line, by length: after a power cut there may be zeros in the middle */
    for (gsize i = 0; i < size;) {
        const char *end = memchr(s + i, '\n', size - i);
        gsize n = end ? (gsize)(end - s) - i : size - i;
        char *line = g_strndup(s + i, n);
        char **f = g_strsplit(line, "\t", 4);
        guint cells = g_strv_length(f);
        if (strlen(line) == n && g_utf8_validate(line, -1, NULL) && cells >= 2 && *g_strstrip(f[0]))
            bm_add(a, f[0], f[1], cells > 2 ? f[2] : "", cells > 3 ? f[3][0] == '1' : cells == 2);
        else if (n)
            bm_damaged = TRUE;
        g_strfreev(f);
        g_free(line);
        i += n + 1;
    }
    g_free(s);
    g_free(p);
    return a;
}

/* What could not be read would be gone with the next change: the file is kept once as it was. */
static gboolean bm_keep_damaged(void) {
    char *p = bookmarks_path(), *kept = g_strconcat(p, ".damaged", NULL);
    GFile *from = g_file_new_for_path(p), *to = g_file_new_for_path(kept);
    gboolean ok = g_file_copy(from, to, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, NULL);
    if (ok) status("Some of your bookmarks were damaged. The file was kept as \"bookmarks.damaged\".", 20);
    g_object_unref(from);
    g_object_unref(to);
    g_free(kept);
    g_free(p);
    return ok;
}

static gboolean bm_save(GPtrArray *a) {
    if (bm_unreadable) {                /* saving would replace them all with this one */
        status("Your bookmarks file cannot be read, so nothing was changed.", 8);
        return FALSE;
    }
    if (bm_damaged && !bm_keep_damaged()) {
        status("Could not save the bookmarks. Is the disk full?", 8);
        return FALSE;
    }
    bm_damaged = FALSE;
    GString *s = g_string_new(NULL);
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        g_string_append_printf(s, "%s\t%s\t%s\t%d\n", b->uri, b->title, b->folder, b->fav);
    }
    char *p = bookmarks_path();
    gboolean ok = g_file_set_contents_full(p, s->str, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
    g_free(p);
    g_string_free(s, TRUE);
    if (!ok) status("Could not save the bookmarks. Is the disk full?", 8);
    return ok;
}

static int bm_index(GPtrArray *a, const char *uri) {
    for (guint i = 0; i < a->len; i++)
        if (g_str_equal(((Bm *)a->pdata[i])->uri, uri)) return i;
    return -1;
}

/* Calls fn for each bookmark, favorites first. */
static void each_bookmark(void (*fn)(const char *, const char *, void *), void *d) {
    GPtrArray *a = bm_load();
    for (int fav = 1; fav >= 0; fav--)
        for (guint i = 0; i < a->len; i++) {
            Bm *b = a->pdata[i];
            if (b->fav == fav) fn(b->uri, b->title, d);
        }
    g_ptr_array_unref(a);
}

static gboolean is_bookmarked(const char *uri) {
    GPtrArray *a = bm_load();
    gboolean found = bm_index(a, uri) >= 0;
    g_ptr_array_unref(a);
    return found;
}

static gboolean bookmarkable(const char *uri) {
    return uri && !g_str_has_prefix(uri, "sparrow:") && !g_str_has_prefix(uri, "about:");
}

/* Adds an address to the bookmarks, or removes it. */
static void toggle_bookmark(const char *uri, const char *name) {
    if (!bookmarkable(uri)) return;
    GPtrArray *a = bm_load();
    int i = bm_index(a, uri);
    if (i >= 0) g_ptr_array_remove_index(a, i);
    else bm_add(a, uri, name, "", FALSE);
    if (bm_save(a)) status(i >= 0 ? "Bookmark removed." : "Bookmarked.", 3);
    g_ptr_array_unref(a);
    bm_changed();
}

static void set_favorite(const char *uri, gboolean fav) {
    GPtrArray *a = bm_load();
    int i = bm_index(a, uri);
    if (i >= 0) {
        ((Bm *)a->pdata[i])->fav = fav;
        bm_save(a);
    }
    g_ptr_array_unref(a);
    bm_changed();
}

/* A list of folder names for a combo box in which a new one can also be typed. */
static GtkWidget *folder_combo(GPtrArray *a, const char *now) {
    GtkWidget *c = gtk_combo_box_text_new_with_entry();
    GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        if (*b->folder && g_hash_table_add(seen, b->folder))
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), b->folder);
    }
    g_hash_table_unref(seen);
    GtkWidget *entry = gtk_bin_get_child(GTK_BIN(c));
    gtk_entry_set_text(GTK_ENTRY(entry), now);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "No folder");
    return c;
}

static const char *combo_text(GtkWidget *combo) {
    return gtk_entry_get_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(combo))));
}

/* ---------- the little editor under the star ---------- */

static struct { GtkWidget *pop, *name, *folder, *fav; char *uri; gboolean removed; } Pop;

static gboolean bm_popover_gone(gpointer pop) {
    gtk_widget_destroy(pop);
    return G_SOURCE_REMOVE;
}

static void bm_popover_closed(GtkPopover *p, gpointer d) {
    if (Pop.pop != GTK_WIDGET(p)) return;
    if (!Pop.removed) {
        GPtrArray *a = bm_load();
        int i = bm_index(a, Pop.uri);
        if (i >= 0) {
            Bm *b = a->pdata[i];
            g_free(b->title);
            g_free(b->folder);
            b->title = bm_clean(gtk_entry_get_text(GTK_ENTRY(Pop.name)));
            b->folder = bm_clean(combo_text(Pop.folder));
            b->fav = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(Pop.fav));
            bm_save(a);
        }
        g_ptr_array_unref(a);
        bm_changed();
    }
    Pop.pop = NULL;
    g_idle_add(bm_popover_gone, p);
}

static void bm_popover_remove(GtkButton *b, gpointer d) {
    GPtrArray *a = bm_load();
    int i = bm_index(a, Pop.uri);
    if (i >= 0) {
        g_ptr_array_remove_index(a, i);
        bm_save(a);
    }
    g_ptr_array_unref(a);
    Pop.removed = TRUE;
    bm_changed();
    gtk_popover_popdown(GTK_POPOVER(Pop.pop));
}

static void bm_popover_done(GtkWidget *w, gpointer d) { gtk_popover_popdown(GTK_POPOVER(Pop.pop)); }

/* The star and Ctrl+D: bookmark the page if it is not one yet, then offer to name it,
 * file it and make it a favorite. */
static void bookmark_current(void) {
    Tab *t = current_tab();
    if (!t || !bookmarkable(t->uri)) return;
    if (Pop.pop) { gtk_popover_popdown(GTK_POPOVER(Pop.pop)); return; }
    GPtrArray *a = bm_load();
    int i = bm_index(a, t->uri);
    if (i < 0) {
        bm_add(a, t->uri, t->title ? t->title : "", "", FALSE);
        if (!bm_save(a)) { g_ptr_array_unref(a); return; }
        i = a->len - 1;
        bm_changed();
    }
    Bm *b = a->pdata[i];
    g_free(Pop.uri);
    Pop.uri = g_strdup(b->uri);
    Pop.removed = FALSE;
    Pop.pop = gtk_popover_new(C.on ? B.url : B.star);       /* a phone has no star button */
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    GtkWidget *l1 = gtk_label_new("Name"), *l2 = gtk_label_new("Folder");
    gtk_label_set_xalign(GTK_LABEL(l1), 0);
    gtk_label_set_xalign(GTK_LABEL(l2), 0);
    Pop.name = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(Pop.name), b->title);
    gtk_entry_set_width_chars(GTK_ENTRY(Pop.name), C.on ? 16 : 30);
    g_signal_connect(Pop.name, "activate", G_CALLBACK(bm_popover_done), NULL);
    Pop.folder = folder_combo(a, b->folder);
    if (C.on) gtk_entry_set_width_chars(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(Pop.folder))), 12);
    Pop.fav = gtk_check_button_new_with_label("Favorite: show on the start page");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(Pop.fav), b->fav);
    GtkWidget *remove = gtk_button_new_with_label("Remove bookmark");
    GtkWidget *done = gtk_button_new_with_label("Done");
    g_signal_connect(remove, "clicked", G_CALLBACK(bm_popover_remove), NULL);
    g_signal_connect(done, "clicked", G_CALLBACK(bm_popover_done), NULL);
    gtk_grid_attach(GTK_GRID(grid), l1, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), Pop.name, 1, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), l2, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), Pop.folder, 1, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), Pop.fav, 0, 2, 3, 1);
    gtk_grid_attach(GTK_GRID(grid), remove, 0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), done, 2, 3, 1, 1);
    gtk_widget_set_halign(done, GTK_ALIGN_END);
    gtk_container_add(GTK_CONTAINER(Pop.pop), grid);
    g_signal_connect(Pop.pop, "closed", G_CALLBACK(bm_popover_closed), NULL);
    gtk_widget_show_all(Pop.pop);
    gtk_popover_popup(GTK_POPOVER(Pop.pop));
    gtk_widget_grab_focus(Pop.name);
    g_ptr_array_unref(a);
}

/* ---------- the bookmark manager ---------- */

enum { BC_FAV, BC_TITLE, BC_URI, BC_FOLDER, BC_INDEX, BC_N };

static struct {
    GtkWidget *window, *search, *filter, *view, *count;
    GtkListStore *store;
    gboolean filling;
} Man;

/* stay: the same list with a change in it, so keep to the place shown and the row chosen. */
static void bm_manager_fill(gboolean stay) {
    if (!Man.window) return;
    GPtrArray *a = bm_load();
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(Man.view));
    GtkTreeModel *model;
    GtkTreeIter it;
    char *keep = NULL;
    int chosen = -1, top = -1, bottom = -1;         /* rows */
    if (gtk_tree_selection_get_selected(sel, &model, &it)) {
        gtk_tree_model_get(model, &it, BC_URI, &keep, -1);
        GtkTreePath *p = gtk_tree_model_get_path(model, &it);
        chosen = gtk_tree_path_get_indices(p)[0];
        gtk_tree_path_free(p);
    }
    GtkTreePath *first = NULL, *last = NULL;
    if (stay && gtk_tree_view_get_visible_range(GTK_TREE_VIEW(Man.view), &first, &last)) {
        top = gtk_tree_path_get_indices(first)[0];
        bottom = gtk_tree_path_get_indices(last)[0];
        gtk_tree_path_free(first);
        gtk_tree_path_free(last);
    }
    Man.filling = TRUE;
    char *folder = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(Man.filter));
    int which = gtk_combo_box_get_active(GTK_COMBO_BOX(Man.filter));
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(Man.filter));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(Man.filter), "All bookmarks");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(Man.filter), "Favorites");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(Man.filter), "Not in a folder");
    GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
    int row = 3, active = which >= 0 && which < 3 ? which : 0;
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        if (*b->folder && g_hash_table_add(seen, b->folder)) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(Man.filter), b->folder);
            if (which >= 3 && g_strcmp0(folder, b->folder) == 0) active = row;
            row++;
        }
    }
    g_hash_table_unref(seen);
    gtk_combo_box_set_active(GTK_COMBO_BOX(Man.filter), active);
    g_free(folder);
    folder = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(Man.filter));
    char *want = g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(Man.search)), -1);
    g_object_ref(Man.store);            /* filled apart from the view, which would follow every row */
    gtk_tree_view_set_model(GTK_TREE_VIEW(Man.view), NULL);
    gtk_list_store_clear(Man.store);
    int found = -1;
    guint shown = 0;
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        if ((active == 1 && !b->fav) || (active == 2 && *b->folder) ||
            (active >= 3 && g_strcmp0(folder, b->folder) != 0))
            continue;
        if (*want) {
            char *all = g_strjoin(" ", b->title, b->uri, b->folder, NULL);
            char *low = g_utf8_casefold(all, -1);
            gboolean match = strstr(low, want) != NULL;
            g_free(low);
            g_free(all);
            if (!match) continue;
        }
        gtk_list_store_insert_with_values(Man.store, &it, -1, BC_FAV, b->fav,
            BC_TITLE, *b->title ? b->title : b->uri, BC_URI, b->uri, BC_FOLDER, b->folder,
            BC_INDEX, (int)i, -1);
        if (g_strcmp0(keep, b->uri) == 0) found = shown;
        shown++;
    }
    gtk_tree_view_set_model(GTK_TREE_VIEW(Man.view), GTK_TREE_MODEL(Man.store));
    g_object_unref(Man.store);
    /* the chosen one was deleted: the one that took its place, so that Delete can go on */
    if (found < 0 && stay && chosen >= 0 && shown) found = MIN(chosen, (int)shown - 1);
    if (found >= 0) {
        GtkTreePath *p = gtk_tree_path_new_from_indices(found, -1);
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(Man.view), p, NULL, FALSE);
        if (found < top || found > bottom) gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(Man.view), p, NULL, TRUE, 0.5, 0);
        gtk_tree_path_free(p);
    }
    if (top > 0 && shown && (found < 0 || (found >= top && found <= bottom))) {
        GtkTreePath *p = gtk_tree_path_new_from_indices(MIN(top, (int)shown - 1), -1);
        gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(Man.view), p, NULL, TRUE, 0, 0);
        gtk_tree_path_free(p);
    }
    char *msg = g_strdup_printf("%u of %u shown", shown, a->len);
    gtk_label_set_text(GTK_LABEL(Man.count), msg);
    g_free(msg);
    g_free(want);
    g_free(folder);
    g_free(keep);
    g_ptr_array_unref(a);
    Man.filling = FALSE;
}

/* Everything that shows bookmarks is brought up to date. */
static void bm_changed(void) {
    gtk_list_store_clear(B.completions);
    each_bookmark(add_completion, B.completions);
    g_clear_pointer(&B.star_uri, g_free);
    update_ui();
    Tab *t = current_tab();
    if (t && g_str_equal(t->uri, "sparrow:home") && t->view) reload_current();
    bm_manager_fill(TRUE);
}

static void bm_filter_changed(GtkWidget *w, gpointer d) {
    if (!Man.filling) bm_manager_fill(FALSE);
}

static char *bm_selected(void) {
    GtkTreeModel *model;
    GtkTreeIter it;
    char *uri = NULL;
    if (gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(Man.view)), &model, &it))
        gtk_tree_model_get(model, &it, BC_URI, &uri, -1);
    return uri;
}

static void bm_open(GtkButton *b, gpointer new_tab) {
    char *uri = bm_selected();
    if (!uri) return;
    char *to = resolve_input(uri);
    Tab *t = current_tab();
    if (new_tab || !t) tab_new(to, TRUE);
    else user_goes(t, to);
    g_free(to);
    g_free(uri);
    gtk_window_present(GTK_WINDOW(B.win));
}

static void bm_row_activated(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer d) {
    bm_open(NULL, NULL);
}

static gboolean bm_fav_later(gpointer d) {
    char *uri = Man.window ? g_object_steal_data(G_OBJECT(Man.view), "fav-of") : NULL;
    if (uri) set_favorite(uri, g_object_get_data(G_OBJECT(Man.view), "fav") != NULL);
    g_free(uri);
    return G_SOURCE_REMOVE;
}

static void bm_fav_toggled(GtkCellRendererToggle *r, char *path, gpointer d) {
    GtkTreeIter it;
    if (!gtk_tree_model_get_iter_from_string(GTK_TREE_MODEL(Man.store), &it, path)) return;
    char *uri = NULL;
    gboolean fav;
    gtk_tree_model_get(GTK_TREE_MODEL(Man.store), &it, BC_URI, &uri, BC_FAV, &fav, -1);
    g_object_set_data(G_OBJECT(Man.view), "fav", GINT_TO_POINTER(!fav));
    g_object_set_data_full(G_OBJECT(Man.view), "fav-of", uri, g_free);
    g_idle_add(bm_fav_later, NULL);     /* the list is made again: not while it handles the click */
}

static void bm_delete(GtkButton *button, gpointer d) {
    char *uri = bm_selected();
    if (!uri) return;
    GPtrArray *a = bm_load();
    int i = bm_index(a, uri);
    if (i >= 0) {
        Bm *b = a->pdata[i];
        char *detail = g_strdup_printf("%s\n%s", b->title, b->uri);
        if (confirm("Delete this bookmark?", detail, "_Delete")) {
            g_ptr_array_unref(a);
            a = bm_load();                      /* may have changed while asking */
            if ((i = bm_index(a, uri)) >= 0) {
                g_ptr_array_remove_index(a, i);
                bm_save(a);
                bm_changed();
            }
        }
        g_free(detail);
    }
    g_ptr_array_unref(a);
    g_free(uri);
}

static void bm_edit(GtkButton *button, gpointer d) {
    char *uri = bm_selected();
    if (!uri) return;
    GPtrArray *a = bm_load();
    int i = bm_index(a, uri);
    if (i < 0) { g_ptr_array_unref(a); g_free(uri); return; }
    Bm *b = a->pdata[i];
    GtkWidget *dlg = gtk_dialog_new_with_buttons("Edit bookmark", GTK_WINDOW(Man.window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Save", GTK_RESPONSE_ACCEPT, NULL);
    g_object_ref(dlg);                  /* it may go with its window, when Sparrow is told to end */
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    GtkWidget *name = gtk_entry_new(), *address = gtk_entry_new(), *folder = folder_combo(a, b->folder);
    GtkWidget *fav = gtk_check_button_new_with_label("Favorite: show on the start page");
    gtk_entry_set_text(GTK_ENTRY(name), b->title);
    gtk_entry_set_text(GTK_ENTRY(address), b->uri);
    gtk_entry_set_width_chars(GTK_ENTRY(address), 40);
    gtk_entry_set_activates_default(GTK_ENTRY(name), TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(address), TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fav), b->fav);
    const char *labels[] = { "Name", "Address", "Folder" };
    GtkWidget *fields[] = { name, address, folder };
    for (int r = 0; r < 3; r++) {
        GtkWidget *l = gtk_label_new(labels[r]);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_grid_attach(GTK_GRID(grid), l, 0, r, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), fields[r], 1, r, 1, 1);
    }
    gtk_grid_attach(GTK_GRID(grid), fav, 1, 3, 1, 1);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), grid, TRUE, TRUE, 0);
    gtk_widget_show_all(dlg);
    g_ptr_array_unref(a);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        a = bm_load();
        i = bm_index(a, uri);
        char *to = bm_clean(gtk_entry_get_text(GTK_ENTRY(address)));
        if (*to && !strstr(to, "://") && !allowed_scheme(to)) {
            char *whole = resolve_input(to);        /* "example.org": the start page links to it */
            if (is_web(whole) && g_str_equal(strstr(whole, "://") + 3, to)) {
                g_free(to);
                to = g_strdup(whole);
            }
            g_free(whole);
        }
        if (i >= 0 && *to) {
            int other = bm_index(a, to);
            if (other >= 0 && other != i) {
                status("Another bookmark already has that address.", 6);
            } else {
                b = a->pdata[i];
                g_free(b->uri);
                g_free(b->title);
                g_free(b->folder);
                b->uri = g_steal_pointer(&to);
                b->title = bm_clean(gtk_entry_get_text(GTK_ENTRY(name)));
                b->folder = bm_clean(combo_text(folder));
                b->fav = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(fav));
                bm_save(a);
            }
        }
        g_free(to);
        g_ptr_array_unref(a);
        bm_changed();
    }
    gtk_widget_destroy(dlg);
    g_object_unref(dlg);
    g_free(uri);
}

/* Swaps the selected bookmark with the one shown above or below it. */
static void bm_move(GtkButton *button, gpointer down) {
    GtkTreeModel *model;
    GtkTreeIter it, other;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(Man.view));
    if (!gtk_tree_selection_get_selected(sel, &model, &it)) return;
    other = it;
    if (down ? !gtk_tree_model_iter_next(model, &other) : !gtk_tree_model_iter_previous(model, &other))
        return;
    int i, j;
    gtk_tree_model_get(model, &it, BC_INDEX, &i, -1);
    gtk_tree_model_get(model, &other, BC_INDEX, &j, -1);
    GPtrArray *a = bm_load();
    if (i >= 0 && j >= 0 && i < (int)a->len && j < (int)a->len) {
        gpointer tmp = a->pdata[i];
        a->pdata[i] = a->pdata[j];
        a->pdata[j] = tmp;
        bm_save(a);
    }
    g_ptr_array_unref(a);
    bm_changed();
}

/* The format every browser can read and write ("Netscape bookmark file"). */
static void bm_export_to(const char *path) {
    GPtrArray *a = bm_load();
    GString *s = g_string_new("<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
        "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
        "<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n");
    GPtrArray *folders = g_ptr_array_new();
    g_ptr_array_add(folders, "");
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        if (*b->folder && !g_ptr_array_find_with_equal_func(folders, b->folder, g_str_equal, NULL))
            g_ptr_array_add(folders, b->folder);
    }
    for (guint f = 0; f < folders->len; f++) {
        const char *folder = folders->pdata[f];
        if (*folder) {
            char *h = g_markup_printf_escaped("<DT><H3>%s</H3>\n<DL><p>\n", folder);
            g_string_append(s, h);
            g_free(h);
        }
        for (guint i = 0; i < a->len; i++) {
            Bm *b = a->pdata[i];
            if (g_strcmp0(b->folder, folder) != 0) continue;
            /* other browsers skip an attribute they do not know */
            char *l = g_markup_printf_escaped(b->fav ? "<DT><A HREF=\"%s\" SPARROW_FAVORITE=\"1\">%s</A>\n"
                                                     : "<DT><A HREF=\"%s\">%s</A>\n", b->uri, b->title);
            g_string_append(s, l);
            g_free(l);
        }
        if (*folder) g_string_append(s, "</DL><p>\n");
    }
    g_string_append(s, "</DL><p>\n");
    gboolean ok = g_file_set_contents(path, s->str, -1, NULL);
    char *msg = g_strdup_printf(ok ? "Exported %u bookmarks." : "Could not write the file.", a->len);
    status(msg, 6);
    g_free(msg);
    g_ptr_array_unref(folders);
    g_ptr_array_unref(a);
    g_string_free(s, TRUE);
}

static char *bm_unescape(const char *s) {
    GString *out = g_string_new(NULL);
    while (*s) {
        static const struct { const char *from, *to; } e[] = {
            { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" },
            { "&#39;", "'" }, { "&apos;", "'" } };
        guint k = 0;
        while (k < G_N_ELEMENTS(e) && !g_str_has_prefix(s, e[k].from)) k++;
        if (k < G_N_ELEMENTS(e)) {
            g_string_append(out, e[k].to);
            s += strlen(e[k].from);
        } else {
            g_string_append_c(out, *s++);
        }
    }
    return g_string_free(out, FALSE);
}

enum { BM_MOST = 5000 };        /* the list is read whole each time it is needed */

/* The addresses already in the list. */
static GHashTable *bm_addresses(GPtrArray *a) {
    GHashTable *have = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint i = 0; i < a->len; i++) g_hash_table_add(have, g_strdup(((Bm *)a->pdata[i])->uri));
    return have;
}

/* Reads the same format; only web addresses and local files, none twice. Returns how many were added. */
static int bm_import_text(const char *text, GPtrArray *a) {
    GRegex *re = g_regex_new("<h3[^>]*>(.*?)</h3>|<a\\s[^<>]*?href=\"([^\"]*)\"([^>]*)>(.*?)</a>|(</dl>)",
                             G_REGEX_CASELESS | G_REGEX_DOTALL | G_REGEX_RAW, 0, NULL);  /* RAW: else it is very slow */
    GMatchInfo *m = NULL;
    GPtrArray *stack = g_ptr_array_new_with_free_func(g_free);
    GHashTable *have = bm_addresses(a);
    int added = 0;
    for (g_regex_match(re, text, 0, &m); g_match_info_matches(m) && a->len < BM_MOST; g_match_info_next(m, NULL)) {
        char *folder = g_match_info_fetch(m, 1), *href = g_match_info_fetch(m, 2),
             *more = g_match_info_fetch(m, 3), *title = g_match_info_fetch(m, 4), *end = g_match_info_fetch(m, 5);
        int heading = -1;               /* a folder without a name still has an end */
        g_match_info_fetch_pos(m, 1, &heading, NULL);
        if (heading >= 0) {
            g_ptr_array_add(stack, *folder ? bm_unescape(folder)
                            : g_strdup(stack->len ? stack->pdata[stack->len - 1] : ""));
        } else if (end && *end) {
            if (stack->len) g_ptr_array_remove_index(stack, stack->len - 1);
        } else if (href) {
            char *uri = bm_unescape(href), *name = bm_unescape(title ? title : "");
            if ((g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://") ||
                 g_str_has_prefix(uri, "file:///")) &&
                strlen(uri) < 4000 && g_hash_table_add(have, g_strdup(uri))) {
                bm_add(a, uri, name, stack->len ? stack->pdata[stack->len - 1] : "",
                       more && strstr(more, "SPARROW_FAVORITE=\"1\"") != NULL);
                added++;
            }
            g_free(uri);
            g_free(name);
        }
        g_free(folder);
        g_free(href);
        g_free(more);
        g_free(title);
        g_free(end);
    }
    g_match_info_free(m);
    g_regex_unref(re);
    g_ptr_array_unref(stack);
    g_hash_table_unref(have);
    return added;
}

static void bm_import_from(const char *path) {
    char *text = NULL;
    gsize n = 0;
    if (!g_file_get_contents(path, &text, &n, NULL) || n > 20 * 1024 * 1024) {
        status("Could not read that file.", 6);
        g_free(text);
        return;
    }
    char *valid = g_utf8_make_valid(text, n);
    GPtrArray *a = bm_load();
    int added = bm_import_text(valid, a);
    if (added) bm_save(a);
    char *msg = g_strdup_printf("Imported %d new bookmark%s.%s", added, added == 1 ? "" : "s",
        a->len >= BM_MOST ? " Sparrow keeps at most 5000, so the rest of the file was left out." : "");
    status(msg, 8);
    g_free(msg);
    g_ptr_array_unref(a);
    g_free(valid);
    g_free(text);
    bm_changed();
}

static void bm_file(GtkButton *button, gpointer export) {
    GtkWidget *c = gtk_file_chooser_dialog_new(export ? "Export bookmarks" : "Import bookmarks",
        GTK_WINDOW(Man.window), export ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, export ? "_Export" : "_Import", GTK_RESPONSE_ACCEPT, NULL);
    if (export) {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(c), "bookmarks.html");
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(c), TRUE);
    }
    if (gtk_dialog_run(GTK_DIALOG(c)) == GTK_RESPONSE_ACCEPT) {
        char *f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(c));
        if (f && export) bm_export_to(f);
        else if (f) bm_import_from(f);
        g_free(f);
    }
    gtk_widget_destroy(c);
}

static gboolean bm_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if (e->keyval == GDK_KEY_Delete && gtk_widget_has_focus(Man.view)) { bm_delete(NULL, NULL); return TRUE; }
    if (e->keyval == GDK_KEY_Escape) { gtk_widget_destroy(Man.window); return TRUE; }
    return FALSE;
}

static GtkWidget *bm_button(GtkWidget *row, const char *label, GCallback cb, gpointer d) {
    GtkWidget *b = gtk_button_new_with_label(label);
    g_signal_connect(b, "clicked", cb, d);
    gtk_box_pack_start(GTK_BOX(row), b, FALSE, FALSE, 0);
    return b;
}

static void show_bookmarks(void) {
    if (Man.window) {
        gtk_window_present(GTK_WINDOW(Man.window));
        return;
    }
    Man.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(Man.window), "Bookmarks");
    gtk_window_set_transient_for(GTK_WINDOW(Man.window), GTK_WINDOW(B.win));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(Man.window), TRUE);
    fit_window(GTK_WINDOW(Man.window), 720, 440);
    g_signal_connect(Man.window, "destroy", G_CALLBACK(gtk_widget_destroyed), &Man.window);
    g_signal_connect(Man.window, "key-press-event", G_CALLBACK(bm_key), NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    Man.search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(Man.search), "Search bookmarks");
    Man.filter = gtk_combo_box_text_new();
    gtk_box_pack_start(GTK_BOX(top), Man.search, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(top), Man.filter, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), top, FALSE, FALSE, 0);

    Man.store = gtk_list_store_new(BC_N, G_TYPE_BOOLEAN, G_TYPE_STRING, G_TYPE_STRING,
                                   G_TYPE_STRING, G_TYPE_INT);
    Man.view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(Man.store));
    g_object_unref(Man.store);
    GtkCellRenderer *toggle = gtk_cell_renderer_toggle_new();
    g_signal_connect(toggle, "toggled", G_CALLBACK(bm_fav_toggled), NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(Man.view),
        gtk_tree_view_column_new_with_attributes("Favorite", toggle, "active", BC_FAV, NULL));
    const char *titles[] = { "Name", "Address", "Folder" };
    const int columns[] = { BC_TITLE, BC_URI, BC_FOLDER };
    for (int i = 0; i < 3; i++) {
        GtkCellRenderer *text = gtk_cell_renderer_text_new();
        g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(titles[i], text,
            "text", columns[i], NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_column_set_sizing(col, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(col, i == 2 ? 120 : 250);
        gtk_tree_view_column_set_expand(col, i < 2);
        gtk_tree_view_append_column(GTK_TREE_VIEW(Man.view), col);
    }
    g_signal_connect(Man.view, "row-activated", G_CALLBACK(bm_row_activated), NULL);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroll), Man.view);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    bm_button(row, "Open", G_CALLBACK(bm_open), NULL);
    bm_button(row, "New tab", G_CALLBACK(bm_open), GINT_TO_POINTER(1));
    bm_button(row, "Edit...", G_CALLBACK(bm_edit), NULL);
    bm_button(row, "Delete", G_CALLBACK(bm_delete), NULL);
    bm_button(row, "Move up", G_CALLBACK(bm_move), NULL);
    bm_button(row, "Move down", G_CALLBACK(bm_move), GINT_TO_POINTER(1));
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    GtkWidget *row2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    bm_button(row2, "Import...", G_CALLBACK(bm_file), NULL);
    bm_button(row2, "Export...", G_CALLBACK(bm_file), GINT_TO_POINTER(1));
    bm_button(row2, "From a browser...", G_CALLBACK(on_import_browser), NULL);
    Man.count = gtk_label_new("");
    gtk_box_pack_end(GTK_BOX(row2), Man.count, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row2, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(Man.window), box);
    g_signal_connect(Man.search, "search-changed", G_CALLBACK(bm_filter_changed), NULL);
    g_signal_connect(Man.filter, "changed", G_CALLBACK(bm_filter_changed), NULL);
    bm_manager_fill(FALSE);
    fit_to_screen(Man.window);
    gtk_widget_show_all(Man.window);
}
