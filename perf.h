/* "How is Sparrow running": a window of live numbers. It reads /proc for the
 * browser's processes and asks each loaded tab's page process for its memory.
 * Nothing runs while the window is closed. Included by sparrow.c. */

typedef struct {
    long browser, web, network, gpu, player, helpers;     /* PSS in KB */
    int n_web, n_player;
    int processes, threads;                               /* Sparrow and its helpers */
    guint64 ticks;                                        /* processor time of all */
} Sample;

/* The figures shown: four large ones on top, the rest as rows in cards. */
enum { F_RAM, F_SPARROW, F_CPU, F_BLOCKED, F_PAGES, F_WINDOW, F_NETWORK, F_HELPERS, F_TABS,
       F_DOWN, F_PROGRAMS, F_SWAP, F_WAIT, F_LOAD, F_CACHE, F_SITES, F_GFX, F_N };

static struct {
    GtkWidget *win, *ram_bar;
    struct { const char *name; GtkWidget *value, *more; } f[F_N];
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

static char *mb_text(long mb) {
    return mb >= 1024 ? g_strdup_printf("%.1f GB", mb / 1024.0) : g_strdup_printf("%ld MB", mb);
}

/* 1.4 of 7.7 GB, 612 of 990 MB */
static char *mb_of(long mb, long total) {
    return total >= 1024 ? g_strdup_printf("%.1f of %.1f GB", mb / 1024.0, total / 1024.0)
                         : g_strdup_printf("%ld of %ld MB", mb, total);
}

static const char *tab_state(Tab *t, const char **icon) {
    *icon = "weather-clear-night";
    if (!t->view) return "Asleep";
    *icon = "view-reveal|object-select";
    if (t == current_tab()) return "Showing";
    *icon = "audio-volume-high";
    if (webkit_web_view_is_playing_audio(t->view)) return "Playing sound";
    *icon = "view-paged|view-dual";
    return t->keep ? "Kept loaded" : "In background";
}

/* Shows a figure and the small line with it; both are freed. */
static void figure(int f, char *value, char *more) {
    gtk_label_set_text(GTK_LABEL(P.f[f].value), value);
    gtk_label_set_text(GTK_LABEL(P.f[f].more), more ? more : "");
    gtk_widget_set_visible(P.f[f].more, more && *more);
    g_free(value);
    g_free(more);
}

static void perf_stored(gpointer unused) {
    if (!P.win) return;
    guint n = Store.sites ? Store.sites->len : 0;
    figure(F_CACHE, page_cache_on() ? g_format_size(Store.cache_total) : g_strdup("Off"),
        g_strdup(page_cache_on() ? "Files of pages, for faster second visits"
                                 : "Settings, Connection and cache"));
    figure(F_SITES, g_format_size(Store.data_total),
        g_strdup_printf("Kept by %u site%s", n, n == 1 ? "" : "s"));
}

static void on_perf_chosen(GtkTreeSelection *sel, gpointer d);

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
        char *left = mb_text(avail);
        gtk_level_bar_set_value(GTK_LEVEL_BAR(P.ram_bar), (double)(total - avail) / total);
        figure(F_RAM, mb_of(total - avail, total), g_strdup_printf("%s free for programs", left));
        g_free(left);
    }
    figure(F_SPARROW, kb_text(sparrow), total > 0
        ? g_strdup_printf("%.0f%% of all memory", sparrow / 1024.0 / total * 100) : NULL);
    figure(F_CPU, g_strdup_printf("%.0f%%", P.cpu), g_strdup("of one processor core"));
    figure(F_BLOCKED, g_strdup_printf("%u", B.blocked_total), g_strdup("ads and trackers"));

    figure(F_PAGES, kb_text(s.web), g_strdup_printf("%d page process%s", s.n_web, s.n_web == 1 ? "" : "es"));
    figure(F_WINDOW, kb_text(s.browser), NULL);
    figure(F_NETWORK, kb_text(s.network), NULL);
    figure(F_HELPERS, kb_text(s.player + s.gpu + s.helpers),
        s.n_player ? g_strdup("The video player and helpers") : NULL);

    char *load = NULL;
    g_file_get_contents("/proc/loadavg", &load, NULL, NULL);
    double l1 = load ? g_ascii_strtod(load, NULL) : 0;
    g_free(load);
    guint cores = g_get_num_processors();
    figure(F_LOAD, g_strdup_printf("%.2f", l1), l1 > cores * 1.5
        ? g_strdup_printf("Busy: more than its %u core%s can do at once", cores, cores == 1 ? "" : "s")
        : g_strdup_printf("%u processor core%s", cores, cores == 1 ? "" : "s"));
    figure(F_PROGRAMS, g_strdup_printf("%d", s.processes), g_strdup_printf("%d threads in all", s.threads));

    if (swap > 0)
        figure(F_SWAP, mb_of(swap - swap_free, swap), swap - swap_free > swap / 2 && swap - swap_free > 100
            ? g_strdup("High: the computer is short of memory") : NULL);
    else
        figure(F_SWAP, g_strdup("None"), g_strdup("If memory runs out, the system ends a program"));
    char *pressure = NULL;
    long psi = -1;
    if (g_file_get_contents("/proc/pressure/memory", &pressure, NULL, NULL) &&
        strstr(pressure, "avg10=")) psi = (long)(g_ascii_strtod(strstr(pressure, "avg10=") + 6, NULL) + 0.5);
    g_free(pressure);
    figure(F_WAIT, psi < 0 ? g_strdup("Not known") : g_strdup_printf("%ld%%", psi), psi < 0 ? NULL
        : g_strdup(psi >= 10 ? "The computer is struggling" : "of the last 10 seconds"));

    int loaded = 0, asleep = 0;
    for (GList *l = B.tabs; l; l = l->next)
        if (((Tab *)l->data)->view) loaded++; else asleep++;
    figure(F_TABS, g_strdup_printf("%d loaded, %d asleep", loaded, asleep),
        g_strdup_printf("Up to %d stay%s loaded", B.max_live, B.max_live == 1 ? "s" : ""));
    figure(F_DOWN, received(B.bytes_total, B.unsized), g_strdup("Since Sparrow started"));
    char *drawn = NULL;
    const char *card = graphics_state(&drawn);
    figure(F_GFX, g_strdup(card), drawn);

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
        char *mem = !t->view ? g_strdup("none") : !t->pss_kb ? g_strdup("...")
                  : shared ? g_strdup("shared") : kb_text(t->pss_kb);
        char *data = received(t->bytes, t->unsized);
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
        const char *icons, *state = tab_state(t, &icons);
        char *icon = icon_of(icons);
        char *name = g_markup_printf_escaped("%s\n<small><span alpha='70%%'>%s</span></small>", title, host);
        gtk_list_store_set(P.store, &it, 0, icon, 1, name, 2, state, 3, mem, 4, (int)(t->view && !shared ? t->pss_kb : 0), 5, data,
            6, t->page, 7, kept, -1);
        g_free(mem); g_free(data); g_free(title); g_free(host); g_free(kept); g_free(icon); g_free(name);
    }
    g_hash_table_unref(seen);
    on_perf_chosen(NULL, NULL);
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
    g_timeout_add_seconds(1, trim_heap, NULL);
}

