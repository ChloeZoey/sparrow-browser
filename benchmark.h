/* Measures which settings help on this computer. Each run is a separate
 * browser (some settings only apply at startup) with an empty profile and the
 * same compiled ad rules, one at a time. Included by sparrow.c.
 *
 * The measured browser is told what to do through SPARROW_BENCH_URL and
 * reports on standard output. */

#define SPEEDOMETER "https://browserbench.org/Speedometer3.1/?startAutomatically&iterationCount="

/* ---------- inside the measured browser ---------- */

static guint64 bytes_so_far(void);

static struct {
    gint64 started, visit_started;
    gboolean armed, done;
    guint polls;
    int visit, load1;               /* second-visit test: which visit, and how long the first took */
    guint64 bytes1;
    gboolean snapped;               /* memory and processor time were noted before the extras */
    long mb;
    double cpu;
    int waiting;                    /* which extra load is being timed */
    guint step;                     /* so that a late timeout is ignored */
    gint64 asked;
    WebKitWebView *view;
} child;

static const char *bench_url(void) { return g_getenv("SPARROW_BENCH_URL"); }

/* Memory (PSS) and processor time of this process and everything under it. */
static void tree_usage(long *pss_mb, double *cpu_s) {
    GArray *pids = g_array_new(FALSE, FALSE, sizeof(int));
    int self = getpid();
    g_array_append_val(pids, self);
    long kb = 0;
    double ticks = 0;
    for (guint i = 0; i < pids->len; i++) {
        int pid = g_array_index(pids, int, i);
        char path[64], *s = NULL;
        g_snprintf(path, sizeof path, "/proc/%d/smaps_rollup", pid);
        if (g_file_get_contents(path, &s, NULL, NULL)) {
            char *p = strstr(s, "\nPss:");
            if (p) kb += atol(p + 5);
            g_clear_pointer(&s, g_free);
        }
        g_snprintf(path, sizeof path, "/proc/%d/stat", pid);
        if (g_file_get_contents(path, &s, NULL, NULL)) {
            char *p = strrchr(s, ')');
            unsigned long u = 0, k = 0;
            if (p && sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &u, &k) == 2)
                ticks += u + k;
            g_clear_pointer(&s, g_free);
        }
        GDir *d = g_dir_open("/proc", 0, NULL);
        const char *n;
        while (d && (n = g_dir_read_name(d))) {
            if (!g_ascii_isdigit(*n)) continue;
            g_snprintf(path, sizeof path, "/proc/%s/stat", n);
            if (!g_file_get_contents(path, &s, NULL, NULL)) continue;
            char *p = strrchr(s, ')');
            int parent = 0, child_pid = atoi(n);
            if (p && sscanf(p + 2, "%*c %d", &parent) == 1 && parent == pid)
                g_array_append_val(pids, child_pid);
            g_clear_pointer(&s, g_free);
        }
        if (d) g_dir_close(d);
    }
    *pss_mb = kb / 1024;
    *cpu_s = ticks / sysconf(_SC_CLK_TCK);
    g_array_unref(pids);
}

static void child_report(const char *extra) {
    if (child.done) return;
    child.done = TRUE;
    long mb = child.mb;
    double cpu = child.cpu;
    if (!child.snapped) tree_usage(&mb, &cpu);
    printf("BENCH memory=%ld cpu=%.1f %s\n", mb, cpu, extra);
    fflush(stdout);
    exit(0);        /* nothing of this profile is kept */
}

static gboolean child_settled(gpointer d) {
    child_report(d);
    return G_SOURCE_REMOVE;
}

static void child_score(GObject *o, GAsyncResult *r, gpointer d) {
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    if (!v) return;
    char *s = jsc_value_to_string(v);
    if (g_ascii_isdigit(*s)) {
        char *extra = g_strdup_printf("score=%s", s);
        child_report(extra);
    }
    g_free(s);
    g_object_unref(v);
}

static gboolean child_poll(gpointer view) {
    webkit_web_view_evaluate_javascript(view,
        "(document.getElementById('result-number')||{}).textContent||''", -1, NULL, NULL, NULL,
        child_score, NULL);
    return G_SOURCE_CONTINUE;
}

/* SPARROW_BENCH_TWICE: after the page has settled, open the same address again as a
 * fresh visit (not a reload) and report both, to see what a cache saves. */
static gboolean child_visit_again(gpointer view) {
    child.visit = 2;
    child.visit_started = g_get_monotonic_time();
    webkit_web_view_load_uri(view, bench_url());
    return G_SOURCE_REMOVE;
}

