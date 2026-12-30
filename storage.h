/* What each web site has stored on this computer: page cache and site data, as the
 * engine counts it. Used by the site window and the performance window. Included by
 * sparrow.c. */

#include <sys/stat.h>

#define STORE_CACHE (WEBKIT_WEBSITE_DATA_DISK_CACHE | WEBKIT_WEBSITE_DATA_MEMORY_CACHE | \
                     WEBKIT_WEBSITE_DATA_OFFLINE_APPLICATION_CACHE)
#define STORE_DATA  (WEBKIT_WEBSITE_DATA_LOCAL_STORAGE | WEBKIT_WEBSITE_DATA_INDEXEDDB_DATABASES | \
                     WEBKIT_WEBSITE_DATA_WEBSQL_DATABASES | WEBKIT_WEBSITE_DATA_DOM_CACHE | \
                     WEBKIT_WEBSITE_DATA_SERVICE_WORKER_REGISTRATIONS)

typedef struct { char *name; guint64 cache, data; WebKitWebsiteData *raw; } SiteStore;

static struct {
    GPtrArray *sites;           /* SiteStore, from the last look */
    guint64 cache_total, data_total;
    gboolean busy;
} Store;

static void site_store_free(gpointer p) {
    SiteStore *s = p;
    g_free(s->name);
    if (s->raw) webkit_website_data_unref(s->raw);
    g_free(s);
}

typedef struct { void (*done)(gpointer); gpointer arg; } StoreAsk;

static void store_fetched(GObject *o, GAsyncResult *r, gpointer d) {
    StoreAsk *ask = d;
    GList *list = webkit_website_data_manager_fetch_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, NULL);
    if (Store.sites) g_ptr_array_unref(Store.sites);
    Store.sites = g_ptr_array_new_with_free_func(site_store_free);
    Store.cache_total = Store.data_total = 0;
    for (GList *l = list; l; l = l->next) {
        WebKitWebsiteData *w = l->data;
        SiteStore *s = g_new0(SiteStore, 1);
        s->name = g_strdup(webkit_website_data_get_name(w));
        s->cache = webkit_website_data_get_size(w, STORE_CACHE);
        s->data = webkit_website_data_get_size(w, STORE_DATA);
        s->raw = webkit_website_data_ref(w);
        Store.cache_total += s->cache;
        Store.data_total += s->data;
        g_ptr_array_add(Store.sites, s);
    }
    g_list_free_full(list, (GDestroyNotify)webkit_website_data_unref);
    Store.busy = FALSE;
    if (ask->done) ask->done(ask->arg);
    g_free(ask);
}

static void store_start(StoreAsk *ask);

static gboolean store_again(gpointer ask) {
    store_start(ask);
    return G_SOURCE_REMOVE;
}

/* One look at a time; a second request waits for its turn. */
static void store_start(StoreAsk *ask) {
    if (!B.ctx) {
        if (ask->done) ask->done(ask->arg);         /* so whoever waits can let go */
        g_free(ask);
        return;
    }
    if (Store.busy) {
        g_timeout_add(300, store_again, ask);
        return;
    }
    Store.busy = TRUE;
    webkit_website_data_manager_fetch(webkit_web_context_get_website_data_manager(B.ctx),
        STORE_CACHE | STORE_DATA, NULL, store_fetched, ask);
}

/* Looks again at what is stored; done(arg) is called when the numbers are in. */
static void store_refresh(void (*done)(gpointer), gpointer arg) {
    StoreAsk *ask = g_new0(StoreAsk, 1);
    ask->done = done;
    ask->arg = arg;
    store_start(ask);
}

/* "en.wikipedia.org" belongs to the entry "wikipedia.org" and the other way round. */
static gboolean store_matches(const char *entry, const char *host) {
    if (!entry || !host || !*entry || !*host) return FALSE;
    if (g_str_equal(entry, host)) return TRUE;
    char *dot_entry = g_strconcat(".", entry, NULL), *dot_host = g_strconcat(".", host, NULL);
    gboolean yes = g_str_has_suffix(host, dot_entry) || g_str_has_suffix(entry, dot_host);
    g_free(dot_entry);
    g_free(dot_host);
    return yes;
}

static void store_for(const char *host, guint64 *cache, guint64 *data) {
    *cache = *data = 0;
    for (guint i = 0; Store.sites && i < Store.sites->len; i++) {
        SiteStore *s = Store.sites->pdata[i];
        if (store_matches(s->name, host)) {
            *cache += s->cache;
            *data += s->data;
        }
    }
}

static GList *store_entries_of(const char *host) {
    GList *out = NULL;
    for (guint i = 0; Store.sites && i < Store.sites->len; i++) {
        SiteStore *s = Store.sites->pdata[i];
        if (store_matches(s->name, host)) out = g_list_prepend(out, s->raw);
    }
    return out;
}

static gboolean page_cache_on(void) {
    char *level = cfg_str("page-cache", "small");
    gboolean on = cfg_bool("low-bandwidth", FALSE) || !g_str_equal(level, "off");   /* see set_cache_model() */
    g_free(level);
    return on;
}

