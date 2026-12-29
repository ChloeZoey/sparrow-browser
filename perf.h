/* "How is Sparrow running": a window of live numbers. It reads /proc for the
 * browser's processes and asks each loaded tab's page process for its memory.
 * Nothing runs while the window is closed. Included by sparrow.c. */

typedef struct {
    long browser, web, network, gpu, player, helpers;     /* PSS in KB */
    int n_web, n_player;
    int processes, threads;                               /* Sparrow and its helpers */
    guint64 ticks;                                        /* processor time of all */
} Sample;

static struct {
    GtkWidget *win, *ram_bar, *ram_text, *sparrow_text, *cpu_text, *other_text, *data_text, *stored_text, *gfx_text;
    GtkWidget *sleep_button, *go_button;
    GtkListStore *store;
    GtkWidget *list;
    guint timer;
    guint64 last_ticks;
    gint64 last_time;
    double cpu;
} P;

static long read_kb(const char *path, const char *field) {
    char *text = NULL;
    long v = -1;
    if (g_file_get_contents(path, &text, NULL, NULL)) {
        char *p = strstr(text, field);
        if (p) v = atol(p + strlen(field));
    }
    g_free(text);
    return v;
}

/* The browser, and everything it started (page processes sit under bwrap). */
static void sample_processes(Sample *s) {
    memset(s, 0, sizeof *s);
    GHashTable *parent = g_hash_table_new(g_direct_hash, g_direct_equal);
    GHashTable *kind = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
    GHashTable *time = g_hash_table_new(g_direct_hash, g_direct_equal);
    GDir *d = g_dir_open("/proc", 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        if (!g_ascii_isdigit(*n)) continue;
        char *path = g_strdup_printf("/proc/%s/stat", n), *stat = NULL;
        if (g_file_get_contents(path, &stat, NULL, NULL)) {
            char *open = strchr(stat, '('), *close = strrchr(stat, ')');
            unsigned long ut = 0, st = 0;
            int ppid = 0;
            if (open && close && close > open) {
                if (sscanf(close + 2, "%*c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu",
                           &ppid, &ut, &st) == 3) {
                    int pid = atoi(n);
                    g_hash_table_insert(parent, GINT_TO_POINTER(pid), GINT_TO_POINTER(ppid));
                    g_hash_table_insert(time, GINT_TO_POINTER(pid), GSIZE_TO_POINTER(ut + st));
                    g_hash_table_insert(kind, GINT_TO_POINTER(pid),
                                        g_strndup(open + 1, MIN(close - open - 1, 15)));
                }
            }
        }
        g_free(stat);
        g_free(path);
    }
    if (d) g_dir_close(d);

    int me = getpid();
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, parent);
    while (g_hash_table_iter_next(&it, &k, &v)) {
        /* walk up to see whether this process descends from the browser */
        int pid = GPOINTER_TO_INT(k), up = pid;
        gboolean ours = FALSE;
        for (int hops = 0; hops < 12 && up > 1; hops++) {
            if (up == me) { ours = TRUE; break; }
            up = GPOINTER_TO_INT(g_hash_table_lookup(parent, GINT_TO_POINTER(up)));
        }
        if (!ours) continue;
        char *path = g_strdup_printf("/proc/%d/smaps_rollup", pid);
        long kb = read_kb(path, "\nPss:");
        g_free(path);
        if (kb < 0) continue;
        const char *comm = g_hash_table_lookup(kind, k);
        s->ticks += GPOINTER_TO_SIZE(g_hash_table_lookup(time, k));
        char *tasks = g_strdup_printf("/proc/%d/task", pid);
        GDir *td = g_dir_open(tasks, 0, NULL);
        while (td && g_dir_read_name(td)) s->threads++;
        if (td) g_dir_close(td);
        g_free(tasks);
        if (!g_str_equal(g_hash_table_lookup(kind, k) ? (const char *)g_hash_table_lookup(kind, k) : "", "bwrap"))
            s->processes++;
        if (pid == me) s->browser += kb;
        else if (g_str_has_prefix(comm, "WebKitWebProces")) { s->web += kb; s->n_web++; }
        else if (g_str_has_prefix(comm, "WebKitNetworkPr")) s->network += kb;
        else if (g_str_has_prefix(comm, "WebKitGPUProces")) s->gpu += kb;
        else if (g_str_equal(comm, "mpv")) { s->player += kb; s->n_player++; }
        else s->helpers += kb;
    }
    g_hash_table_unref(parent);
    g_hash_table_unref(kind);
    g_hash_table_unref(time);
}