/* ---------- the phases after the first load ----------
 * SPARROW_BENCH_PHASES names them. Memory and processor time are noted once the page
 * has settled, before any of them, so that they compare between settings whether or not
 * a setting has extra things timed:
 *   scroll  eight seconds of scrolling: frames per second and processor time
 *   again   the same address once more, as a new visit (the page cache)
 *   link    point at a link, wait, follow it (prefetch on hover)
 *   tab     a page in a new tab (a page process kept ready)
 *   startup nothing: answer as soon as the first page has loaded (timed from outside) */

static void bench_open_tab(const char *uri);

static GString *child_extra;
enum { WAIT_NONE, WAIT_AGAIN, WAIT_LINK, WAIT_TAB };

static gboolean child_has(const char *phase) {
    const char *p = g_getenv("SPARROW_BENCH_PHASES");
    return p && strstr(p, phase);
}

static void child_done_all(void) { child_report(child_extra->str); }

static void child_next_tab(void);
static void child_next_link(void);
static void child_next_again(void);

/* An extra load that never reports (a page that routes by script, say) is skipped. */
static gboolean child_gave_up(gpointer step) {
    if (GPOINTER_TO_UINT(step) != child.step) return G_SOURCE_REMOVE;
    int was = child.waiting;
    child.waiting = WAIT_NONE;
    child.step++;
    if (was == WAIT_AGAIN) child_next_link();
    else if (was == WAIT_LINK) child_next_tab();
    else if (was == WAIT_TAB) child_done_all();
    return G_SOURCE_REMOVE;
}

static void child_wait_for(int what) {
    child.waiting = what;
    child.asked = g_get_monotonic_time();
    g_timeout_add_seconds(20, child_gave_up, GUINT_TO_POINTER(++child.step));
}

static gboolean child_open_new_tab(gpointer d) {
    child_wait_for(WAIT_TAB);
    bench_open_tab("data:text/html,<title>new</title>a new tab");
    return G_SOURCE_REMOVE;
}

static void child_next_tab(void) {
    if (child_has("tab")) g_timeout_add_seconds(3, child_open_new_tab, NULL);
    else child_done_all();
}

/* The pointer has rested on the link for a while: follow it, and time that. */
static void child_pointed(GObject *o, GAsyncResult *r, gpointer d) {
    JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    if (!v || !jsc_value_is_string(v)) {            /* no suitable link on this page */
        if (v) g_object_unref(v);
        child_next_tab();
        return;
    }
    char *href = jsc_value_to_string(v);
    g_object_unref(v);
    child_wait_for(WAIT_LINK);
    GVariantDict args;
    g_variant_dict_init(&args, NULL);
    g_variant_dict_insert(&args, "to", "s", href);
    /* go where the link goes (a scripted click is ignored by some pages) */
    webkit_web_view_call_async_javascript_function(WEBKIT_WEB_VIEW(o), "location.assign(to);",
        -1, g_variant_dict_end(&args), "sparrow-bench", NULL, NULL, NULL, NULL);
    g_free(href);
}

static gboolean child_point(gpointer d) {
    webkit_web_view_call_async_javascript_function(child.view,
        "const bad = /log-?out|sign|delete|remove|cancel|checkout|buy|vote|like|subscribe|download|login|edit|action=|special:/i;"
        "const links = [...document.querySelectorAll('main a[href], article a[href]'), ...document.querySelectorAll('a[href]')];"
        "const a = links.find(a => { const u = new URL(a.href, location);"
        "  return u.origin === location.origin && u.pathname !== location.pathname && u.pathname.length > 6 &&"
        "    !bad.test(u.pathname + u.search) && !/main_page|^\\/(index)?$/i.test(u.pathname) &&"
        "    a.textContent.trim().length > 8 && a.getClientRects().length; });"
        "if (!a) return false;"
        "a.dispatchEvent(new PointerEvent('pointerover', { bubbles: true, pointerType: 'mouse' }));"
        "await new Promise(r => setTimeout(r, 1500)); return a.href;",
        -1, NULL, "sparrow-bench", NULL, NULL, child_pointed, NULL);
    return G_SOURCE_REMOVE;
}

static void child_next_link(void) {
    if (child_has("link")) g_timeout_add_seconds(3, child_point, NULL);
    else child_next_tab();
}

static gboolean child_load_again(gpointer d) {
    child_wait_for(WAIT_AGAIN);
    webkit_web_view_load_uri(child.view, bench_url());
    return G_SOURCE_REMOVE;
}

