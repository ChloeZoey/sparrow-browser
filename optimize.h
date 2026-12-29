/* "Optimize": one place that runs everything that makes Sparrow faster on this
 * computer, each step optional: fresh block and security lists, loading common sites
 * once so their files are in the page cache, and the settings test. Offered at the end
 * of the first start and under Settings, This computer. Included by sparrow.c after
 * benchmark-ui.h. */

/* Sites most people open. Heavy ones are left to computers with the memory for them.
 * The search engine's page, the start page and the first bookmarks are added. */
static const struct { const char *url; int min_ram_mb; } precache_sites[] = {
    { "https://en.wikipedia.org/wiki/Main_Page", 0 },
    { "https://www.bing.com/", 0 },
    { "https://news.ycombinator.com/", 0 },
    { "https://text.npr.org/", 0 },
    { "https://lite.cnn.com/", 0 },
    { "https://www.bbc.com/news", 0 },
    { "https://www.theguardian.com/international", 0 },
    { "https://www.reuters.com/", 0 },
    { "https://github.com/", 0 },
    { "https://stackoverflow.com/", 0 },
    { "https://www.amazon.com/", 1000 },
    { "https://www.ebay.com/", 1000 },
    { "https://www.imdb.com/", 1000 },
    { "https://weather.com/", 1000 },
    { "https://www.google.com/", 0 },
    { "https://www.youtube.com/", 1500 },
    { "https://www.facebook.com/", 1500 },
    { "https://www.linkedin.com/", 1500 },
};

enum { OPT_IDLE, OPT_LISTS, OPT_CACHE, OPT_TEST };

static struct {
    GtkWidget *window, *c_lists, *c_cache, *c_test, *bar, *state, *start, *eta;
    int phase;
    guint timer;
    gint64 began, site_began, finished_load;
    GPtrArray *queue;           /* addresses still to load */
    guint total;
    Tab *tab;                   /* the site being loaded now */
    GHashTable *before;         /* names with cookies or site data before the run */
    int loaded;
    guint run;                  /* tells the answers for a cancelled run from the current one's */
    gint64 lists_from;          /* when the lists were asked for */
    const char *problem;        /* why no sites were loaded */
    gboolean done_lists, done_cache;
    gboolean quiet;             /* run by the idle scheduler: no window */
    gboolean aborted;           /* a background run stopped because someone came back */
} OPT;

static gboolean optimized_recently(void) {
    return state_time("optimized") && g_get_real_time() / G_USEC_PER_SEC - state_time("optimized") < 86400;
}

static void opt_say(const char *text, double fraction) {
    if (!OPT.window) return;
    gtk_label_set_text(GTK_LABEL(OPT.state), text);
    if (fraction < 0) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(OPT.bar));
    else gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(OPT.bar), fraction);
}

static const char *opt_cache_problem(void) {
    if (!page_cache_on())
        return "The page cache is switched off (Settings, Connection and cache), so loading sites ahead would help nothing.";
    GFile *f = g_file_new_for_path(B.cachedir);
    GFileInfo *info = g_file_query_filesystem_info(f, G_FILE_ATTRIBUTE_FILESYSTEM_FREE, NULL, NULL);
    guint64 free_bytes = info ? g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE) : G_MAXUINT64;
    if (info) g_object_unref(info);
    g_object_unref(f);
    return free_bytes < 400ull * 1024 * 1024
        ? "There is less than 400 MB of free disk space for the cache." : NULL;
}

static void opt_add(const char *url) {
    char *host = host_of(url);
    if (!host || !is_web(url)) { g_free(host); return; }
    for (guint i = 0; i < OPT.queue->len; i++) {
        char *h = host_of(OPT.queue->pdata[i]);
        gboolean same = g_strcmp0(h, host) == 0;
        g_free(h);
        if (same) { g_free(host); return; }
    }
    g_free(host);
    g_ptr_array_add(OPT.queue, g_strdup(url));
}