static char *kb_text(long kb) {
    return kb >= 1024 * 10 ? g_strdup_printf("%ld MB", kb / 1024)
         : kb >= 1024 ? g_strdup_printf("%.1f MB", kb / 1024.0)
         : g_strdup_printf("%ld KB", kb);
}

static void stats_reply(GObject *o, GAsyncResult *r, gpointer page) {
    WebKitUserMessage *reply = webkit_web_view_send_message_to_page_finish(
        WEBKIT_WEB_VIEW(o), r, NULL);
    Tab *t = tab_of_page(page);
    if (reply && t) {
        GVariant *v = webkit_user_message_get_parameters(reply);
        guint64 pss = 0, priv = 0;
        guint64 tag = 0;
        if (v && g_variant_is_of_type(v, G_VARIANT_TYPE("(ttt)"))) {
            g_variant_get(v, "(ttt)", &pss, &priv, &tag);
            t->pss_kb = pss;
            t->process_tag = tag;
        }
    }
    g_clear_object(&reply);
    g_object_unref(page);
}

static const char *tab_state(Tab *t) {
    if (!t->view) return "Asleep: no memory used";
    if (t == current_tab()) return "Showing";
    if (webkit_web_view_is_playing_audio(t->view)) return "In background, playing sound";
    return t->keep ? "In background (kept loaded)" : "In background";
}

static void perf_stored(gpointer unused) {
    if (!P.win) return;
    char *c = g_format_size(Store.cache_total), *d = g_format_size(Store.data_total);
    char *line = g_strdup_printf("Page cache: %s, %s. Site data (local storage, databases): %s, "
        "kept by %u site%s.", page_cache_on() ? "on" : "off (Settings, Connection and cache)",
        c, d, Store.sites ? Store.sites->len : 0, Store.sites && Store.sites->len == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(P.stored_text), line);
    g_free(line); g_free(c); g_free(d);
}

