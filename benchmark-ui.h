/* The test window, its runs and the results page. Included by sparrow.c.
 *
 * Every setting that can change speed or memory is a "variant": the same pages are
 * loaded with the defaults and with that one setting changed, each in a separate browser
 * with an empty profile. Settings that only change how long something takes to wait
 * for (a second visit, a link, a new tab, starting up, preparing lists) are measured by
 * doing exactly that. */

/* Groups the window lets you leave out. */
enum { SET_BASE = 0, SET_DRAW = 1, SET_MEM = 2, SET_PAGES = 4, SET_WAIT = 8 };
#define SET_ALL (SET_DRAW | SET_MEM | SET_PAGES | SET_WAIT)
#define SET_QUICK (SET_DRAW | SET_MEM)         /* what Optimize runs */

/* What a variant is measured by. */
enum { BY_PAGES, BY_YOUTUBE, BY_SECOND, BY_LINK, BY_NEWTAB, BY_STARTUP, BY_COMPILE };

typedef struct {
    const char *key, *name;
    int set, by;
    const char *browser, *memory;       /* lines for those sections of config.ini */
    const char *caveat;
    gboolean info;                      /* only to show what a choice costs: never offered */
} Variant;

static const Variant variants[] = {
    { "default", "Current defaults", SET_BASE, BY_PAGES, "", "", "", FALSE },

    { "gpu", "Draw with the graphics card", SET_DRAW, BY_PAGES, "gpu=true\n", "",
      "Watch for drawing faults or crashes: old drivers are the risk.", FALSE },
    { "threads", "More threads", SET_DRAW, BY_PAGES, "threads=true\n", "", "", FALSE },
    { "gpu-threads", "Graphics card and more threads", SET_DRAW, BY_PAGES,
      "gpu=true\nthreads=true\n", "",
      "Watch for drawing faults or crashes: old drivers are the risk.", FALSE },

    { "no-jit", "Run page scripts without the compiler", SET_MEM, BY_PAGES, "", "no-jit=true\n",
      "Web apps will feel slower.", FALSE },
    { "system-allocator", "System memory allocator", SET_MEM, BY_PAGES, "",
      "system-allocator=true\n", "It varies a lot from site to site.", FALSE },
    { "block-third-party-scripts", "Block scripts from other sites", SET_MEM, BY_PAGES, "",
      "block-third-party-scripts=true\n",
      "Comments, sign-in and payment boxes may stop working; this test cannot see that.", FALSE },
    { "click-frames", "Load embedded boxes only when clicked", SET_MEM, BY_PAGES, "",
      "click-frames=true\n", "Videos, maps and verification boxes wait for a click.", FALSE },

    { "images-large", "Hold back big pictures", SET_PAGES, BY_PAGES, "images=large\n", "",
      "Pictures wait for a click.", FALSE },
    { "images-visible", "Pictures only when on screen", SET_PAGES, BY_PAGES, "images=visible\n", "",
      "Pictures can appear a moment late.", FALSE },
    { "images-none", "Hold back all pictures", SET_PAGES, BY_PAGES, "images=none\n", "",
      "Every picture waits for a click.", FALSE },
    { "lite", "Block web fonts and video", SET_PAGES, BY_PAGES, "lite=true\n", "",
      "Some icons and all in-page video disappear.", FALSE },
    { "annoyances", "Hide cookie notices and popups", SET_PAGES, BY_PAGES,
      "hide-annoyances=true\n", "", "Some sites may stay unscrollable.", FALSE },
    { "simple-view", "Simple view for articles", SET_PAGES, BY_PAGES, "light-all=true\n", "",
      "Page scripts stay blocked, so web apps will not work.", FALSE },
    { "slow-mode", "Slow-connection mode", SET_PAGES, BY_PAGES, "low-bandwidth=true\n", "",
      "Pictures, fonts, video and embedded boxes wait or are blocked.", FALSE },
    { "ads-allowed", "Without ad blocking", SET_PAGES, BY_PAGES, "block-ads=false\n", "", "", TRUE },
    { "desktop-pages", "Desktop pages instead of mobile", SET_PAGES, BY_PAGES, "mobile=false\n", "",
      "", TRUE },
    { "no-javascript", "Without JavaScript", SET_PAGES, BY_PAGES, "javascript=false\n", "", "",
      TRUE },
    { "dark", "Dark mode", SET_PAGES, BY_PAGES, "dark=true\ndark-invert=true\n", "", "", TRUE },
    { "light-youtube", "Simple view for YouTube", SET_PAGES, BY_YOUTUBE, "light-youtube=true\n",
      "", "Videos play in mpv; no comments or subscriptions.", FALSE },

    { "cache-full", "Full page cache", SET_WAIT, BY_SECOND, "page-cache=full\n", "",
      "Uses more memory and disk.", FALSE },
    { "cache-off", "Without the page cache", SET_WAIT, BY_SECOND, "page-cache=off\n", "", "", TRUE },
    { "prefetch-hover", "Load a link in advance on hover", SET_WAIT, BY_LINK,
      "prefetch-hover=true\n", "", "Uses data for links you only point at.", FALSE },
    { "spare-process", "Page process ready for the next tab", SET_WAIT, BY_NEWTAB,
      "spare-process=true\n", "", "", FALSE },
    { "preload-login", "Read Sparrow's files in advance", SET_WAIT, BY_STARTUP,
      "preload-login=true\n", "", "", FALSE },
    { "parallel-compile", "Prepare block lists on several cores", SET_WAIT, BY_COMPILE,
      "parallel-compile=true\n", "", "Uses 150-330 MB more while it works.", FALSE },
};

static const struct { const char *name, *url; } bench_sites[] = {
    { "Wikipedia", "https://en.wikipedia.org/wiki/Linux" },
    { "BBC News", "https://www.bbc.com/news" },
    { "The Guardian", "https://www.theguardian.com/international" },
    { "YouTube search", "https://www.youtube.com/results?search_query=linux" },
};
#define PAGE_SITES 3            /* YouTube is only for the setting that is about it */