static void child_next_again(void) {
    if (child_has("again")) g_timeout_add_seconds(1, child_load_again, NULL);
    else child_next_link();
}

/* Scrolls the page up and down for eight seconds by script, counting the frames drawn,
 * and measures the processor time of the whole browser meanwhile: what drawing with the
 * graphics card or on more threads is meant to improve. */
static double scroll_cpu_before;

static void child_scrolled(GObject *o, GAsyncResult *r, gpointer d) {
    JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    long mb;
    double cpu;
    tree_usage(&mb, &cpu);
    if (v && jsc_value_is_number(v))
        g_string_append_printf(child_extra, " fps=%d scrollcpu=%d.%d",
            (int)(jsc_value_to_double(v) + 0.5), (int)(cpu - scroll_cpu_before),
            (int)((cpu - scroll_cpu_before) * 10) % 10);
    if (v) g_object_unref(v);
    child_next_again();
}

static gboolean child_page_settled(gpointer d) {
    tree_usage(&child.mb, &child.cpu);
    child.snapped = TRUE;
    if (!child_has("scroll")) {
        child_next_again();
        return G_SOURCE_REMOVE;
    }
    scroll_cpu_before = child.cpu;
    webkit_web_view_call_async_javascript_function(child.view,
        "return await new Promise(done => { let n = 0, way = 1; const t0 = performance.now();"
        " const step = t => { n++; scrollBy(0, 24 * way);"
        "  if (scrollY <= 0) way = 1; else if (innerHeight + scrollY >= document.documentElement.scrollHeight - 2) way = -1;"
        "  if (t - t0 < 8000) requestAnimationFrame(step); else done(n / ((t - t0) / 1000)); };"
        " requestAnimationFrame(step); });",
        -1, NULL, "sparrow-bench", NULL, NULL, child_scrolled, NULL);
    return G_SOURCE_REMOVE;
}

/* Called as a page of the measured browser finishes loading, or its process dies. */
static void child_loaded(WebKitWebView *view) {
    if (!bench_url() || child.done) return;
    int ms = (int)((g_get_monotonic_time() - child.asked) / 1000);
    if (child.waiting != WAIT_NONE) {                       /* one of the timed extras */
        int was = child.waiting;
        child.waiting = WAIT_NONE;
        child.step++;
        if (was == WAIT_AGAIN) {
            g_string_append_printf(child_extra, " load2=%d", ms);
            child_next_link();
        } else if (was == WAIT_LINK) {
            g_string_append_printf(child_extra, " next=%d", ms);
            child_next_tab();
        } else {
            g_string_append_printf(child_extra, " newtab=%d", ms);
            child_done_all();
        }
        return;
    }
    if (child.armed && child.visit == 2) {                  /* the second visit */
        static char extra[160];
        g_snprintf(extra, sizeof extra, "load=%d load2=%d bytes=%llu bytes2=%llu", child.load1,
                   (int)((g_get_monotonic_time() - child.visit_started) / 1000),
                   (unsigned long long)child.bytes1,
                   (unsigned long long)(bytes_so_far() - child.bytes1));
        child.visit = 3;
        g_timeout_add_seconds(6, child_settled, extra);
        return;
    }
    if (child.armed) return;
    child.armed = TRUE;
    child.view = view;
    if (g_getenv("SPARROW_BENCH_TWICE") && !g_str_has_prefix(bench_url(), SPEEDOMETER)) {
        child.visit = 1;
        child.load1 = (int)((g_get_monotonic_time() - child.started) / 1000);
        child.bytes1 = bytes_so_far();
        g_timeout_add_seconds(6, child_visit_again, view);          /* let it settle first */
        return;
    }
    if (g_str_has_prefix(bench_url(), SPEEDOMETER)) {
        g_timeout_add_seconds(3, child_poll, view);
        return;
    }
    child_extra = g_string_new(NULL);
    g_string_printf(child_extra, "load=%d", (int)((g_get_monotonic_time() - child.started) / 1000));
    if (child_has("startup")) {
        child_report(child_extra->str);
    } else if (g_getenv("SPARROW_BENCH_PHASES")) {
        g_timeout_add_seconds(6, child_page_settled, NULL);      /* let the page settle */
    } else {
        g_timeout_add_seconds(6, child_settled, child_extra->str);
    }
}

static void child_failed(const char *why) {
    if (bench_url()) child_report(why);
}