static gboolean perf_refresh(gpointer d) {
    if (!P.win) return G_SOURCE_REMOVE;
    Sample s;
    sample_processes(&s);
    gint64 now = g_get_monotonic_time();
    if (P.last_time) {
        double secs = (now - P.last_time) / 1e6;
        P.cpu = secs > 0 && s.ticks >= P.last_ticks
              ? (double)(s.ticks - P.last_ticks) / sysconf(_SC_CLK_TCK) / secs * 100 : 0;
    }
    P.last_ticks = s.ticks;
    P.last_time = now;

    long total = meminfo_mb("MemTotal:"), avail = meminfo_mb("MemAvailable:");
    long swap = meminfo_mb("SwapTotal:"), swap_free = meminfo_mb("SwapFree:");
    long sparrow = s.browser + s.web + s.network + s.gpu + s.player + s.helpers;
    if (total > 0) {
        gtk_level_bar_set_value(GTK_LEVEL_BAR(P.ram_bar), (double)(total - avail) / total);
        char *t1 = g_strdup_printf("%ld MB of %ld MB in use; %ld MB free for programs "
            "(including what the system can reclaim from its caches)", total - avail, total, avail);
        gtk_label_set_text(GTK_LABEL(P.ram_text), t1);
        g_free(t1);
    }

    char *a = kb_text(s.browser), *b = kb_text(s.web), *c = kb_text(s.network),
         *e = kb_text(sparrow), *f = kb_text(s.player + s.gpu + s.helpers);
    char *share = total > 0 ? g_strdup_printf(" (%.0f%% of the computer's memory)",
                                              sparrow / 1024.0 / total * 100) : g_strdup("");
    char *line = g_strdup_printf("Sparrow in total: %s%s\nBrowser window %s, %d page process%s %s, "
        "network %s, other %s%s", e, share, a, s.n_web, s.n_web == 1 ? "" : "es", b, c, f,
        s.n_player ? " (includes the video player)" : "");
    gtk_label_set_text(GTK_LABEL(P.sparrow_text), line);
    char *gfx = graphics_line();
    gtk_label_set_text(GTK_LABEL(P.gfx_text), gfx);
    g_free(gfx);
    g_free(line); g_free(share); g_free(a); g_free(b); g_free(c); g_free(e); g_free(f);

    char *load = NULL;
    g_file_get_contents("/proc/loadavg", &load, NULL, NULL);
    double l1 = load ? g_ascii_strtod(load, NULL) : 0;
    g_free(load);
    long psi = -1;
    char *pressure = NULL;
    if (g_file_get_contents("/proc/pressure/memory", &pressure, NULL, NULL) &&
        strstr(pressure, "avg10=")) psi = (long)(g_ascii_strtod(strstr(pressure, "avg10=") + 6, NULL) + 0.5);
    g_free(pressure);
    line = g_strdup_printf("Sparrow is using about %.0f%% of one processor core (of %u). "
        "It runs %d program%s with %d threads in all; the computer's load is %.2f.",
        P.cpu, g_get_num_processors(), s.processes, s.processes == 1 ? "" : "s", s.threads, l1);
    gtk_label_set_text(GTK_LABEL(P.cpu_text), line);
    g_free(line);

    GString *other = g_string_new(NULL);
    if (swap > 0)
        g_string_append_printf(other, "Swap: %ld of %ld MB used%s. ", swap - swap_free, swap,
            swap - swap_free > swap / 2 && swap - swap_free > 100 ? " (high: the computer is "
            "short of memory)" : "");
    else
        g_string_append(other, "No swap: if memory runs out, the system ends a program. ");
    if (psi >= 0)
        g_string_append_printf(other, "Waiting for memory: %ld%% of the last 10 seconds%s.", psi,
            psi >= 10 ? " (the computer is struggling)" : "");
    gtk_label_set_text(GTK_LABEL(P.other_text), other->str);
    g_string_free(other, TRUE);

    int loaded = 0, asleep = 0;
    for (GList *l = B.tabs; l; l = l->next)
        if (((Tab *)l->data)->view) loaded++; else asleep++;
    char *down = g_format_size(B.bytes_total);
    line = g_strdup_printf("%d tab%s: %d loaded (up to %d kept), %d asleep. Downloaded since "
        "Sparrow started: %s. Ads and trackers stopped: %u requests.",
        loaded + asleep, loaded + asleep == 1 ? "" : "s", loaded, B.max_live, asleep, down,
        B.blocked_total);
    gtk_label_set_text(GTK_LABEL(P.data_text), line);
    g_free(line);
    g_free(down);

    static int round;
    if (round++ % 3 == 0) store_refresh(perf_stored, NULL);     /* disk numbers: every 6 s */

    /* Rows are changed in place: emptying the list would lose the tab chosen in it. First
     * the rows of tabs that were closed go. */
    GtkTreeModel *rows = GTK_TREE_MODEL(P.store);
    GtkTreeIter it;
    gboolean more = gtk_tree_model_get_iter_first(rows, &it);
    while (more) {
        gpointer page;
        gtk_tree_model_get(rows, &it, 6, &page, -1);
        more = tab_of_page(page) ? gtk_tree_model_iter_next(rows, &it) : gtk_list_store_remove(P.store, &it);
    }

    /* ask each loaded tab for its memory; the answers show at the next refresh */
    GHashTable *seen = g_hash_table_new(g_int64_hash, g_int64_equal);
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (t->view)
            webkit_web_view_send_message_to_page(t->view, webkit_user_message_new("stats", NULL),
                NULL, stats_reply, g_object_ref(t->page));
        gboolean shared = t->view && t->process_tag &&
                          g_hash_table_contains(seen, &t->process_tag);
        if (t->view && t->process_tag) g_hash_table_add(seen, &t->process_tag);
        char *mem = !t->view ? g_strdup("0") : !t->pss_kb ? g_strdup("...")
                  : shared ? g_strdup("shared") : kb_text(t->pss_kb);
        char *data = g_format_size(t->bytes);
        char *title = g_utf8_make_valid(t->title && *t->title ? t->title : t->uri, -1);
        char *host = is_web(t->uri) ? host_of(t->uri) : g_strdup("Sparrow page");
        guint64 kept_cache = 0, kept_data = 0;
        if (is_web(t->uri)) store_for(host, &kept_cache, &kept_data);
        char *kept = g_format_size(kept_cache + kept_data);
        gpointer page = NULL;
        for (more = gtk_tree_model_get_iter_first(rows, &it); more; more = gtk_tree_model_iter_next(rows, &it)) {
            gtk_tree_model_get(rows, &it, 6, &page, -1);
            if (page == t->page) break;
        }
        if (!more) gtk_list_store_append(P.store, &it);
        gtk_list_store_set(P.store, &it, 0, title, 1, host,
            2, tab_state(t), 3, mem, 4, (int)(t->view && !shared ? t->pss_kb : 0), 5, data,
            6, t->page, 7, kept, -1);
        g_free(mem); g_free(data); g_free(title); g_free(host); g_free(kept);
    }
    g_hash_table_unref(seen);
    return G_SOURCE_CONTINUE;
}