enum { RUN_SPEEDOMETER = -1, RUN_STARTUP = -2, RUN_COMPILE = -3 };

typedef struct { int variant, site; gboolean discard; } Run;

static struct {
    GtkWidget *window, *start, *synth, *thorough, *eta, *bar, *state, *sets[4];
    GArray *runs;
    guint at, limit;
    GSubprocess *proc;
    int compiling;                          /* compiler processes still working */
    int mask;                               /* the groups of the test that is running */
    guint round;                            /* tells old runs from the current test */
    GKeyFile *results;
    char *dir;
    gint64 began, run_began;
    double page_seconds, synth_seconds;     /* estimates, refined as runs finish */
} BM;

static void show_results(void);

static double compile_seconds(void) {
    char *p;
    GKeyFile *k = state_file(&p);
    double s = g_key_file_get_double(k, "setup", "compile-seconds", NULL);
    g_key_file_free(k);
    g_free(p);
    return s > 1 ? s : 20;
}

/* Rough, from how long this computer took to compile the ad rules. */
static void estimate_speed(void) {
    double c = compile_seconds();
    BM.page_seconds = 18 + 0.25 * c;
    BM.synth_seconds = 10 + 3 * c;
}

static int bench_chosen(void) {
    if (!BM.window) return SET_QUICK;
    int mask = 0;
    for (int i = 0; i < 4; i++)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.sets[i]))) mask |= 1 << i;
    return mask;
}

static void bench_add(GArray *runs, int variant, int site) {
    Run r = { variant, site, FALSE };
    g_array_append_val(runs, r);
}

/* The runs of one pass. Settings take turns site by site, so that a slow spell of the
 * network hits all of them. Whoever loads a site first pays for looking it up and for the
 * servers' cold caches, so each site gets a warm-up load that is thrown away, and the
 * defaults are measured both before and after the settings. */
static void bench_plan(GArray *runs, int mask) {
    gboolean youtube = FALSE, startup = FALSE, compile = FALSE;
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++) {
        if (!(variants[v].set & mask)) continue;
        youtube |= variants[v].by == BY_YOUTUBE;
        startup |= variants[v].by == BY_STARTUP;
        compile |= variants[v].by == BY_COMPILE && g_get_num_processors() > 1;
    }
    for (int s = 0; s < (int)G_N_ELEMENTS(bench_sites); s++) {
        if (s >= PAGE_SITES && !youtube) continue;
        Run warm = { 0, s, TRUE };
        g_array_append_val(runs, warm);
        for (guint v = 0; v < G_N_ELEMENTS(variants); v++) {
            const Variant *x = &variants[v];
            if (v && !(x->set & mask)) continue;
            if (x->by == BY_STARTUP || x->by == BY_COMPILE) continue;
            gboolean yt_site = s >= PAGE_SITES;
            if (yt_site ? !(youtube && (v == 0 || x->by == BY_YOUTUBE)) : x->by == BY_YOUTUBE) continue;
            bench_add(runs, v, s);
        }
        bench_add(runs, 0, s);
    }
    /* starting up is quick and jumpy: three times each, taking turns */
    for (int turn = 0; startup && turn < 3; turn++)
        for (guint v = 0; v < G_N_ELEMENTS(variants); v++)
            if (v == 0 || variants[v].by == BY_STARTUP) bench_add(runs, v, RUN_STARTUP);
    for (guint v = 0; compile && v < G_N_ELEMENTS(variants); v++)
        if (v == 0 || variants[v].by == BY_COMPILE) bench_add(runs, v, RUN_COMPILE);
}

static double run_estimate(const Run *r, int mask) {
    if (r->site == RUN_SPEEDOMETER) return BM.synth_seconds;
    if (r->site == RUN_STARTUP) return 8;
    if (r->discard) return 6;
    if (r->site == RUN_COMPILE) return compile_seconds() + 2;
    /* the runs that also visit again, follow a link and open a tab take longer */
    gboolean waits = (mask & SET_WAIT) && (r->variant == 0 || variants[r->variant].set == SET_WAIT);
    return BM.page_seconds + (waits ? 14 : 0);
}

static int estimate_total(gboolean synth, gboolean thorough) {
    estimate_speed();
    int mask = bench_chosen();
    GArray *runs = g_array_new(FALSE, FALSE, sizeof(Run));
    bench_plan(runs, mask);
    double s = 0;
    for (guint i = 0; i < runs->len; i++) s += run_estimate(&g_array_index(runs, Run, i), mask);
    s *= thorough ? 3 : 1;
    if (synth) s += ((mask & SET_DRAW) ? 4 : 2) * BM.synth_seconds;
    g_array_unref(runs);
    return (int)(s / 60 + 1);
}

static void bench_show_eta(GtkToggleButton *b, gpointer d) {
    int minutes = estimate_total(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.synth)),
                                 gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.thorough)));
    char *s = g_strdup_printf("Estimated time: about %d minute%s. The computer should be left "
        "alone meanwhile.", minutes, minutes == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(BM.eta), s);
    g_free(s);
}

static void bench_next(void);

static void bench_stop(const char *message) {
    if (BM.limit) g_source_remove(BM.limit);
    BM.limit = 0;
    if (BM.proc) g_subprocess_force_exit(BM.proc);
    BM.proc = NULL;                 /* the finishing callback releases it */
    BM.round++;
    g_clear_pointer(&BM.runs, g_array_unref);
    if (BM.window && message) gtk_label_set_text(GTK_LABEL(BM.state), message);
    if (BM.window) gtk_widget_set_sensitive(BM.start, TRUE);
    for (int i = 0; BM.window && i < 4; i++) gtk_widget_set_sensitive(BM.sets[i], TRUE);
}

static gboolean bench_too_long(gpointer d) {
    BM.limit = 0;
    if (BM.proc) g_subprocess_force_exit(BM.proc);
    return G_SOURCE_REMOVE;
}