static void opt_bookmark(const char *uri, const char *title, void *d) {
    if (OPT.queue->len < G_N_ELEMENTS(precache_sites) + 14) opt_add(uri);
}

static void opt_build_queue(void) {
    if (OPT.queue) g_ptr_array_unref(OPT.queue);
    OPT.queue = g_ptr_array_new_with_free_func(g_free);
    long ram = total_ram_mb();
    char *engine = search_url("sparrow");
    char *slash = strchr(engine, '?');
    if (slash) *slash = 0;
    opt_add(engine);                    /* the search engine you use */
    g_free(engine);
    char *home = home_address();
    opt_add(home);
    g_free(home);
    each_bookmark(opt_bookmark, NULL);
    for (guint i = 0; i < G_N_ELEMENTS(precache_sites); i++)
        if (ram >= precache_sites[i].min_ram_mb) opt_add(precache_sites[i].url);
    OPT.total = OPT.queue->len;
}

static void opt_next_phase(void);

typedef struct { GHashTable *before; GList *all; guint run; } OptClean;

static void opt_clean_end(OptClean *c) {
    gboolean go_on = c->run == OPT.run;         /* not after a cancelled run */
    g_list_free_full(c->all, (GDestroyNotify)webkit_website_data_unref);     /* kept until now */
    g_hash_table_unref(c->before);
    g_free(c);
    if (go_on) opt_next_phase();
}

static void opt_cleaned(GObject *o, GAsyncResult *r, gpointer d) {
    webkit_website_data_manager_remove_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, NULL);
    opt_clean_end(d);
}

static void opt_after_fetch(GObject *o, GAsyncResult *r, gpointer d) {
    OptClean *c = d;
    c->all = webkit_website_data_manager_fetch_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, NULL);
    GList *remove = NULL;
    for (GList *l = c->all; l; l = l->next) {
        const char *name = webkit_website_data_get_name(l->data);
        if (name && !g_hash_table_contains(c->before, name)) remove = g_list_prepend(remove, l->data);
    }
    if (remove) {
        webkit_website_data_manager_remove(WEBKIT_WEBSITE_DATA_MANAGER(o),
            WEBKIT_WEBSITE_DATA_COOKIES | STORE_DATA, remove, NULL, opt_cleaned, c);
        g_list_free(remove);            /* the records themselves stay in "all" */
    } else {
        opt_clean_end(c);
    }
}

/* Removes the cookies and site data that appeared during the run for the sites it
 * visited; the downloaded files stay. */
static void opt_clean(void) {
    OptClean *c = g_new0(OptClean, 1);
    c->before = g_hash_table_ref(OPT.before);
    c->run = OPT.run;
    webkit_website_data_manager_fetch(webkit_web_context_get_website_data_manager(B.ctx),
        WEBKIT_WEBSITE_DATA_COOKIES | STORE_DATA, NULL, opt_after_fetch, c);
}

static void opt_before_fetch(GObject *o, GAsyncResult *r, gpointer d) {
    GList *all = webkit_website_data_manager_fetch_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, NULL);
    if (GPOINTER_TO_UINT(d) != OPT.run) {       /* cancelled meanwhile */
        g_list_free_full(all, (GDestroyNotify)webkit_website_data_unref);
        return;
    }
    if (OPT.before) g_hash_table_unref(OPT.before);
    OPT.before = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (GList *l = all; l; l = l->next) {
        const char *name = webkit_website_data_get_name(l->data);
        if (name) g_hash_table_add(OPT.before, g_strdup(name));
    }
    g_list_free_full(all, (GDestroyNotify)webkit_website_data_unref);
    OPT.phase = OPT_CACHE;
    OPT.site_began = 0;
}

