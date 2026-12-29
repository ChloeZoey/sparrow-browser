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

/* One line of the rules. "need" is a piece of plain text, in lower case, that every match
 * contains (NULL: unknown). Looking for it first rules out nearly every pattern for an
 * address without running it, or even compiling it. */
typedef struct {
    const char *text, *need;    /* the pattern as written */
    GRegex *re;                 /* compiled when first needed; NULL then too if it is faulty */
    char kind;                  /* P X Q W D, as above */
    gboolean tried;
} CleanRule;

static CleanRule *clean_rules;
static guint clean_count;
static GStringChunk *clean_chunk;       /* the texts */
static char **clean_off;        /* hosts left alone; "*": cleaning is off */

/* Enough for the commonest trackers when no rule file can be read. */
static const char clean_builtin[] =
    "P\t.*\nQ\tutm(?:_[a-z_]*)?\nQ\tfbclid\nQ\tgclid\nQ\tdclid\nQ\tmsclkid\n"
    "Q\tmc_(?:cid|eid)\nQ\tigshid\nQ\tyclid\nQ\t_hs(?:enc|mi)\nQ\tmkt_tok\n";

/* Past the bracket at p, "[...]" or "(...)", or NULL if it holds anything unusual. */
static const char *clean_skip_class(const char *p) {
    if (*++p == '^') p++;
    if (*p == ']') p++;
    for (; *p && *p != ']'; p++) {
        if (*p == '[') return NULL;                     /* [:alpha:] */
        if (*p == '\\' && (!*++p || strchr("QEc", *p))) return NULL;
    }
    return *p ? p + 1 : NULL;
}

static const char *clean_skip_group(const char *p) {
    int depth = 0;
    while (p && *p) {
        if (*p == '(') {
            if (p[1] == '*' || (p[1] == '?' && (!p[2] || !strchr(":=!<", p[2])))) return NULL;
            depth++;
        }
        if (*p == ')' && --depth == 0) return p + 1;
        if (*p == '\\') {
            if (!p[1] || strchr("QEc", p[1])) return NULL;
            p += 2;
        } else if (*p == '[') p = clean_skip_class(p);
        else p++;
    }
    return NULL;
}

/* The longest plain text every match of a pattern must contain, or NULL. Only what is
 * outside brackets counts, and anything not understood means NULL: the pattern is then
 * simply always run. */
static char *clean_need(const char *p) {
    GString *run = g_string_new(NULL), *best = g_string_new(NULL);
    gboolean ok = TRUE;
    while (ok) {
        char c = *p;
        gboolean plain = FALSE;
        if (c == '\\') {
            c = p[1];
            if (!c || (g_ascii_isalnum(c) && !strchr("dDwWsSbB", c))) ok = FALSE;
            else { plain = !g_ascii_isalnum(c); p += 2; }
        } else if (c == '[' || c == '(') {
            p = c == '[' ? clean_skip_class(p) : clean_skip_group(p);
            ok = p != NULL;
        } else if (c == '|' || c == ')' || (guchar)c >= 128) {
            ok = FALSE;
        } else if (c == '?' || c == '*' || c == '{') {          /* the last character may be absent */
            if (run->len) g_string_truncate(run, run->len - 1);
            if (c == '{') {
                p += 1 + strspn(p + 1, "0123456789,");
                ok = *p == '}';
            }
            if (ok) p++;
        } else if (c) {
            plain = !strchr(".^$+", c);
            p++;
        }
        if (ok && plain) {
            g_string_append_c(run, g_ascii_tolower(c));
        } else {
            if (run->len > MAX(best->len, 1) && !strstr("https://www.", run->str))
                g_string_assign(best, run->str);
            g_string_truncate(run, 0);
            if (!c) break;
        }
    }
    g_string_free(run, TRUE);
    char *need = g_string_free(best, FALSE);
    if (!ok || !*need) g_clear_pointer(&need, g_free);
    return need;
}

static void clean_load(const char *rules) {
    for (guint i = 0; i < clean_count; i++) if (clean_rules[i].re) g_regex_unref(clean_rules[i].re);
    if (clean_chunk) g_string_chunk_free(clean_chunk);
    g_free(clean_rules);
    clean_chunk = g_string_chunk_new(4000);
    GArray *all = g_array_new(FALSE, FALSE, sizeof(CleanRule));
    for (const char *line = rules && *rules ? rules : clean_builtin, *next; *line; line = next) {
        size_t n = strcspn(line, "\n");
        next = line + n + (line[n] == '\n');
        if (n < 2 || line[1] != '\t' || !strchr("PXQWD", line[0]) || !g_utf8_validate(line, n, NULL))
            continue;
        CleanRule r = { .kind = line[0] };
        r.text = g_string_chunk_insert_len(clean_chunk, line + 2, n - 2);
        char *need = clean_need(r.text);
        if (need) r.need = g_string_chunk_insert(clean_chunk, need);
        g_free(need);
        g_array_append_val(all, r);
    }
    clean_count = all->len;
    clean_rules = (CleanRule *)g_array_free(all, FALSE);
}