static const char *run_site_name(int site) {
    return site == RUN_SPEEDOMETER ? "Speedometer" : site == RUN_STARTUP ? "Start-up"
         : site == RUN_COMPILE ? "Block lists" : bench_sites[site].name;
}

static void bench_record_start(const Run *run, char **group) {
    *group = g_strdup_printf("run%u", BM.at);
    g_key_file_set_string(BM.results, *group, "variant", variants[run->variant].key);
    g_key_file_set_string(BM.results, *group, "site", run_site_name(run->site));
}

static void bench_record_end(char *group) {
    g_key_file_save_to_file(BM.results, g_object_get_data(G_OBJECT(BM.window), "file"), NULL);
    g_free(group);
    BM.at++;
    bench_next();
}

static void bench_finished_run(GObject *o, GAsyncResult *r, gpointer d) {
    char *out = NULL;
    g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, &out, NULL, NULL);
    if (GPOINTER_TO_UINT(d) != BM.round) {      /* belongs to a cancelled test */
        g_free(out);
        g_object_unref(o);
        return;
    }
    if (BM.limit) g_source_remove(BM.limit);
    BM.limit = 0;
    g_object_unref(o);
    BM.proc = NULL;
    if (!BM.runs) {                         /* cancelled */
        g_free(out);
        return;
    }
    Run *run = &g_array_index(BM.runs, Run, BM.at);
    if (run->discard) {                     /* the warm-up */
        g_free(out);
        BM.at++;
        bench_next();
        return;
    }
    char *group;
    bench_record_start(run, &group);
    double took = (g_get_monotonic_time() - BM.run_began) / 1e6;
    char *line = out ? strstr(out, "BENCH ") : NULL;
    if (line) {
        char **part = g_strsplit_set(line + 6, " \n", -1);
        for (int i = 0; part[i]; i++) {
            char **kv = g_strsplit(part[i], "=", 2);
            if (kv[0] && kv[1]) g_key_file_set_string(BM.results, group, kv[0], kv[1]);
            g_strfreev(kv);
        }
        g_strfreev(part);
        /* starting up is timed from outside: from asking for the program to its answer */
        if (run->site == RUN_STARTUP) g_key_file_set_integer(BM.results, group, "startup", (int)(took * 1000));
    } else {
        g_key_file_set_string(BM.results, group, "failed", "did not finish in time");
    }
    if (run->site == RUN_SPEEDOMETER) BM.synth_seconds = took;
    else if (run->site >= 0) BM.page_seconds = (BM.page_seconds + MIN(took, 3 * BM.page_seconds)) / 2;
    g_free(out);
    bench_record_end(group);
}

/* ---- preparing the block lists, on one core or several ---- */

static void compile_job_done(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    if (GPOINTER_TO_UINT(d) != BM.round || !BM.runs) return;
    static gboolean failed;
    if (!ok) failed = TRUE;
    if (--BM.compiling > 0) return;
    Run *run = &g_array_index(BM.runs, Run, BM.at);
    char *group;
    bench_record_start(run, &group);
    if (failed) g_key_file_set_string(BM.results, group, "failed", "the lists could not be prepared");
    else g_key_file_set_integer(BM.results, group, "compile",
                                (int)((g_get_monotonic_time() - BM.run_began) / 1000));
    failed = FALSE;
    bench_record_end(group);
}

static void bench_compile(const Run *run) {
    char *store = g_build_filename(BM.dir, "compiled", NULL);
    g_mkdir_with_parents(store, 0700);
    GPtrArray *files = filter_files(B.filterdir, "ads");
    int jobs = variants[run->variant].by == BY_COMPILE
        ? MAX(1, MIN(MIN((int)g_get_num_processors(), 4), (int)files->len)) : 1;
    BM.compiling = 0;
    BM.run_began = g_get_monotonic_time();
    for (int i = 0; i < jobs; i++) {
        char *index = g_strdup_printf("%d", i), *count = g_strdup_printf("%d", jobs);
        GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL, B.self,
            "--compile-filters", B.filterdir, store, "ads", index, count, NULL);
        if (p) {
            BM.compiling++;
            g_subprocess_wait_check_async(p, NULL, compile_job_done, GUINT_TO_POINTER(BM.round));
        }
        g_free(index);
        g_free(count);
    }
    if (!BM.compiling) bench_stop("The block lists could not be prepared.");
    g_ptr_array_unref(files);
    g_free(store);
}

/* ---- a measured browser ---- */