static gboolean opt_tick(gpointer d) {
    if ((!OPT.window && !OPT.quiet) || OPT.phase == OPT_IDLE) { OPT.timer = 0; return G_SOURCE_REMOVE; }
    gint64 now = g_get_monotonic_time();
    /* A background run stops as soon as someone is back at the computer. */
    if (OPT.quiet && OPT.phase == OPT_CACHE && OPT.queue->len && !browser_idle())
    { g_ptr_array_set_size(OPT.queue, 0); OPT.aborted = TRUE; }
    if (OPT.phase == OPT_LISTS) {
        gboolean busy = B.updating || B.ads.busy || B.annoy.busy || B.custom.busy || security_refreshing;
        if (now - OPT.began < 3 * G_USEC_PER_SEC) busy = TRUE;      /* give the work time to start */
        if (busy && now - OPT.began < 20 * 60 * G_USEC_PER_SEC) {
            opt_say("Step 1: downloading and preparing the block lists and the lists of dangerous "
                    "sites (progress also shows in the main window)...", -1);
            return G_SOURCE_CONTINUE;
        }
        OPT.timer = 0;
        opt_next_phase();
        return G_SOURCE_REMOVE;
    }
    if (OPT.phase == OPT_CACHE && OPT.before) {
        if (OPT.tab && !g_list_find(B.tabs, OPT.tab)) OPT.tab = NULL;
        if (OPT.tab && !OPT.tab->view) {            /* unloaded to save memory meanwhile */
            tab_close(OPT.tab, FALSE);
            OPT.tab = NULL;
        }
        if (OPT.tab) {
            gboolean loading = webkit_web_view_is_loading(OPT.tab->view) ||
                               now - OPT.site_began < 2 * G_USEC_PER_SEC;
            if (!loading && !OPT.finished_load) OPT.finished_load = now;
            /* a few seconds after the load ends, for what the page fetches by itself */
            gboolean settled = OPT.finished_load && now - OPT.finished_load > 4 * G_USEC_PER_SEC;
            if (settled || now - OPT.site_began > 40 * G_USEC_PER_SEC) {
                if (settled && !OPT.tab->err_url) OPT.loaded++;
                tab_close(OPT.tab, FALSE);
                OPT.tab = NULL;
            }
            return G_SOURCE_CONTINUE;
        }
        guint done = OPT.total - OPT.queue->len;
        if (!OPT.queue->len) {
            OPT.timer = 0;
            OPT.phase = OPT_IDLE;
            opt_say("Removing the cookies the sites set during this...", -1);
            opt_clean();
            return G_SOURCE_REMOVE;
        }
        char *url = g_ptr_array_steal_index(OPT.queue, 0);
        char *host = host_of(url);
        char *msg = g_strdup_printf("Step 2: loading %s (%u of %u)...", host ? host : url,
                                    done + 1, OPT.total);
        opt_say(msg, (double)done / OPT.total);
        g_free(msg);
        g_free(host);
        OPT.finished_load = 0;
        OPT.site_began = now;
        OPT.tab = tab_new(url, FALSE);
        if (OPT.tab) {
            OPT.tab->ahead = TRUE;
            save_session();                     /* without it */
            tab_load(OPT.tab);                  /* a tab in the background waits to be looked at */
        }
        g_free(url);
    }
    return G_SOURCE_CONTINUE;
}

static void opt_finish(const char *message) {
    OPT.phase = OPT_IDLE;
    if (OPT.quiet) {
        g_printerr("sparrow: page cache refresh ended (%d sites loaded%s)\n", OPT.loaded,
                   OPT.aborted ? ", stopped early" : "");
        if (!OPT.aborted && OPT.loaded) state_set_time("cache-refreshed", g_get_real_time() / G_USEC_PER_SEC);
    }
    OPT.quiet = FALSE;
    state_set_time("optimized", g_get_real_time() / G_USEC_PER_SEC);
    opt_say(message, 1.0);
    if (OPT.start) {
        gtk_button_set_label(GTK_BUTTON(OPT.start), "Close");
        gtk_widget_set_sensitive(OPT.start, TRUE);
    }
}

/* Said before the rest if the first step was asked for and failed. */
static const char *opt_lists_result(void) {
    return OPT.done_lists && state_time("lists-updated") < OPT.lists_from
        ? "The block lists could not be updated; the old ones stay in use. " : "";
}