/* All the figures as text, for a message to somebody else. */
static void on_perf_copy(GtkButton *b, gpointer d) {
    GString *s = g_string_new("Sparrow " SPARROW_VERSION "\n");
    for (int i = 0; i < F_N; i++) {
        const char *more = gtk_label_get_text(GTK_LABEL(P.f[i].more));
        g_string_append_printf(s, *more ? "%s: %s (%s)\n" : "%s: %s\n", P.f[i].name,
                               gtk_label_get_text(GTK_LABEL(P.f[i].value)), more);
    }
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), s->str, -1);
    g_string_free(s, TRUE);
    status("The figures were copied.", 4);
}

/* A label drawn bold or dim, larger or smaller than the rest. */
static GtkWidget *perf_text(const char *text, double scale, gboolean bold, gboolean dim) {
    GtkWidget *l = gtk_label_new(text);
    PangoAttrList *a = pango_attr_list_new();
    pango_attr_list_insert(a, pango_attr_scale_new(scale));
    if (bold) pango_attr_list_insert(a, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes(GTK_LABEL(l), a);
    pango_attr_list_unref(a);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    if (dim) gtk_style_context_add_class(gtk_widget_get_style_context(l), "dim-label");
    return l;
}

/* The small line under a figure: wraps, and takes no room while it is empty. */
static GtkWidget *perf_more(int f, int chars) {
    GtkWidget *l = P.f[f].more = perf_text("", PANGO_SCALE_SMALL, FALSE, TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), chars);
    gtk_widget_set_no_show_all(l, TRUE);
    return l;
}