static void bench_spawn(const Run *run) {
    const Variant *x = &variants[run->variant];
    /* a fresh profile */
    char *config = g_build_filename(BM.dir, "config", NULL);
    char *ours = g_build_filename(config, "sparrow", NULL);
    g_mkdir_with_parents(ours, 0700);
    char *ini = g_build_filename(ours, "config.ini", NULL);
    char *text = g_strdup_printf("[browser]\nrestore-session=false\n%s[memory]\n%s",
                                 x->browser, x->memory);
    g_file_set_contents(ini, text, -1, NULL);

    char *url = run->site == RUN_SPEEDOMETER ? g_strconcat(SPEEDOMETER,
                    gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.thorough)) ? "3" : "1", NULL)
              : run->site == RUN_STARTUP ? g_strdup("data:text/html,<title>start</title>started")
              : g_strdup(bench_sites[run->site].url);
    GSubprocessLauncher *l = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE);
    char *data = g_build_filename(BM.dir, "data", NULL), *cache = g_build_filename(BM.dir, "cache", NULL);
    char *store = g_build_filename(B.cachedir, "filters", NULL);
    g_subprocess_launcher_setenv(l, "XDG_CONFIG_HOME", config, TRUE);
    g_subprocess_launcher_setenv(l, "XDG_DATA_HOME", data, TRUE);
    g_subprocess_launcher_setenv(l, "XDG_CACHE_HOME", cache, TRUE);
    g_subprocess_launcher_setenv(l, "SPARROW_FILTERS", B.filterdir, TRUE);
    g_subprocess_launcher_setenv(l, "SPARROW_FILTER_STORE", store, TRUE);
    g_subprocess_launcher_setenv(l, "SPARROW_BENCH_URL", url, TRUE);
    g_subprocess_launcher_setenv(l, "SPARROW_SKIP_SETUP", "1", TRUE);
    g_subprocess_launcher_setenv(l, "SPARROW_NEW_INSTANCE", "1", TRUE);
    /* this process set engine switches for itself; each run must choose its own, or a
     * run would measure this browser's settings and not its own */
    for (int i = 0; env_set[i]; i++) g_subprocess_launcher_unsetenv(l, env_set[i]);
    const char *phases = "";
    if (run->site == RUN_STARTUP || run->discard) phases = "startup";    /* report at once */
    else if (run->site >= 0 && (BM.mask & SET_WAIT) &&
             (run->variant == 0 || x->set == SET_WAIT))
        phases = "scroll,again,link,tab";
    else if (run->site >= 0) phases = "scroll";
    g_subprocess_launcher_setenv(l, "SPARROW_BENCH_PHASES", phases, TRUE);
    BM.proc = g_subprocess_launcher_spawn(l, NULL, B.self, url, NULL);
    BM.run_began = g_get_monotonic_time();
    if (BM.proc) {
        BM.limit = g_timeout_add_seconds(run->site == RUN_SPEEDOMETER ? 1500 : 240,
                                         bench_too_long, NULL);
        g_subprocess_communicate_utf8_async(BM.proc, NULL, NULL, bench_finished_run,
                                            GUINT_TO_POINTER(BM.round));
    } else {
        bench_stop("The test browser could not be started.");
    }
    g_object_unref(l);
    g_free(url);
    g_free(store);
    g_free(data);
    g_free(cache);
    g_free(text);
    g_free(ini);
    g_free(ours);
    g_free(config);
}

static gboolean bench_spawn_later(gpointer round) {
    if (GPOINTER_TO_UINT(round) == BM.round && BM.runs)
        bench_spawn(&g_array_index(BM.runs, Run, BM.at));
    return G_SOURCE_REMOVE;
}

static void bench_next(void) {
    if (!BM.runs) return;
    delete_tree(BM.dir);
    if (BM.at >= BM.runs->len) {
        bench_stop("Finished. The results are open in a new tab.");
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(BM.bar), 1);
        show_results();
        return;
    }
    Run *run = &g_array_index(BM.runs, Run, BM.at);
    double left = 0;
    int mask = BM.mask;
    for (guint i = BM.at; i < BM.runs->len; i++)
        left += run_estimate(&g_array_index(BM.runs, Run, i), mask);
    int minutes = (int)(left / 60 + 1);
    char *s = g_strdup_printf("Test %u of %u: %s, %s. About %d minute%s left.", BM.at + 1,
        BM.runs->len, run_site_name(run->site),
        run->discard ? "warming up" : variants[run->variant].name, minutes, minutes == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(BM.state), s);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(BM.bar), (double)BM.at / BM.runs->len);
    g_free(s);
    g_mkdir_with_parents(BM.dir, 0700);
    if (run->site == RUN_COMPILE) {
        bench_compile(run);
    } else if (run->site == RUN_STARTUP) {
        /* Make it a start from the disk: ask the system to forget the program's files,
         * and for the setting under test, read them back in advance as at login. */
        const char *forget[] = { B.self, "--preload-evict", NULL };
        const char *read[] = { B.self, "--preload", NULL };
        g_spawn_sync(NULL, (char **)forget, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL);
        if (variants[run->variant].by == BY_STARTUP)
            g_spawn_sync(NULL, (char **)read, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL);
        g_timeout_add_seconds(3, bench_spawn_later, GUINT_TO_POINTER(BM.round));
    } else {
        bench_spawn(run);
    }
}

static char *cpu_model(void) {
    char *s = NULL, *r = NULL;
    if (g_file_get_contents("/proc/cpuinfo", &s, NULL, NULL)) {
        char *p = strstr(s, "model name");
        if (p && (p = strchr(p, ':'))) r = g_strndup(p + 2, strcspn(p + 2, "\n"));
        g_free(s);
    }
    if (!r) r = board_name();       /* 64-bit ARM lists only part numbers there */
    return r ? r : g_strdup("unknown processor");
}

static void bench_start(GtkButton *b, gpointer d) {
    gboolean synth = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.synth));
    int passes = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(BM.thorough)) ? 3 : 1;
    int mask = bench_chosen();
    if (!mask) {
        gtk_label_set_text(GTK_LABEL(BM.state), "Tick at least one group to test.");
        return;
    }
    BM.mask = mask;
    /* The measured browsers share these compiled rules: have the optional ones ready, or
     * the first run that uses them would be timed compiling them. */
    if (mask & SET_PAGES) start_filters(&B.annoy);
    for (int i = 0; i < 4; i++) gtk_widget_set_sensitive(BM.sets[i], FALSE);
    BM.runs = g_array_new(FALSE, FALSE, sizeof(Run));
    for (int p = 0; p < passes; p++) bench_plan(BM.runs, mask);
    for (guint v = 0; synth && v < G_N_ELEMENTS(variants); v++) {    /* what changes scripts or drawing */
        const char *k = variants[v].key;
        if (v == 0 || (g_str_equal(k, "no-jit") && (mask & SET_MEM)) ||
            ((g_str_equal(k, "gpu") || g_str_equal(k, "threads")) && (mask & SET_DRAW)))
            bench_add(BM.runs, v, RUN_SPEEDOMETER);
    }
    estimate_speed();
    BM.at = 0;
    if (BM.results) g_key_file_free(BM.results);
    BM.results = g_key_file_new();
    char *cpu = cpu_model();
    GDateTime *now = g_date_time_new_now_local();
    char *date = g_date_time_format(now, "%Y-%m-%d %H:%M");
    char *stamp = g_date_time_format(now, "%Y%m%d-%H%M%S");
    g_key_file_set_string(BM.results, "info", "date", date);
    g_key_file_set_string(BM.results, "info", "processor", cpu);
    g_key_file_set_integer(BM.results, "info", "memory-mb", total_ram_mb());
    g_key_file_set_integer(BM.results, "info", "cores", (int)g_get_num_processors());
    char *dir = g_build_filename(B.datadir, "benchmarks", NULL);
    g_mkdir_with_parents(dir, 0700);
    char *name = g_strconcat(stamp, ".ini", NULL);
    g_object_set_data_full(G_OBJECT(BM.window), "file", g_build_filename(dir, name, NULL), g_free);
    g_free(BM.dir);
    BM.dir = g_build_filename(B.cachedir, "benchmark-run", NULL);
    gtk_widget_set_sensitive(BM.start, FALSE);
    /* Free this browser's own page memory, so the runs have the machine. A tab with typed
     * text, a login or a popup keeps its page. */
    if (current_tab() && g_strcmp0(current_tab()->uri, "sparrow:home") != 0) tab_new("sparrow:home", TRUE);
    for (GList *l = B.tabs; l; l = l->next)
        if (!tab_protected(l->data)) tab_unload(l->data);
    g_free(name);
    g_free(dir);
    g_free(stamp);
    g_free(date);
    g_date_time_unref(now);
    g_free(cpu);
    bench_next();
}