static Tab *perf_selected(void) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(P.list));
    GtkTreeModel *m;
    GtkTreeIter it;
    gpointer page = NULL;
    if (gtk_tree_selection_get_selected(sel, &m, &it)) gtk_tree_model_get(m, &it, 6, &page, -1);
    return page ? tab_of_page(page) : NULL;
}

static void perf_go(void) {
    Tab *t = perf_selected();
    if (t) show_tab(t);
}

static void on_perf_row(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer d) {
    perf_go();
}

static void on_perf_go(GtkButton *b, gpointer d) { perf_go(); }

static void on_perf_sleep(GtkButton *b, gpointer d) {
    Tab *t = perf_selected();
    if (!t || !t->view) return;
    if (t == current_tab()) {
        status("The tab you are looking at stays loaded. Switch to another one first.", 5);
        return;
    }
    if (tab_protected(t)) {
        status("That tab has typed text or a login in it, so it is not put to sleep.", 6);
        return;
    }
    tab_unload(t);
    perf_refresh(NULL);
}

static gboolean on_perf_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if (e->keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_destroy(w);
    return TRUE;
}

static void on_gfx_report(GtkButton *b, gpointer d) { tab_new("webkit://gpu", TRUE); }

static void on_perf_destroy(GtkWidget *w, gpointer d) {
    if (P.timer) g_source_remove(P.timer);
    P.timer = 0;
    P.win = NULL;
}

static GtkWidget *perf_label(void) {
    GtkWidget *l = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 80);
    return l;
}