static GtkWidget *perf_card(const char *icons, const char *title) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), "sw-card");
    if (!title) return card;
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(head, row_icon(icons));
    add(head, perf_text(title, 1, TRUE, FALSE));
    add(card, head);
    return card;
}

/* One of the large figures on top. */
static GtkWidget *perf_tile(int f, const char *icons, const char *name) {
    GtkWidget *tile = perf_card(NULL, NULL), *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_spacing(GTK_BOX(tile), 4);
    P.f[f].name = name;
    add(head, icons ? row_icon(icons) : sized(gtk_image_new_from_icon_name(APP_ID, GTK_ICON_SIZE_MENU)));
    add(head, perf_text(name, 1, FALSE, FALSE));
    add(tile, head);
    P.f[f].value = perf_text("", C.on ? PANGO_SCALE_LARGE : PANGO_SCALE_X_LARGE, TRUE, FALSE);
    add(tile, P.f[f].value);
    add(tile, perf_more(f, 20));
    return tile;
}

/* One figure as a row of a card: icon, what it is, the figure at the right. */
static void perf_row(GtkWidget *card, int f, const char *icons, const char *name) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10), *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    P.f[f].name = name;
    GtkWidget *icon = row_icon(icons);
    gtk_widget_set_valign(icon, GTK_ALIGN_START);
    gtk_widget_set_margin_top(icon, 2);
    add(row, icon);
    add(text, perf_text(name, 1, FALSE, FALSE));
    add(text, perf_more(f, 30));
    gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
    P.f[f].value = perf_text("", 1, TRUE, FALSE);
    gtk_widget_set_valign(P.f[f].value, GTK_ALIGN_START);
    add(row, P.f[f].value);
    add(card, row);
}

/* Cards beside each other, as many to a line as fit. */
static GtkWidget *perf_flow(int most) {
    GtkWidget *flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), most);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(flow), "sw-cards");
    return flow;
}

static void perf_flow_add(GtkWidget *flow, GtkWidget *card) {
    gtk_container_add(GTK_CONTAINER(flow), card);
    gtk_widget_set_can_focus(gtk_widget_get_parent(card), FALSE);   /* nothing to choose there */
}

static GtkWidget *perf_button(const char *icons, const char *label, GCallback cb) {
    GtkWidget *b = gtk_button_new(), *in = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(in, row_icon(icons));
    add(in, gtk_label_new(label));
    gtk_container_add(GTK_CONTAINER(b), in);
    g_signal_connect(b, "clicked", cb, NULL);
    return b;
}

/* The wheel over the list of tabs moves the window's contents once the list is at its end. */
static gboolean on_list_wheel(GtkWidget *list, GdkEventScroll *e, gpointer all) {
    GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(list));
    double at = gtk_adjustment_get_value(a), dy = e->direction == GDK_SCROLL_UP ? -1
              : e->direction == GDK_SCROLL_DOWN ? 1 : e->direction == GDK_SCROLL_SMOOTH ? e->delta_y : 0;
    if (!(dy < 0 && at <= gtk_adjustment_get_lower(a)) &&
        !(dy > 0 && at >= gtk_adjustment_get_upper(a) - gtk_adjustment_get_page_size(a))) return FALSE;
    gtk_widget_event(all, (GdkEvent *)e);
    return TRUE;
}

/* The two buttons need a chosen tab. */
static void on_perf_chosen(GtkTreeSelection *sel, gpointer d) {
    Tab *t = perf_selected();
    gtk_widget_set_sensitive(P.go_button, t != NULL);
    gtk_widget_set_sensitive(P.sleep_button, t && t->view && t != current_tab());
}