/* The profile of a cancelled run, once its browser has ended. */
static gboolean bench_sweep(gpointer d) {
    if (!BM.runs && BM.dir) delete_tree(BM.dir);
    return G_SOURCE_REMOVE;
}

static void bench_closed(GtkWidget *w, gpointer d) {
    BM.window = NULL;
    if (BM.runs) g_timeout_add_seconds(3, bench_sweep, NULL);
    bench_stop(NULL);
}

static GtkWidget *bench_text(const char *s) {
    GtkWidget *l = gtk_label_new(s);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 62);
    return l;
}

static void show_benchmark_window(void) {
    if (BM.window) {
        gtk_window_present(GTK_WINDOW(BM.window));
        return;
    }
    GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(w), "Test settings on this computer");
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(B.win));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(w), TRUE);
    fit_window(GTK_WINDOW(w), 520, 300);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    gtk_box_pack_start(GTK_BOX(box), bench_text("Loads Wikipedia, BBC News and the Guardian "
        "with the defaults and with each setting changed, and measures memory, load time, "
        "processor time and scrolling. Test windows open and close by themselves. Open tabs "
        "are unloaded first, except those with typed text or a login. Nothing is changed afterwards unless you choose to."),
        FALSE, FALSE, 0);
    static const char *const sets[] = {
        "Graphics card and more threads",
        "Memory savers",
        ("What pages load: pictures, fonts and video, simple views, ads, mobile pages, "
         "JavaScript, dark mode"),           /* one entry on two lines */
        "Waiting: page cache, link prefetch, new tabs, start-up, preparing block lists" };
    for (int i = 0; i < 4; i++) {
        BM.sets[i] = gtk_check_button_new();
        GtkWidget *label = bench_text(sets[i]);
        gtk_label_set_max_width_chars(GTK_LABEL(label), 56);
        gtk_container_add(GTK_CONTAINER(BM.sets[i]), label);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(BM.sets[i]), TRUE);
        gtk_box_pack_start(GTK_BOX(box), BM.sets[i], FALSE, FALSE, 0);
    }
    GtkWidget *left = bench_text("");
    char *small = g_markup_printf_escaped("<small>%s</small>", "Not tested, because a short test "
        "cannot show them: looking up addresses at start-up, refreshing the page cache while "
        "idle, mpv's light video output and encrypted DNS.");
    gtk_label_set_markup(GTK_LABEL(left), small);
    g_free(small);
    gtk_box_pack_start(GTK_BOX(box), left, FALSE, FALSE, 0);
    BM.synth = gtk_check_button_new_with_label("Also run BrowserBench Speedometer (synthetic, slow)");
    BM.thorough = gtk_check_button_new_with_label("Thorough: three passes, takes three times as long");
    BM.eta = bench_text("");
    BM.bar = gtk_progress_bar_new();
    BM.state = bench_text("");
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    BM.start = gtk_button_new_with_label("Start");
    GtkWidget *cancel = gtk_button_new_with_label("Cancel and close");
    g_signal_connect(BM.start, "clicked", G_CALLBACK(bench_start), NULL);
    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_widget_destroy), w);
    gtk_box_pack_end(GTK_BOX(row), BM.start, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row), cancel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BM.synth, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BM.thorough, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BM.eta, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BM.bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), BM.state, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(w), box);
    g_signal_connect(w, "destroy", G_CALLBACK(bench_closed), NULL);
    g_signal_connect(w, "key-press-event", G_CALLBACK(on_escape_closes), BM.start);
    BM.window = w;
    for (int i = 0; i < 4; i++) g_signal_connect(BM.sets[i], "toggled", G_CALLBACK(bench_show_eta), NULL);
    g_signal_connect(BM.synth, "toggled", G_CALLBACK(bench_show_eta), NULL);
    g_signal_connect(BM.thorough, "toggled", G_CALLBACK(bench_show_eta), NULL);
    bench_show_eta(NULL, NULL);
    fit_to_screen(w);
    gtk_widget_show_all(w);
}

/* For Optimize, which runs the shorter groups and says so. */
static void bench_choose(int mask) {
    for (int i = 0; BM.window && i < 4; i++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(BM.sets[i]), (mask >> i) & 1);
}