static void opt_cache_numbers(gpointer d) {
    char *msg = g_strdup_printf("%sDone: %d of %u sites were loaded; the page cache holds %.0f MB now. "
                                "Sites you open again may load a little faster.", opt_lists_result(),
                                OPT.loaded, OPT.total, Store.cache_total / 1048576.0);
    opt_finish(msg);
    g_free(msg);
}

static void opt_next_phase(void) {
    if (!OPT.window && !OPT.quiet) return;
    gboolean lists = OPT.quiet ? FALSE : gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(OPT.c_lists));
    gboolean cache = OPT.quiet ? TRUE : gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(OPT.c_cache));
    gboolean test = OPT.quiet ? FALSE : gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(OPT.c_test));
    if (lists && !OPT.done_lists) {
        OPT.done_lists = TRUE;
        OPT.phase = OPT_LISTS;
        OPT.began = g_get_monotonic_time();
        OPT.lists_from = g_get_real_time() / G_USEC_PER_SEC;
        B.quiet_update = FALSE;
        update_lists();
        refresh_custom_lists();
        refresh_security();
        OPT.timer = g_timeout_add(500, opt_tick, NULL);
        return;
    }
    if (cache && !OPT.done_cache) {
        OPT.done_cache = TRUE;
        OPT.problem = opt_cache_problem();
        if (!OPT.problem) {
            opt_build_queue();
            OPT.loaded = 0;
            OPT.phase = OPT_CACHE;          /* loading starts when the first look at stored data is in */
            if (OPT.before) g_hash_table_unref(OPT.before);
            OPT.before = NULL;
            webkit_website_data_manager_fetch(webkit_web_context_get_website_data_manager(B.ctx),
                WEBKIT_WEBSITE_DATA_COOKIES | STORE_DATA, NULL, opt_before_fetch, GUINT_TO_POINTER(OPT.run));
            OPT.timer = g_timeout_add(500, opt_tick, NULL);
            return;
        }
    }
    if (test) {
        opt_finish("The settings test is starting in its own window. Other steps are done.");
        show_benchmark_window();
        bench_choose(SET_QUICK);          /* the rest takes much longer: start it by hand */
        if (BM.start) gtk_button_clicked(GTK_BUTTON(BM.start));
        return;
    }
    if (cache && OPT.loaded) {
        store_refresh(opt_cache_numbers, NULL);
        return;
    }
    char *msg = g_strconcat(opt_lists_result(), !cache ? "Done." : OPT.problem ? OPT.problem
        : "None of the sites could be loaded. Is this computer connected to the internet?", NULL);
    opt_finish(msg);
    g_free(msg);
}

static void opt_start(GtkButton *b, gpointer d) {
    if (OPT.phase == OPT_IDLE && g_strcmp0(gtk_button_get_label(b), "Close") == 0) {
        gtk_widget_destroy(OPT.window);
        return;
    }
    gtk_widget_set_sensitive(OPT.start, FALSE);
    gtk_widget_set_sensitive(OPT.c_lists, FALSE);
    gtk_widget_set_sensitive(OPT.c_cache, FALSE);
    gtk_widget_set_sensitive(OPT.c_test, FALSE);
    OPT.phase = OPT_IDLE;
    OPT.done_lists = OPT.done_cache = FALSE;
    OPT.loaded = 0;
    opt_next_phase();
}

static void opt_closed(GtkWidget *w, gpointer d) {
    gboolean visited = OPT.phase == OPT_CACHE && OPT.before;    /* cancelled half way */
    OPT.window = NULL;
    OPT.start = NULL;
    OPT.phase = OPT_IDLE;
    if (OPT.timer) g_source_remove(OPT.timer);
    OPT.timer = 0;
    if (OPT.tab && g_list_find(B.tabs, OPT.tab)) tab_close(OPT.tab, FALSE);
    OPT.tab = NULL;
    OPT.run++;
    if (visited && B.win && !gtk_widget_in_destruction(B.win)) opt_clean();
}