static void show_performance(void) {
    if (P.win) {
        gtk_window_present(GTK_WINDOW(P.win));
        return;
    }
    P.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(P.win), "How Sparrow is running");
    gtk_window_set_transient_for(GTK_WINDOW(P.win), GTK_WINDOW(B.win));
    fit_window(GTK_WINDOW(P.win), 760, 640);
    g_signal_connect(P.win, "destroy", G_CALLBACK(on_perf_destroy), NULL);
    g_signal_connect(P.win, "key-press-event", G_CALLBACK(on_perf_key), NULL);
    settings_style();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(box), C.on ? 8 : 14);

    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *hl = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    add(head, gtk_image_new_from_icon_name(APP_ID, GTK_ICON_SIZE_DIALOG));
    add(hl, perf_text("How Sparrow is running", PANGO_SCALE_X_LARGE, TRUE, FALSE));
    GtkWidget *motto = perf_text("A small bird keeps small appetites. Updated every two seconds.",
                                 PANGO_SCALE_SMALL, FALSE, TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(motto), TRUE);
    add(hl, motto);
    gtk_widget_set_valign(hl, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(head), hl, TRUE, TRUE, 0);
    GtkWidget *copy = icon_button("edit-copy-symbolic");
    gtk_button_set_relief(GTK_BUTTON(copy), GTK_RELIEF_NONE);
    gtk_widget_set_valign(copy, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(copy, "Copy these figures as text");
    g_signal_connect(copy, "clicked", G_CALLBACK(on_perf_copy), NULL);
    add(head, copy);
    add(box, head);

    GtkWidget *tiles = perf_flow(4), *tile = perf_tile(F_RAM, "computer", "Memory in use");
    gtk_widget_set_tooltip_text(tile, "Of the whole computer, by all programs. What the system can take "
                                      "back from its caches counts as free.");
    P.ram_bar = gtk_level_bar_new_for_interval(0, 1);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_LOW, 0.6);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_HIGH, 0.85);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(P.ram_bar), GTK_LEVEL_BAR_OFFSET_FULL, 1.0);
    gtk_widget_set_margin_top(P.ram_bar, 4);
    add(tile, P.ram_bar);
    perf_flow_add(tiles, tile);
    perf_flow_add(tiles, perf_tile(F_SPARROW, NULL, "Sparrow"));
    perf_flow_add(tiles, perf_tile(F_CPU, "power-profile-performance|speedometer|applications-system", "Processor"));
    perf_flow_add(tiles, perf_tile(F_BLOCKED, "security-high", "Blocked"));
    add(box, tiles);

    GtkWidget *tabs = perf_card("view-paged|view-dual|tab-new", "Tabs, biggest first");
    P.store = gtk_list_store_new(8, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                                 G_TYPE_INT, G_TYPE_STRING, G_TYPE_POINTER, G_TYPE_STRING);
    GtkTreeSortable *sort = GTK_TREE_SORTABLE(P.store);
    gtk_tree_sortable_set_sort_column_id(sort, 4, GTK_SORT_DESCENDING);
    P.list = gtk_tree_view_new_with_model(GTK_TREE_MODEL(P.store));
    g_object_unref(P.store);                /* the list keeps it */
    const char *names[] = { "", "Tab", "State", "Memory", NULL, "Downloaded", NULL, "On disk" };
    for (int i = 0; i < 8; i++) {
        if (!names[i]) continue;
        GtkCellRenderer *r = i ? gtk_cell_renderer_text_new() : gtk_cell_renderer_pixbuf_new();
        g_object_set(r, "xpad", 6, "ypad", 5, NULL);
        if (i == 1) g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        if (i >= 3) g_object_set(r, "xalign", 1.0, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(names[i], r,
            !i ? "icon-name" : i == 1 ? "markup" : "text", i, NULL);
        if (i == 1) {
            gtk_tree_view_column_set_expand(col, TRUE);
            gtk_tree_view_column_set_min_width(col, 160);
        }
        if (i >= 3) gtk_tree_view_column_set_alignment(col, 1.0);
        if (i == 3) gtk_tree_view_column_set_sort_column_id(col, 4);
        gtk_tree_view_append_column(GTK_TREE_VIEW(P.list), col);
    }
    gtk_tree_view_set_search_column(GTK_TREE_VIEW(P.list), 1);
    g_signal_connect(P.list, "row-activated", G_CALLBACK(on_perf_row), NULL);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 260);   /* about five tabs */
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), P.list);
    add(tabs, scroll);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    P.go_button = perf_button("go-jump|go-next", "Go to tab", G_CALLBACK(on_perf_go));
    P.sleep_button = perf_button("weather-clear-night", "Put tab to sleep", G_CALLBACK(on_perf_sleep));
    gtk_widget_set_tooltip_text(P.sleep_button,
        "Frees the memory of the chosen tab. It loads again when you open it. The tab you are "
        "looking at stays loaded.");
    add(row, P.go_button);
    add(row, P.sleep_button);
    add(tabs, row);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(P.list)), "changed",
                     G_CALLBACK(on_perf_chosen), NULL);
    add(box, tabs);

    GtkWidget *cards = perf_flow(2), *card = perf_card("media-flash|computer", "Where Sparrow's memory goes");
    perf_row(card, F_PAGES, "web-browser|view-grid", "Pages");
    perf_row(card, F_WINDOW, "window-new", "Browser window");
    perf_row(card, F_NETWORK, "network-wired|network-server", "Network");
    perf_row(card, F_HELPERS, "applications-multimedia|media-playback-start", "Other");
    perf_flow_add(cards, card);
    card = perf_card("applications-system|system-run", "Activity");
    perf_row(card, F_TABS, "view-paged|view-dual|tab-new", "Tabs");
    perf_row(card, F_DOWN, "folder-download|document-save", "Downloaded");
    perf_row(card, F_PROGRAMS, "system-run|applications-system", "Programs");
    perf_flow_add(cards, card);
    card = perf_card("computer", "The computer");
    perf_row(card, F_LOAD, "power-profile-performance|speedometer|applications-system", "Load");
    perf_row(card, F_SWAP, "drive-harddisk", "Swap");
    perf_row(card, F_WAIT, "document-open-recent|alarm", "Waiting for memory");
    perf_flow_add(cards, card);
    card = perf_card("drive-harddisk", "Kept on disk");
    perf_row(card, F_CACHE, "folder", "Page cache");
    perf_row(card, F_SITES, "media-floppy|document-save", "Data of sites");
    perf_flow_add(cards, card);
    add(box, cards);

    card = perf_card(NULL, NULL);
    perf_row(card, F_GFX, "video-display|computer", "Graphics card");
    gtk_label_set_max_width_chars(GTK_LABEL(P.f[F_GFX].more), 70);
    GtkWidget *report = perf_button("text-x-generic|x-office-document", "Engine's graphics report...", G_CALLBACK(on_gfx_report));
    gtk_widget_set_halign(report, GTK_ALIGN_START);
    add(card, report);
    add(box, card);

    GtkWidget *all = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(all), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(all), box);
    /* the list of tabs as high as it wants to be, not as low as it can be */
    gtk_scrollable_set_vscroll_policy(GTK_SCROLLABLE(gtk_bin_get_child(GTK_BIN(all))), GTK_SCROLL_NATURAL);
    g_signal_connect(scroll, "scroll-event", G_CALLBACK(on_list_wheel), all);
    gtk_container_add(GTK_CONTAINER(P.win), all);

    P.last_time = 0;
    perf_refresh(NULL);
    P.timer = g_timeout_add_seconds(2, perf_refresh, NULL);
    fit_to_screen(P.win);
    int need = 0, wide = 0;             /* with large text: room for all columns of the list */
    gtk_widget_get_preferred_width(P.list, &need, NULL);
    need = MAX(need + 60, 760);
    fit_window(GTK_WINDOW(P.win), need, 640);
    int least = 0, have = 0;            /* four in a line, or two: not three and one */
    gtk_widget_get_preferred_width(tile, &least, &wide);
    if (4 * wide + 70 > need) gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(tiles), 2);
    gtk_window_get_default_size(GTK_WINDOW(P.win), &have, NULL);
    if (2 * least + 40 <= have)     /* a phone's too */
        gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(tiles), 2);
    gtk_widget_grab_focus(P.list);
    gtk_widget_show_all(P.win);
}