/* ---------- results page ---------- */

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* Median of one value over the runs of a variant on one site; -1 if none. */
static double bench_value(GKeyFile *k, const char *variant, const char *site, const char *key) {
    double v[16];
    int n = 0;
    char **groups = g_key_file_get_groups(k, NULL);
    for (int i = 0; groups[i] && n < 16; i++) {
        char *gv = g_key_file_get_string(k, groups[i], "variant", NULL);
        char *gs = g_key_file_get_string(k, groups[i], "site", NULL);
        if (g_strcmp0(gv, variant) == 0 && g_strcmp0(gs, site) == 0 &&
            g_key_file_has_key(k, groups[i], key, NULL))
            v[n++] = g_key_file_get_double(k, groups[i], key, NULL);
        g_free(gv);
        g_free(gs);
    }
    g_strfreev(groups);
    if (!n) return -1;
    qsort(v, n, sizeof *v, cmp_double);
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

/* Whether a run was recorded at all: a stopped or partial test never reaches some. */
static gboolean bench_tried(GKeyFile *k, const char *variant) {
    gboolean found = FALSE;
    char **groups = g_key_file_get_groups(k, NULL);
    for (int i = 0; groups[i] && !found; i++) {
        char *gv = g_key_file_get_string(k, groups[i], "variant", NULL);
        found = g_strcmp0(gv, variant) == 0;
        g_free(gv);
    }
    g_strfreev(groups);
    return found;
}

/* Averages over the sites that both this setting and the defaults completed. */
static gboolean bench_compare(GKeyFile *k, const char *variant, const char *key,
                              double *mine, double *base) {
    *mine = *base = 0;
    int n = 0;
    for (guint s = 0; s < G_N_ELEMENTS(bench_sites); s++) {
        double a = bench_value(k, variant, bench_sites[s].name, key);
        double b = bench_value(k, "default", bench_sites[s].name, key);
        if (a < 0 || b < 0) continue;
        *mine += a;
        *base += b;
        n++;
    }
    if (n) {
        *mine /= n;
        *base /= n;
    }
    return n > 0;
}

/* Page timings are noisy: a difference counts only if at least two sites show it (one,
 * for a setting that was measured on one). factor < 1 asks for "this much lower". */
static gboolean bench_agrees(GKeyFile *k, const char *variant, const char *key, double factor) {
    int sites = 0, agree = 0;
    for (guint s = 0; s < G_N_ELEMENTS(bench_sites); s++) {
        double a = bench_value(k, variant, bench_sites[s].name, key);
        double b = bench_value(k, "default", bench_sites[s].name, key);
        if (a < 0 || b <= 0) continue;
        sites++;
        agree += factor < 1 ? a <= b * factor : a >= b * factor;
    }
    return sites && agree >= MIN(sites, 2);
}

static double percent(double mine, double base) { return base > 0 ? (mine - base) / base * 100 : 0; }

static void bench_verdict(GString *s, const Variant *x, const char *verdict, gboolean costly) {
    if (verdict && *verdict)
        g_string_append_printf(s, "<td class=%c>%s %s <a href='sparrow-bench:%s'>Turn on</a></tr>",
                               costly ? 'a' : 'g', verdict, x->caveat, x->key);
    else
        g_string_append(s, "<td>No clear benefit here; leave it off.</tr>");
}

/* The settings judged by loading and scrolling pages. */
static void bench_page_rows(GString *s, GKeyFile *k, int set, const char *title) {
    gboolean any = FALSE;
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++)
        any |= variants[v].set == set && bench_tried(k, variants[v].key);
    if (!any) return;
    g_string_append_printf(s, "<tr><th colspan=7>%s</tr>", title);
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++) {
        const Variant *x = &variants[v];
        if (x->set != set || !bench_tried(k, x->key)) continue;
        double mem, mem0, load, load0, cpu, cpu0, fps, fps0, sc, sc0;
        gboolean m = bench_compare(k, x->key, "memory", &mem, &mem0);
        gboolean l = bench_compare(k, x->key, "load", &load, &load0);
        gboolean c = bench_compare(k, x->key, "cpu", &cpu, &cpu0);
        gboolean sm = bench_compare(k, x->key, "fps", &fps, &fps0) &&
                      bench_compare(k, x->key, "scrollcpu", &sc, &sc0);
        double score = bench_value(k, x->key, "Speedometer", "score");
        g_string_append_printf(s, "<tr><td>%s%s", x->name,
                               x->by == BY_YOUTUBE ? " <small>(YouTube search only)</small>" : "");
        if (m) g_string_append_printf(s, "<td>%.0f MB<br><small>%+.0f</small>", mem, mem - mem0);
        else g_string_append(s, "<td>failed");
        if (l) g_string_append_printf(s, "<td>%.1f s<br><small>%+.0f%%</small>", load / 1000, percent(load, load0));
        else g_string_append(s, "<td>-");
        if (c) g_string_append_printf(s, "<td>%.1f s<br><small>%+.0f%%</small>", cpu, percent(cpu, cpu0));
        else g_string_append(s, "<td>-");
        if (sm) g_string_append_printf(s, "<td>%.0f/s<br><small>%.1f s</small>", fps, sc);
        else g_string_append(s, "<td>-");
        if (score >= 0) g_string_append_printf(s, "<td>%.2f", score); else g_string_append(s, "<td>-");
        if (!m || !l || !c) {
            g_string_append(s, "<td>not measured</tr>");
            continue;
        }
        if (x->info) {
            g_string_append_printf(s, "<td>For comparison with the defaults: memory %+.0f MB, "
                                      "load time %+.0f%%.</tr>", mem - mem0, percent(load, load0));
            continue;
        }
        double saved = mem0 - mem;
        GString *good = g_string_new(NULL);
        gboolean costly = FALSE;
        if (set == SET_DRAW) {
            gboolean smoother = sm && ((fps >= fps0 * 1.15 && bench_agrees(k, x->key, "fps", 1.1)) ||
                (fps >= fps0 * 0.95 && sc <= sc0 * 0.8 && bench_agrees(k, x->key, "scrollcpu", 0.85)));
            gboolean quicker = load <= load0 * 0.85 && bench_agrees(k, x->key, "load", 0.9);
            if (smoother) g_string_append(good, "Scrolls better here. ");
            if (quicker) g_string_append(good, "Pages load sooner. ");
            if (good->len) {
                g_string_append_printf(good, "Uses %.0f MB %s memory.", ABS(saved), saved < 0 ? "more" : "less");
                costly = saved < 0;
            }
        } else if (set == SET_MEM) {
            if (saved >= 15) {
                g_string_append(good, "Saves memory here.");
                if (percent(cpu, cpu0) > 15) {
                    g_string_append_printf(good, " Costs %.0f%% more processor time.", percent(cpu, cpu0));
                    costly = TRUE;
                }
            } else if (percent(cpu, cpu0) <= -15 && saved > -15 && bench_agrees(k, x->key, "cpu", 0.9)) {
                g_string_append(good, "Less processor time here.");
            }
        } else {
            if (saved >= 15) g_string_append_printf(good, "%.0f MB less memory. ", saved);
            if (percent(load, load0) <= -15 && bench_agrees(k, x->key, "load", 0.9)) g_string_append_printf(good, "Loads %.0f%% sooner. ", -percent(load, load0));
            if (percent(cpu, cpu0) <= -15 && bench_agrees(k, x->key, "cpu", 0.9)) g_string_append_printf(good, "%.0f%% less processor time. ", -percent(cpu, cpu0));
            if (good->len) g_string_prepend(good, "Lighter here: ");
        }
        bench_verdict(s, x, good->str, costly);
        g_string_free(good, TRUE);
    }
}

