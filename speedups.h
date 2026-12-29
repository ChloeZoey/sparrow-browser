/* Work done ahead of time so that things are fast when you need them: looking up
 * addresses at start-up, refreshing the page cache while idle, reading Sparrow's own
 * files into the system's cache at login, a spare page process, and prefetching a link
 * when the pointer rests on it. Each is a setting; the costly ones are off by default.
 * Included by sparrow.c after optimize.h. */

/* ---------- 1. look up addresses at start-up ---------- */

static void warm_add(GHashTable *hosts, const char *uri) {
    char *h = uri && is_web(uri) ? host_of(uri) : NULL;
    if (h && g_hash_table_size(hosts) < 14) g_hash_table_add(hosts, h);
    else g_free(h);
}

static void warm_bookmark(const char *uri, const char *title, void *d) { warm_add(d, uri); }

/* The search engine, the start page and the first bookmarks: the first things a visit
 * usually needs. Only the address lookup is done ahead; the engine has no call for opening
 * the connection itself without a page process, which would cost the memory this saves. */
static gboolean warm_connections(gpointer d) {
    if (!B.ctx || !cfg_bool("warm-start", TRUE)) return G_SOURCE_REMOVE;
    if (doh_uri) return G_SOURCE_REMOVE;    /* these lookups would go to the system's DNS, unencrypted */
    GHashTable *hosts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    char *engine = search_template();
    char *q = strchr(engine, '?');
    if (q) *q = 0;                      /* "%s" is not part of an address */
    warm_add(hosts, engine);
    g_free(engine);
    char *home = home_address();
    warm_add(hosts, home);
    g_free(home);
    each_bookmark(warm_bookmark, hosts);
    GHashTableIter it;
    gpointer host;
    g_hash_table_iter_init(&it, hosts);
    while (g_hash_table_iter_next(&it, &host, NULL))
        webkit_web_context_prefetch_dns(B.ctx, host);
    if (g_getenv("SPARROW_TEST_WARM")) {
        g_hash_table_iter_init(&it, hosts);
        while (g_hash_table_iter_next(&it, &host, NULL)) g_printerr("warm-up: %s\n", (char *)host);
    }
    g_hash_table_unref(hosts);
    return G_SOURCE_REMOVE;
}

/* ---------- 2. refresh the page cache while idle ---------- */

/* Cached files expire, so the "load common sites ahead" step of Optimize can repeat by
 * itself, a week apart, when nobody is using the computer. Off by default: it downloads. */
static gboolean cache_refresh_tick(gint64 now) {
    if (!cfg_bool("cache-refresh", FALSE) || OPT.phase != OPT_IDLE || OPT.window ||
        setup_active() || B.updating || opt_cache_problem()) return FALSE;
    static gint64 tried;
    if (tried && now - tried < env_seconds("SPARROW_RETRY_SECONDS", 3600)) return FALSE;
    gint64 last = state_time("cache-refreshed");
    int days = CLAMP(g_key_file_has_key(B.cfg, "browser", "cache-refresh-days", NULL)
                     ? g_key_file_get_integer(B.cfg, "browser", "cache-refresh-days", NULL) : 7, 1, 60);
    if (last && last <= now + 86400 && now - last < env_seconds("SPARROW_CACHE_AGE", days * 86400L)) return FALSE;
    if (!browser_idle()) return FALSE;
    long free_mb = g_getenv("SPARROW_FREE_MB") ? atol(g_getenv("SPARROW_FREE_MB"))
                                                : meminfo_mb("MemAvailable:");
    if (free_mb < 700) return FALSE;
    tried = now;
    /* Counts as done only when it finishes; if stopped early it comes round again in six hours. */
    state_set_time("cache-refreshed", now - days * 86400L + 6 * 3600);
    OPT.aborted = FALSE;
    g_printerr("sparrow: refreshing the page cache in the background\n");
    OPT.quiet = TRUE;
    OPT.loaded = 0;
    OPT.done_lists = OPT.done_cache = FALSE;
    OPT.phase = OPT_IDLE;
    opt_next_phase();
    return TRUE;
}

/* ---------- 3. read Sparrow's files into the system's cache at login ---------- */

#include <fcntl.h>
#include <sys/syscall.h>

static void preload_one(const char *path, gboolean evict) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0)
        posix_fadvise(fd, 0, 0, evict ? POSIX_FADV_DONTNEED : POSIX_FADV_WILLNEED);
    close(fd);
}

static void preload_dir(const char *dir, gboolean evict) {
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        char *p = g_build_filename(dir, n, NULL);
        preload_one(p, evict);
        g_free(p);
    }
    if (d) g_dir_close(d);
}

/* "sparrow --preload": asks the system to read the engine and toolkit libraries, the
 * engine's helper programs and Sparrow's own files into its file cache, at the lowest
 * priority, and exits. The system gives that memory back whenever a program needs it.
 * (--preload-evict does the opposite, for measuring a cold start.) */
