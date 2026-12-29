/* Takes the tracking parts out of addresses, using the rules of the CleanURLs
 * (ClearURLs) browser extension. The content blocker cannot do this: the engine
 * accepts "redirect" rules but never applies them.
 *
 * Used by sparrow.c (links opened, copied or typed) and images-ext.c (every
 * request a page makes). tools/make-filters.py writes the rules, one per line:
 *   P <address pattern>     starts a group; the lines below apply to matches
 *   X <pattern>             ...except for these addresses
 *   Q <name pattern>        a query parameter to remove
 *   W <pattern>             other text to remove from the address
 *   D <pattern>             a redirect link: group 1 is the real address */
#include <string.h>

typedef struct {
    GRegex *url;
    GPtrArray *text[4];         /* X Q W D: patterns as written */
    GPtrArray *re[4];           /* compiled when the group is first needed */
} CleanGroup;

enum { CL_EXCEPT, CL_PARAM, CL_RAW, CL_REDIRECT };

static GPtrArray *clean_groups;
static char **clean_off;        /* hosts left alone; "*": cleaning is off */

/* Enough for the commonest trackers when no rule file can be read. */
static const char clean_builtin[] =
    "P\t.*\nQ\tutm(?:_[a-z_]*)?\nQ\tfbclid\nQ\tgclid\nQ\tdclid\nQ\tmsclkid\n"
    "Q\tmc_(?:cid|eid)\nQ\tigshid\nQ\tyclid\nQ\t_hs(?:enc|mi)\nQ\tmkt_tok\n";

static GRegex *clean_compile(const char *pattern) {
    return g_regex_new(pattern, G_REGEX_CASELESS, 0, NULL);     /* NULL: skip it */
}

static void clean_group_free(gpointer p) {
    CleanGroup *g = p;
    g_regex_unref(g->url);
    for (int i = 0; i < 4; i++) {
        g_ptr_array_unref(g->text[i]);
        if (g->re[i]) g_ptr_array_unref(g->re[i]);
    }
    g_free(g);
}

static void clean_load(const char *rules) {
    if (clean_groups) g_ptr_array_unref(clean_groups);
    clean_groups = g_ptr_array_new_with_free_func(clean_group_free);
    char **line = g_strsplit(rules && *rules ? rules : clean_builtin, "\n", -1);
    CleanGroup *g = NULL;
    for (int i = 0; line[i]; i++) {
        if (!line[i][0] || line[i][1] != '\t' || !g_utf8_validate(line[i], -1, NULL)) continue;
        const char *value = line[i] + 2;
        if (line[i][0] == 'P') {
            GRegex *url = clean_compile(value);
            g = NULL;
            if (!url) continue;
            g = g_new0(CleanGroup, 1);
            g->url = url;
            for (int k = 0; k < 4; k++) g->text[k] = g_ptr_array_new_with_free_func(g_free);
            g_ptr_array_add(clean_groups, g);
        } else if (g) {
            const char *kind = strchr("XQWD", line[i][0]);
            if (kind) g_ptr_array_add(g->text[kind - "XQWD"], g_strdup(value));
        }
    }
    g_strfreev(line);
}

static GPtrArray *clean_res(CleanGroup *g, int kind) {
    if (!g->re[kind]) {
        g->re[kind] = g_ptr_array_new_with_free_func((GDestroyNotify)g_regex_unref);
        for (guint i = 0; i < g->text[kind]->len; i++) {
            const char *text = g->text[kind]->pdata[i];
            char *whole = kind == CL_PARAM ? g_strdup_printf("^(?:%s)$", text) : g_strdup(text);
            GRegex *re = clean_compile(whole);
            if (re) g_ptr_array_add(g->re[kind], re);
            g_free(whole);
        }
    }
    return g->re[kind];
}

static void clean_set_off(const char *hosts) {
    g_strfreev(clean_off);
    clean_off = g_strsplit(hosts ? hosts : "", "\n", -1);
}

/* The host of an address. GLib refuses a whole address for one odd escape such as "%zz" or
 * "%FF" anywhere in it, which the engine opens all the same: a listed site or an http one
 * then passed unchecked. So for web addresses GLib is given only "scheme://host:port". */
static char *clean_host(const char *uri) {
    char *host = NULL, *less = NULL;
    if (!uri) return NULL;
    if (g_ascii_strncasecmp(uri, "http://", 7) == 0 || g_ascii_strncasecmp(uri, "https://", 8) == 0) {
        const char *from = strstr(uri, "://") + 3, *end = from + strcspn(from, "/\\?#");
        for (const char *c = from; c < end; c++) if (*c == '@') from = c + 1;
        less = g_strdup_printf("http://%.*s/", (int)(end - from), from);
    }
    g_uri_split(less ? less : uri, G_URI_FLAGS_PARSE_RELAXED, NULL, NULL, &host, NULL,
                NULL, NULL, NULL, NULL);
    g_free(less);
    return host;
}