/* The settings judged by something you wait for. */
static void bench_wait_rows(GString *s, GKeyFile *k) {
    gboolean any = FALSE;
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++)
        any |= variants[v].set == SET_WAIT && bench_tried(k, variants[v].key);
    if (!any) return;
    g_string_append(s, "<h4>Waiting</h4><table><tr><th>Setting<th>What was timed<th>Defaults"
                       "<th>With it<th>Memory<th>What it means here</tr>");
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++) {
        const Variant *x = &variants[v];
        if (x->set != SET_WAIT || !bench_tried(k, x->key)) continue;
        const char *what = x->by == BY_SECOND ? "a second visit to a page"
            : x->by == BY_LINK ? "following a link after pointing at it"
            : x->by == BY_NEWTAB ? "a page in a new tab"
            : x->by == BY_STARTUP ? "starting from the disk" : "preparing the ad rules";
        double mine = -1, base = -1;
        if (x->by == BY_STARTUP || x->by == BY_COMPILE) {
            const char *site = x->by == BY_STARTUP ? "Start-up" : "Block lists";
            const char *key = x->by == BY_STARTUP ? "startup" : "compile";
            mine = bench_value(k, x->key, site, key);
            base = bench_value(k, "default", site, key);
        } else {
            const char *key = x->by == BY_SECOND ? "load2" : x->by == BY_LINK ? "next" : "newtab";
            if (!bench_compare(k, x->key, key, &mine, &base)) mine = base = -1;
        }
        g_string_append_printf(s, "<tr><td>%s<td>%s", x->name, what);
        if (mine < 0 || base < 0) {
            g_string_append(s, "<td>-<td>-<td>-<td>not measured</tr>");
            continue;
        }
        g_string_append_printf(s, "<td>%.2f s<td>%.2f s", base / 1000, mine / 1000);
        double mem, mem0, extra = 0;
        if (x->by != BY_STARTUP && x->by != BY_COMPILE && bench_compare(k, x->key, "memory", &mem, &mem0)) {
            extra = mem - mem0;
            g_string_append_printf(s, "<td>%+.0f MB", extra);
        } else {
            g_string_append(s, "<td>-");
        }
        if (x->info) {
            g_string_append_printf(s, "<td>For comparison: %+.0f%% time.</tr>", percent(mine, base));
        } else if (percent(mine, base) <= -15 && base - mine >= 50 &&
                   (x->by == BY_STARTUP || x->by == BY_COMPILE ||
                    bench_agrees(k, x->key, x->by == BY_SECOND ? "load2" : x->by == BY_LINK ? "next"
                                                                         : "newtab", 0.9))) {
            char *good = g_strdup_printf("%.0f%% sooner here.", -percent(mine, base));
            bench_verdict(s, x, good, extra >= 15);
            g_free(good);
        } else {
            bench_verdict(s, x, NULL, FALSE);
        }
    }
    g_string_append(s, "</table>");
}