static void show_optimize_window(void) {
    if (OPT.window) {
        gtk_window_present(GTK_WINDOW(OPT.window));
        return;
    }
    OPT.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(OPT.window), "Optimize Sparrow");
    gtk_window_set_transient_for(GTK_WINDOW(OPT.window), GTK_WINDOW(B.win));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(OPT.window), TRUE);
    fit_window(GTK_WINDOW(OPT.window), 520, 300);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    GtkWidget *intro = gtk_label_new("Runs the things that make Sparrow faster on this computer. "
        "Each is optional and none changes your settings. You can run it again whenever you like.");
    gtk_label_set_line_wrap(GTK_LABEL(intro), TRUE);
    gtk_label_set_xalign(GTK_LABEL(intro), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(intro), 60);
    gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 0);

    gboolean fresh = state_time("lists-updated") &&
        g_get_real_time() / G_USEC_PER_SEC - state_time("lists-updated") < 86400;
    OPT.c_lists = gtk_check_button_new_with_label("Update the block lists and the lists of dangerous sites");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(OPT.c_lists), !fresh);
    gtk_box_pack_start(GTK_BOX(box), OPT.c_lists, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), note(fresh ? "They were updated within the last day."
        : "Downloads them again and prepares them, so the ad blocker is ready and up to date."),
        FALSE, FALSE, 0);

    const char *why = opt_cache_problem();
    OPT.c_cache = gtk_check_button_new_with_label("Load common sites ahead, so they open faster next time");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(OPT.c_cache), why == NULL);
    gtk_widget_set_sensitive(OPT.c_cache, why == NULL);
    gtk_box_pack_start(GTK_BOX(box), OPT.c_cache, FALSE, FALSE, 0);
    char *cache_note = g_strdup_printf("About twenty sites, your search engine and your first "
        "bookmarks are opened one after another in tabs that close by themselves, with your ad "
        "blocker on, so their pictures, styles and scripts are kept in the page cache. Cookies "
        "they set are removed afterwards. Uses a few minutes and some disk space. %s",
        why ? why : "Do not sign in to sites while it runs.");
    gtk_box_pack_start(GTK_BOX(box), note(cache_note), FALSE, FALSE, 0);
    g_free(cache_note);

    OPT.c_test = gtk_check_button_new_with_label("Test which settings suit this computer");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(OPT.c_test), FALSE);
    gtk_box_pack_start(GTK_BOX(box), OPT.c_test, FALSE, FALSE, 0);
    int minutes = estimate_total(FALSE, FALSE);
    char *test_note = g_strdup_printf("Loads real sites with each memory, graphics card and thread setting and reports what "
        "helps; about %d minute%s, more on a slow computer. It opens in its own window and "
        "starts at once.", minutes, minutes == 1 ? "" : "s");
    gtk_box_pack_start(GTK_BOX(box), note(test_note), FALSE, FALSE, 0);
    g_free(test_note);

    OPT.bar = gtk_progress_bar_new();
    OPT.state = gtk_label_new(optimized_recently() ? "Optimized within the last day." : "");
    gtk_label_set_line_wrap(GTK_LABEL(OPT.state), TRUE);
    gtk_label_set_xalign(GTK_LABEL(OPT.state), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(OPT.state), 60);
    gtk_box_pack_start(GTK_BOX(box), OPT.bar, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), OPT.state, FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    OPT.start = gtk_button_new_with_label("Optimize");
    GtkWidget *cancel = gtk_button_new_with_label("Cancel and close");
    g_signal_connect(OPT.start, "clicked", G_CALLBACK(opt_start), NULL);
    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_widget_destroy), OPT.window);
    gtk_box_pack_end(GTK_BOX(row), OPT.start, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row), cancel, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(OPT.window), box);
    g_signal_connect(OPT.window, "destroy", G_CALLBACK(opt_closed), NULL);
    g_signal_connect(OPT.window, "key-press-event", G_CALLBACK(on_escape_closes), OPT.start);
    fit_to_screen(OPT.window);
    gtk_widget_show_all(OPT.window);
}