/* ---------- everything Sparrow keeps on disk ---------- */

/* Bytes in a folder, links not followed; stops after a lot of entries. */
static guint64 folder_bytes(const char *path, int *budget) {
    GStatBuf st;
    if (g_lstat(path, &st) != 0) return 0;
    if (!S_ISDIR(st.st_mode)) return (guint64)st.st_size;
    guint64 total = 0;
    GDir *d = g_dir_open(path, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d)) && (*budget)-- > 0) {
        char *p = g_build_filename(path, n, NULL);
        total += folder_bytes(p, budget);
        g_free(p);
    }
    if (d) g_dir_close(d);
    return total;
}

enum { SC_COOKIES, SC_SITES, SC_CACHE, SC_ICONS, SC_RULES, SC_LISTS, SC_DANGER, SC_VIDEO,
       SC_TESTS, SC_MINE, SC_OTHER, SC_N };

static const char *const storage_names[SC_N] = {
    "Cookies", "Saved by sites (local storage, databases, tracking records)",
    "Page cache and other temporary files", "Site icons", "Compiled block rules",
    "Block lists", "Dangerous-site lists", "Video helper (yt-dlp)", "Computer test results",
    "Your bookmarks, tabs and settings", "Other" };

static int storage_category(const char *folder, const char *name) {
    gboolean data = g_str_equal(folder, "data"), cache = g_str_equal(folder, "cache");
    if (g_str_equal(folder, "config")) return SC_MINE;
    if (g_str_has_prefix(name, "cookies.sqlite")) return SC_COOKIES;
    if (cache) {
        if (g_str_equal(name, "filters")) return SC_RULES;
        if (g_str_equal(name, "favicons") || g_str_equal(name, "tab-icons")) return SC_ICONS;
        return SC_CACHE;
    }
    if (data) {
        static const char *const sites[] = { "localstorage", "databases", "storage",
            "serviceworkers", "itp", "mediakeys", "indexeddb", NULL };
        for (int i = 0; sites[i]; i++) if (g_str_equal(name, sites[i])) return SC_SITES;
        if (g_str_equal(name, "filters")) return SC_LISTS;
        if (g_str_equal(name, "security")) return SC_DANGER;
        if (g_str_equal(name, "yt-dlp")) return SC_VIDEO;
        if (g_str_equal(name, "benchmarks")) return SC_TESTS;
        if (g_str_equal(name, "bookmarks") || g_str_equal(name, "session") ||
            g_str_equal(name, "setup.ini") || g_str_equal(name, "reset-requested")) return SC_MINE;
    }
    return SC_OTHER;
}

/* Fills the table: one pass over Sparrow's three folders. */
static void storage_measure(guint64 out[SC_N], guint64 *total) {
    const struct { const char *label, *path; } roots[] = {
        { "data", B.datadir }, { "cache", B.cachedir }, { "config", B.confdir } };
    memset(out, 0, SC_N * sizeof out[0]);
    *total = 0;
    int budget = 200000;
    for (guint r = 0; r < G_N_ELEMENTS(roots); r++) {
        GDir *d = g_dir_open(roots[r].path, 0, NULL);
        const char *n;
        while (d && (n = g_dir_read_name(d))) {
            char *p = g_build_filename(roots[r].path, n, NULL);
            guint64 bytes = folder_bytes(p, &budget);
            out[storage_category(roots[r].label, n)] += bytes;
            *total += bytes;
            g_free(p);
        }
        if (d) g_dir_close(d);
    }
}

static void storage_section(GtkWidget *box) {
    section(box, "What Sparrow keeps on this computer", "disk space storage size usage");
    guint64 size[SC_N], total;
    storage_measure(size, &total);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    gtk_widget_set_margin_start(grid, 28);
    int order[SC_N], row = 0;
    for (int i = 0; i < SC_N; i++) order[i] = i;
    for (int i = 0; i < SC_N; i++)                  /* biggest first */
        for (int j = i + 1; j < SC_N; j++)
            if (size[order[j]] > size[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int i = 0; i < SC_N; i++) {
        int c = order[i];
        if (!size[c]) continue;
        char *s = g_format_size(size[c]);
        GtkWidget *l = gtk_label_new(storage_names[c]), *v = gtk_label_new(s);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_xalign(GTK_LABEL(v), 1);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), v, 1, row, 1, 1);
        row++;
        g_free(s);
    }
    char *t = g_format_size(total);
    GtkWidget *l = gtk_label_new(NULL), *v = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), "<b>In all</b>");
    char *m = g_markup_printf_escaped("<b>%s</b>", t);
    gtk_label_set_markup(GTK_LABEL(v), m);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_xalign(GTK_LABEL(v), 1);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), v, 1, row, 1, 1);
    g_free(m);
    g_free(t);
    add(box, grid);
    add(box, note("Downloaded files are in your Downloads folder and are not counted. "
                  "\"Clear browsing data\" empties cookies, the cache and what sites saved; "
                  "the rest is needed by Sparrow itself. Per site, see its settings window."));
}