static void bench_report(GString *s, GKeyFile *k) {
    char *date = g_key_file_get_string(k, "info", "date", NULL);
    char *cpu = g_key_file_get_string(k, "info", "processor", NULL);
    int cores = g_key_file_get_integer(k, "info", "cores", NULL);
    char *h = g_markup_printf_escaped("<h3>%s</h3><p class=m>%s%s%d MB of memory</p>",
        date ? date : "?", cpu ? cpu : "?", ", ", g_key_file_get_integer(k, "info", "memory-mb", NULL));
    g_string_append(s, h);
    g_free(h);
    if (cores) g_string_append_printf(s, "<p class=m>%d processor core%s</p>", cores, cores == 1 ? "" : "s");
    g_free(date);
    g_free(cpu);
    g_string_append(s, "<table><tr><th>Setting<th>Memory<th>Load time<th>Processor time"
                       "<th>Scrolling<th>Speedometer<th>What it means here</tr><tr><td>Current defaults");
    double v, b;
    const char *keys[] = { "memory", "load", "cpu" };
    for (int i = 0; i < 3; i++) {
        if (!bench_compare(k, "default", keys[i], &v, &b)) g_string_append(s, "<td>-");
        else if (i == 0) g_string_append_printf(s, "<td>%.0f MB", v);
        else g_string_append_printf(s, "<td>%.1f s", i == 1 ? v / 1000 : v);
    }
    double fps, sc, x;
    if (bench_compare(k, "default", "fps", &fps, &x) && bench_compare(k, "default", "scrollcpu", &sc, &x))
        g_string_append_printf(s, "<td>%.0f/s<br><small>%.1f s</small>", fps, sc);
    else g_string_append(s, "<td>-");
    double score = bench_value(k, "default", "Speedometer", "score");
    if (score >= 0) g_string_append_printf(s, "<td>%.2f", score); else g_string_append(s, "<td>-");
    g_string_append(s, "<td>the comparison</tr>");
    bench_page_rows(s, k, SET_DRAW, "Graphics card and threads");
    bench_page_rows(s, k, SET_MEM, "Memory savers");
    bench_page_rows(s, k, SET_PAGES, "What pages load");
    g_string_append(s, "</table>");
    bench_wait_rows(s, k);
    g_string_append(s, "<details><summary>Every site</summary><table><tr><th>Site<th>Setting"
                       "<th>Memory<th>Load<th>Processor<th>Scrolling<th>Second visit<th>Link<th>New tab</tr>");
    for (guint site = 0; site < G_N_ELEMENTS(bench_sites); site++)
        for (guint n = 0; n < G_N_ELEMENTS(variants); n++) {
            const char *key = variants[n].key, *name = bench_sites[site].name;
            char **groups = g_key_file_get_groups(k, NULL);
            gboolean ran = FALSE;
            for (int i = 0; groups[i] && !ran; i++) {
                char *gv = g_key_file_get_string(k, groups[i], "variant", NULL);
                char *gs = g_key_file_get_string(k, groups[i], "site", NULL);
                ran = !g_strcmp0(gv, key) && !g_strcmp0(gs, name);
                g_free(gv);
                g_free(gs);
            }
            g_strfreev(groups);
            if (!ran) continue;
            double a = bench_value(k, key, name, "memory");
            g_string_append_printf(s, "<tr><td>%s<td>%s", name, variants[n].name);
            if (a < 0) {
                g_string_append(s, "<td colspan=7>did not finish (too slow or out of memory)</tr>");
                continue;
            }
            g_string_append_printf(s, "<td>%.0f MB<td>%.1f s<td>%.1f s", a,
                bench_value(k, key, name, "load") / 1000, bench_value(k, key, name, "cpu"));
            double f = bench_value(k, key, name, "fps");
            if (f >= 0) g_string_append_printf(s, "<td>%.0f/s, %.1f s", f, bench_value(k, key, name, "scrollcpu"));
            else g_string_append(s, "<td>-");
            const char *more[] = { "load2", "next", "newtab" };
            for (int i = 0; i < 3; i++) {
                double t = bench_value(k, key, name, more[i]);
                if (t >= 0) g_string_append_printf(s, "<td>%.2f s", t / 1000);
                else g_string_append(s, "<td>-");
            }
            g_string_append(s, "</tr>");
        }
    g_string_append(s, "</table></details>");
}

static void bench_page(GString *s) {
    g_string_assign(s, "<!doctype html><meta charset=utf-8><title>Test results</title><style>"
        "body{font:15px sans-serif;max-width:64em;margin:2em auto;padding:0 1em}table{border-collapse:"
        "collapse;width:100%;margin-bottom:1em}td,th{border:1px solid #bbb;padding:.35em .5em;"
        "text-align:left;vertical-align:top}small{color:#666}"
        ".g{background:#d9f2dc}.a{background:#fdf0cc}.m{color:#666}@media(prefers-color-scheme:dark){"
        ":root{color-scheme:dark}body{background:#1b1d1f;color:#d6d3cd}.g{background:#1f4527}"
        ".a{background:#4d3f10}a{color:#8ab4f8}small{color:#aaa}}</style><h2>How this computer did</h2>"
        "<p>Memory is the whole browser. Lower is better for everything except frames per second "
        "and Speedometer. The small figure is the difference from the defaults (for scrolling, the "
        "processor time). Real websites change and networks vary, so small differences mean "
        "nothing: run a thorough test before relying on one. Load time is the first page after "
        "starting; with the graphics card on, that first page can take seconds longer than later "
        "ones. Settings marked \"for comparison\" "
        "only show what a choice costs. Settings take effect after restarting Sparrow.</p>");
    char *dir = g_build_filename(B.datadir, "benchmarks", NULL);
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d)))
        if (g_str_has_suffix(n, ".ini")) g_ptr_array_add(names, g_strdup(n));
    if (d) g_dir_close(d);
    g_ptr_array_sort(names, cmpstr);
    for (int i = (int)names->len - 1; i >= 0 && i >= (int)names->len - 5; i--) {
        char *p = g_build_filename(dir, names->pdata[i], NULL);
        GKeyFile *k = g_key_file_new();
        if (g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL)) bench_report(s, k);
        g_key_file_free(k);
        g_free(p);
    }
    if (!names->len)
        g_string_append(s, "<p>No test has been run yet. Menu, Settings, This computer.</p>");
    g_ptr_array_unref(names);
    g_free(dir);
}

static void show_results(void) { tab_new("sparrow:benchmark", TRUE); }

/* A "Turn on" link on the results page. */
static void bench_apply(const char *key) {
    for (guint v = 1; v < G_N_ELEMENTS(variants); v++) {
        const Variant *x = &variants[v];
        if (!g_str_equal(x->key, key) || x->info) continue;
        const struct { const char *group, *lines; } parts[] = {
            { "browser", x->browser }, { "memory", x->memory } };
        for (int p = 0; p < 2; p++) {
            char **lines = g_strsplit(parts[p].lines, "\n", -1);    /* "name=value" each */
            for (int i = 0; lines[i]; i++) {
                char *eq = strchr(lines[i], '=');
                if (!eq) continue;
                *eq = 0;
                g_key_file_set_value(B.cfg, parts[p].group, lines[i], eq + 1);
            }
            g_strfreev(lines);
        }
        save_config();
        if (g_str_equal(x->key, "preload-login")) preload_apply(TRUE);
        apply_globals();
        char *msg = g_strdup_printf("Turned on: %s. Restart Sparrow to apply it.", x->name);
        status(msg, 10);
        g_free(msg);
    }
}