/* A lower-case copy to look for "need" in; NULL if the text is not plain ASCII (a pattern's
 * "k" also matches the Kelvin sign), and then every pattern is run. */
static char *clean_lower(const char *s) {
    return g_str_is_ascii(s) ? g_ascii_strdown(s, -1) : NULL;
}

static gboolean clean_match(CleanRule *r, const char *s, const char *lower, GMatchInfo **m) {
    if (lower && r->need && !strstr(lower, r->need)) return FALSE;
    if (!r->tried) {
        char *whole = r->kind == 'Q' ? g_strdup_printf("^(?:%s)$", r->text) : NULL;
        r->re = g_regex_new(whole ? whole : r->text, G_REGEX_CASELESS, 0, NULL);
        r->tried = TRUE;
        g_free(whole);
    }
    return r->re && g_regex_match(r->re, s, 0, m);
}

/* The rules from i on that belong to the group starting there. */
static guint clean_group_end(guint i) {
    while (++i < clean_count && clean_rules[i].kind != 'P') ;
    return i;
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

static gboolean clean_applies(guint from, guint end, const char *uri, const char *lower) {
    if (clean_rules[from].kind != 'P' || !clean_match(&clean_rules[from], uri, lower, NULL)) return FALSE;
    for (guint i = from + 1; i < end; i++)
        if (clean_rules[i].kind == 'X' && clean_match(&clean_rules[i], uri, lower, NULL)) return FALSE;
    return TRUE;
}

/* The kept parameters are copied byte for byte: nothing is re-encoded. */
static char *clean_query(const char *uri, guint from, guint end_rule) {
    size_t end = strcspn(uri, "#");
    const char *q = memchr(uri, '?', end);
    if (!q) return NULL;
    char *query = g_strndup(q + 1, uri + end - q - 1);
    char **param = g_strsplit(query, "&", -1);
    GString *kept = g_string_new(NULL);
    gboolean removed = FALSE, any = FALSE;
    for (int i = 0; param[i]; i++) {
        char *name = g_strndup(param[i], strcspn(param[i], "="));
        char *lower = clean_lower(name);
        gboolean drop = FALSE;
        for (guint k = from; *name && !drop && k < end_rule; k++)
            drop = clean_rules[k].kind == 'Q' && clean_match(&clean_rules[k], name, lower, NULL);
        g_free(lower);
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
    if (!clean_rules || !clean_web(uri) || !(strchr(uri, '?') || strstr(uri, "ref=")))
        return NULL;
    if (!g_utf8_validate(uri, -1, NULL)) return NULL;
    char *now = g_strdup(uri), *lower = clean_lower(now);
    for (guint i = 0, end; i < clean_count; i = end) {
        end = clean_group_end(i);
        if (!clean_applies(i, end, now, lower)) continue;
        for (guint k = i; k < end; k++) {
            if (clean_rules[k].kind != 'W' || !clean_match(&clean_rules[k], now, lower, NULL)) continue;
            char *less = g_regex_replace_literal(clean_rules[k].re, now, -1, 0, "", 0, NULL);
            if (less) {
                g_free(now);
                g_free(lower);
                now = less;
                lower = clean_lower(now);
            }
        }
        char *less = clean_query(now, i, end);
        if (less) {
            g_free(now);
            g_free(lower);
            now = less;
            lower = clean_lower(now);
        }
    }
    g_free(lower);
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
    if (!clean_rules || !clean_web(uri) || !g_utf8_validate(uri, -1, NULL)) return NULL;
    char *lower = clean_lower(uri), *found = NULL;
    for (guint i = 0, end; i < clean_count && !found; i = end) {
        end = clean_group_end(i);
        guint k = i;
        while (k < end && clean_rules[k].kind != 'D') k++;
        if (k == end || !clean_applies(i, end, uri, lower)) continue;
        for (; k < end && !found; k++) {
            if (clean_rules[k].kind != 'D') continue;
            GMatchInfo *m = NULL;
            char *raw = clean_match(&clean_rules[k], uri, lower, &m) ? g_match_info_fetch(m, 1) : NULL;
            if (m) g_match_info_free(m);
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
            if (ok) found = to;
            else g_free(to);
        }
    }
    g_free(lower);
    return found;
}