/* Whether the addresses of this page's site are to be left alone. */
static gboolean clean_skips(const char *uri) {
    if (!clean_off) return FALSE;
    if (g_strv_contains((const char *const *)clean_off, "*")) return TRUE;
    char *host = clean_host(uri);
    gboolean skip = host && *host && g_strv_contains((const char *const *)clean_off, host);
    g_free(host);
    return skip;
}

static gboolean clean_web(const char *uri) {
    return g_ascii_strncasecmp(uri, "http://", 7) == 0 ||
           g_ascii_strncasecmp(uri, "https://", 8) == 0;
}

static gboolean clean_applies(CleanGroup *g, const char *uri) {
    if (!g_regex_match(g->url, uri, 0, NULL)) return FALSE;
    GPtrArray *except = clean_res(g, CL_EXCEPT);
    for (guint i = 0; i < except->len; i++)
        if (g_regex_match(except->pdata[i], uri, 0, NULL)) return FALSE;
    return TRUE;
}

/* The kept parameters are copied byte for byte: nothing is re-encoded. */
static char *clean_query(const char *uri, GPtrArray *names) {
    size_t end = strcspn(uri, "#");
    const char *q = memchr(uri, '?', end);
    if (!q) return NULL;
    char *query = g_strndup(q + 1, uri + end - q - 1);
    char **param = g_strsplit(query, "&", -1);
    GString *kept = g_string_new(NULL);
    gboolean removed = FALSE, any = FALSE;
    for (int i = 0; param[i]; i++) {
        char *name = g_strndup(param[i], strcspn(param[i], "="));
        gboolean drop = FALSE;
        for (guint k = 0; *name && !drop && k < names->len; k++)
            drop = g_regex_match(names->pdata[k], name, 0, NULL);
        g_free(name);
        if (drop) { removed = TRUE; continue; }
        if (any) g_string_append_c(kept, '&');
        g_string_append(kept, param[i]);
        any = TRUE;
    }
    char *out = NULL;
    if (removed)
        out = g_strdup_printf("%.*s%s%s%s", (int)(q - uri), uri,
                              kept->len ? "?" : "", kept->str, uri + end);
    g_string_free(kept, TRUE);
    g_strfreev(param);
    g_free(query);
    return out;
}

/* The address without its tracking parts, or NULL if it has none. Never
 * changes the scheme or host. */
static char *clean_strip(const char *uri) {
    /* Most requests have nothing a rule could remove: skip them quickly. */
    if (!clean_groups || !clean_web(uri) || !(strchr(uri, '?') || strstr(uri, "ref=")))
        return NULL;
    if (!g_utf8_validate(uri, -1, NULL)) return NULL;
    char *now = g_strdup(uri);
    for (guint i = 0; i < clean_groups->len; i++) {
        CleanGroup *g = clean_groups->pdata[i];
        if (!clean_applies(g, now)) continue;
        GPtrArray *raw = clean_res(g, CL_RAW);
        for (guint k = 0; k < raw->len; k++) {
            char *less = g_regex_replace_literal(raw->pdata[k], now, -1, 0, "", 0, NULL);
            if (less) { g_free(now); now = less; }
        }
        char *less = clean_query(now, clean_res(g, CL_PARAM));
        if (less) { g_free(now); now = less; }
    }
    size_t origin = strstr(uri, "://") - uri + 3;
    origin += strcspn(uri + origin, "/?#");
    if (strcmp(now, uri) == 0 || strncmp(now, uri, origin) != 0 ||
        (now[origin] && !strchr("/?#", now[origin]))) {
        g_free(now);
        return NULL;
    }
    return now;
}

/* For a redirect link, the address it leads to. Only web addresses. The caller
 * must load the result as a new page, so that it is checked like any other. */
static G_GNUC_UNUSED char *clean_unwrap(const char *uri) {
    if (!clean_groups || !clean_web(uri) || !g_utf8_validate(uri, -1, NULL)) return NULL;
    for (guint i = 0; i < clean_groups->len; i++) {
        CleanGroup *g = clean_groups->pdata[i];
        if (!g->text[CL_REDIRECT]->len || !clean_applies(g, uri)) continue;
        GPtrArray *re = clean_res(g, CL_REDIRECT);
        for (guint k = 0; k < re->len; k++) {
            GMatchInfo *m = NULL;
            char *raw = g_regex_match(re->pdata[k], uri, 0, &m) ? g_match_info_fetch(m, 1) : NULL;
            g_match_info_free(m);
            char *to = raw && *raw ? g_uri_unescape_string(raw, NULL) : NULL;
            g_free(raw);
            if (!to) continue;
            gboolean ok = g_utf8_validate(to, -1, NULL);
            for (const char *c = to; ok && *c; c++) ok = (unsigned char)*c > 32 && *c != 127;
            if (ok && !clean_web(to)) {
                /* "example.com/page" without a scheme, and nothing else */
                ok = g_regex_match_simple("^[a-z0-9-]+(\\.[a-z0-9-]+)+(/|$)", to,
                                          G_REGEX_CASELESS, 0);
                if (ok) {
                    char *full = g_strconcat("https://", to, NULL);
                    g_free(to);
                    to = full;
                }
            }
            if (ok) return to;
            g_free(to);
        }
    }
    return NULL;
}