static int preload_main(gboolean evict) {
    if (nice(19) < 0) { /* not important */ }
    syscall(SYS_ioprio_set, 1, 0, 3 << 13);                 /* the "idle" I/O class */
    char *maps = NULL, *engine_dir = NULL;
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    if (g_file_get_contents("/proc/self/maps", &maps, NULL, NULL)) {
        char **lines = g_strsplit(maps, "\n", -1);
        for (int i = 0; lines[i]; i++) {
            char *path = strchr(lines[i], '/');
            if (!path || g_hash_table_contains(seen, path)) continue;
            g_hash_table_add(seen, g_strdup(path));
            preload_one(path, evict);
            if (!engine_dir && strstr(path, "libwebkit2gtk-4.1.so")) {
                char *dir = g_path_get_dirname(path);
                engine_dir = g_build_filename(dir, "webkit2gtk-4.1", NULL);
                g_free(dir);
            }
        }
        g_strfreev(lines);
        g_free(maps);
    }
    if (engine_dir) preload_dir(engine_dir, evict);          /* the page and network programs */
    char *self = g_file_read_link("/proc/self/exe", NULL);
    if (self) {
        char *dir = g_path_get_dirname(self), *ext = g_build_filename(dir, "ext", NULL);
        preload_dir(ext, evict);
        g_free(ext);
        g_free(dir);
    }
    /* The prepared blocking rules are big (over 100 MB): worth it only with memory to spare. */
    if (total_ram_mb() >= 1536) {
        char *rules = g_build_filename(g_get_user_cache_dir(), "sparrow", "filters", NULL);
        preload_dir(rules, evict);
        g_free(rules);
    }
    g_free(self);
    g_free(engine_dir);
    g_hash_table_unref(seen);
    return 0;
}

static char *preload_autostart_path(void) {
    return g_build_filename(g_get_user_config_dir(), "autostart", "sparrow-preload.desktop", NULL);
}

/* A path as a quoted word of a desktop file's Exec= line: its own quoting, and then that of
 * any text in such a file. */
static char *exec_word(const char *path) {
    GString *s = g_string_new("\"");
    for (; *path; path++) {
        if (*path == '\\') g_string_append(s, "\\\\\\\\");
        else if (strchr("\"`$", *path)) g_string_append_printf(s, "\\\\%c", *path);
        else if (*path == '%') g_string_append(s, "%%");
        else g_string_append_c(s, *path);
    }
    return g_string_free(g_string_append_c(s, '"'), FALSE);
}

/* The standard autostart folder, which most desktops read. */
static void preload_apply(gboolean on) {
    char *path = preload_autostart_path();
    if (!on) {
        g_unlink(path);
    } else {
        char *dir = g_path_get_dirname(path);
        g_mkdir_with_parents(dir, 0700);
        char *self = exec_word(B.self);
        char *text = g_strdup_printf("[Desktop Entry]\nType=Application\nName=Sparrow file pre-read\n"
            "Comment=Reads Sparrow's files into memory at login so it starts faster\n"
            "Exec=%s --preload\nNoDisplay=true\nX-GNOME-Autostart-Delay=5\n", self);
        g_free(self);
        g_file_set_contents(path, text, -1, NULL);
        g_free(text);
        g_free(dir);
    }
    g_free(path);
}

static void on_preload_toggled(GtkToggleButton *b, gpointer d) {
    preload_apply(gtk_toggle_button_get_active(b));
}

/* ---------- 4. a spare page process ---------- */

/* A view nobody has navigated yet, with its page process already running. The next new
 * tab takes it, so its first page does not wait for a process to start; a new spare is made
 * a few seconds later. Off by default: it costs a page process of memory all the time. */
static WebKitWebView *spare_view;
static guint spare_timer;

static gboolean spare_make(gpointer d) {
    spare_timer = 0;
    if (spare_view || !B.win || !cfg_bool("spare-process", FALSE) || meminfo_mb("MemAvailable:") < 400)
        return G_SOURCE_REMOVE;
    spare_view = g_object_ref_sink(new_view_bare(B.ctx));
    /* A view starts its page process only when it has something to do. Running a trivial
     * script starts it without navigating, so the first real page leaves no blank page
     * behind in the history. */
    webkit_web_view_evaluate_javascript(spare_view, "0", -1, NULL, NULL, NULL, NULL, NULL);
    if (g_getenv("SPARROW_TEST_WARM")) g_printerr("spare page process made\n");
    return G_SOURCE_REMOVE;
}

static void spare_schedule(guint seconds) {
    if (!spare_timer && !spare_view) spare_timer = g_timeout_add_seconds(seconds, spare_make, NULL);
}

static WebKitWebView *spare_take(void) {
    WebKitWebView *v = spare_view;
    spare_view = NULL;
    if (v) spare_schedule(4);
    return v;
}

static void spare_drop(void) {
    if (spare_timer) g_source_remove(spare_timer);
    spare_timer = 0;
    if (spare_view) {
        gtk_widget_destroy(GTK_WIDGET(spare_view));
        g_object_unref(spare_view);
        spare_view = NULL;
    }
}

/* After the setting may have changed. */
static void spare_sync(void) {
    if (cfg_bool("spare-process", FALSE)) spare_schedule(5);
    else spare_drop();
}