static void show_performance(void) {
    if (P.win) {
        gtk_window_present(GTK_WINDOW(P.win));
        return;
    }
    P.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(P.win), "How Sparrow is running");
    gtk_window_set_transient_for(GTK_WINDOW(P.win), GTK_WINDOW(B.win));
    fit_window(GTK_WINDOW(P.win), 740, 520);
    g_signal_connect(P.win, "destroy", G_CALLBACK(on_perf_destroy), NULL);
    g_signal_connect(P.win, "key-press-event", G_CALLBACK(on_perf_key), NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);

    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(head), gtk_image_new_from_icon_name(APP_ID, GTK_ICON_SIZE_DIALOG),
                       FALSE, FALSE, 0);
    GtkWidget *hl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hl), "<big><b>How Sparrow is running</b></big>\n"
                                        "<small>A small bird keeps small appetites.</small>");
    gtk_label_set_xalign(GTK_LABEL(hl), 0);
    gtk_box_pack_start(GTK_BOX(head), hl, FALSE, FALSE, 0);
    add(box, head);
    add(box, heading("Memory"));
    P.ram_bar = gtk_level_bar_new_for_interval(0, 1);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_LOW, 0.6);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_HIGH, 0.85);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_FULL, 1.0);
    add(box, P.ram_bar);
    P.ram_text = perf_label();
    add(box, P.ram_text);
    P.sparrow_text = perf_label();
    add(box, P.sparrow_text);
    P.other_text = perf_label();
    add(box, P.other_text);
    add(box, heading("Processor and activity"));
    P.cpu_text = perf_label();
    add(box, P.cpu_text);
    P.data_text = perf_label();
    add(box, P.data_text);
    P.stored_text = perf_label();
    add(box, P.stored_text);
    P.gfx_text = perf_label();
    add(box, P.gfx_text);
    GtkWidget *report = gtk_button_new_with_label("Engine's graphics report...");
    gtk_widget_set_halign(report, GTK_ALIGN_START);
    g_signal_connect(report, "clicked", G_CALLBACK(on_gfx_report), NULL);
    add(box, report);

    add(box, heading("Tabs (biggest first)"));
    P.store = gtk_list_store_new(8, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                                 G_TYPE_INT, G_TYPE_STRING, G_TYPE_POINTER, G_TYPE_STRING);
    GtkTreeSortable *sort = GTK_TREE_SORTABLE(P.store);
    gtk_tree_sortable_set_sort_column_id(sort, 4, GTK_SORT_DESCENDING);
    P.list = gtk_tree_view_new_with_model(GTK_TREE_MODEL(P.store));
    const char *names[] = { "Tab", "Site", "State", "Memory", NULL, "Downloaded", NULL, "Kept on disk" };
    for (int i = 0; i < 8; i++) {
        if (!names[i]) continue;
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        if (i == 0) g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(names[i], r, "text", i, NULL);
        if (i == 0) {
            gtk_tree_view_column_set_expand(col, TRUE);
            gtk_tree_view_column_set_min_width(col, 160);
        }
        if (i == 3) gtk_tree_view_column_set_sort_column_id(col, 4);
        gtk_tree_view_append_column(GTK_TREE_VIEW(P.list), col);
    }
    g_signal_connect(P.list, "row-activated", G_CALLBACK(on_perf_row), NULL);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 130);  /* about five tabs */
    gtk_container_add(GTK_CONTAINER(scroll), P.list);
    gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    P.go_button = gtk_button_new_with_label("Go to tab");
    P.sleep_button = gtk_button_new_with_label("Put tab to sleep");
    g_signal_connect(P.go_button, "clicked", G_CALLBACK(on_perf_go), NULL);
    g_signal_connect(P.sleep_button, "clicked", G_CALLBACK(on_perf_sleep), NULL);
    gtk_widget_set_tooltip_text(P.sleep_button,
        "Frees the memory of the chosen tab. It loads again when you open it.");
    add(row, P.go_button);
    add(row, P.sleep_button);
    GtkWidget *hint = gtk_label_new("Updates every two seconds while this window is open.");
    gtk_widget_set_halign(hint, GTK_ALIGN_END);
    gtk_box_pack_end(GTK_BOX(row), hint, TRUE, TRUE, 0);
    add(box, row);
    gtk_container_add(GTK_CONTAINER(P.win), box);

    P.last_time = 0;
    perf_refresh(NULL);
    P.timer = g_timeout_add_seconds(2, perf_refresh, NULL);
    fit_to_screen(P.win);
    gtk_widget_grab_focus(P.list);      /* before it is shown, else the first line of text is selected */
    gtk_widget_show_all(P.win);
}
