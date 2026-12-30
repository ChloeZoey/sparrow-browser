/* Feeds random and hostile text to the functions of Sparrow that take text from outside, called
 * directly. Includes the whole program with its main() renamed. See fuzz.sh, which builds and
 * runs it (in a cage: these functions read and write the profile!).
 *
 *   fuzz TARGET SECONDS SEED OUT      random inputs for a while
 *   fuzz TARGET one FILE...           these inputs only
 *   fuzz TARGET big                   1 MB inputs: how the time grows with the size
 *   fuzz address show FILE            what each line typed in the address bar opens
 *   fuzz compile FILE...              whether the engine takes these block rules (see fuzz.py)
 *   fuzz list                         the targets
 *
 * What counts as a fault: memory errors (the address sanitizer), undefined behaviour, critical
 * messages of GLib and GTK, an input that takes long, and broken promises ("FAIL name: ...").
 * The first inputs of each kind are kept in OUT. Built with -fsanitize-coverage=trace-pc, inputs
 * that reach new code are kept and changed further. */
#include <webkit2/webkit2.h>
#include <libsoup/soup.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <setjmp.h>

#define NOCOV __attribute__((no_sanitize_coverage))
#define OWN NOCOV __attribute__((unused)) static

/* ---------- what Sparrow shows is looked at on its way ---------- */

static void fz_shown(const char *where, const char *s);
static void fz_markup(const char *s);
static void fz_html(const char *html);
static WebKitURIRequest *fz_dl_request;
static char *fz_dl_dest;
static const char *fz_page_asked, *fz_page_from;
static char *fz_page_html;

OWN void fz_label_text(GtkLabel *l, const char *s) { fz_shown("label", s); if (l) (gtk_label_set_text)(l, s); }
OWN void fz_label_markup(GtkLabel *l, const char *s) { fz_markup(s); if (l) (gtk_label_set_markup)(l, s); }
OWN void fz_entry_text(GtkEntry *e, const char *s) { fz_shown("entry", s); if (e) (gtk_entry_set_text)(e, s); }
OWN void fz_title(GtkWindow *w, const char *s) { fz_shown("window title", s); if (w) (gtk_window_set_title)(w, s); }
OWN void fz_tooltip(GtkWidget *w, const char *s) { if (s) fz_shown("tooltip", s); if (w) (gtk_widget_set_tooltip_text)(w, s); }
OWN void fz_finish(gpointer req, GInputStream *in, gint64 n, const char *type) {
    g_free(fz_page_html);
    fz_page_html = g_malloc0(n + 1);
    g_input_stream_read_all(in, fz_page_html, n, NULL, NULL, NULL);
}
OWN void fz_alternate(gpointer view, const char *html, const char *uri, const char *base) {
    fz_html(html);
    fz_shown("page address", uri);
}
#define gtk_label_set_text(l, s) fz_label_text(l, s)
#define gtk_label_set_markup(l, s) fz_label_markup(l, s)
#define gtk_entry_set_text(e, s) fz_entry_text(e, s)
#define gtk_window_set_title(w, s) fz_title(w, s)
#define gtk_widget_set_tooltip_text(w, s) fz_tooltip(w, s)
#define webkit_uri_scheme_request_get_web_view(r) ((WebKitWebView *)(r))
#define webkit_uri_scheme_request_get_uri(r) fz_page_asked
#define webkit_uri_scheme_request_finish(r, in, n, type) fz_finish(r, in, n, type)
#define webkit_uri_scheme_request_finish_error(r, e) ((void)(r))
#define webkit_web_view_load_alternate_html(v, h, u, b) fz_alternate(v, h, u, b)
#define webkit_download_set_destination(d, u) (g_free(fz_dl_dest), fz_dl_dest = g_strdup(u))
#define webkit_download_get_request(d) (fz_dl_request)

#define main sparrow_main
#include "../../sparrow.c"
#undef main
#undef gtk_label_set_text
#undef gtk_label_set_markup

/* ---------- the driver ---------- */

typedef const guint8 u8;
static const char *target_name, *outdir;
static gboolean big_mode;               /* only the program's own work is wanted then, no checks */
static guint64 rng;
static guint64 execs;
static u8 *now_data;
static size_t now_len;
static guchar cov[1 << 16], seen_cov[1 << 16];
static guint64 cov_new, cov_total;
static __thread guint64 cov_prev;

NOCOV void __sanitizer_cov_trace_pc(void) {
    guint64 pc = (guint64)__builtin_return_address(0);
    pc = (pc >> 1) * G_GUINT64_CONSTANT(0x9E3779B97F4A7C15) >> 48;
    cov[(pc ^ cov_prev) & 0xffff] = 1;
    cov_prev = pc >> 1;
}

OWN guint64 rnd(void) {
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return rng * G_GUINT64_CONSTANT(0x2545F4914F6CDD1D) >> 16;
}
OWN guint below(guint n) { return n ? rnd() % n : 0; }

OWN char *readable(const void *data, size_t n) {
    GString *s = g_string_new("\"");
    const guchar *p = data;
    for (size_t i = 0; i < n && i < 300; i++) {
        if (p[i] == '"' || p[i] == '\\') g_string_append_printf(s, "\\%c", p[i]);
        else if (p[i] >= 32 && p[i] < 127) g_string_append_c(s, p[i]);
        else g_string_append_printf(s, "\\x%02x", p[i]);
    }
    g_string_append(s, n > 300 ? "\"..." : "\"");
    return g_string_free(s, FALSE);
}

static GHashTable *fails;               /* name -> count */

OWN void keep_input(const char *name, int k) {
    if (!outdir) return;
    char *clean = g_strcanon(g_strndup(name, 60), G_CSET_A_2_Z G_CSET_a_2_z G_CSET_DIGITS "-", '_');
    char *f = g_strdup_printf("%s/%s.%s.%d.input", outdir, target_name, clean, k);
    int fd = open(f, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) { if (write(fd, now_data, now_len) < 0) { } close(fd); }
    g_free(f);
    g_free(clean);
}

OWN void fail(const char *name, const char *format, ...) G_GNUC_PRINTF(2, 3);
OWN void fail(const char *name, const char *format, ...) {
    if (big_mode) return;
    int n = GPOINTER_TO_INT(g_hash_table_lookup(fails, name)) + 1;
    g_hash_table_replace(fails, g_strdup(name), GINT_TO_POINTER(n));
    if (n > 6) return;
    va_list args;
    va_start(args, format);
    char *what = g_strdup_vprintf(format, args);
    va_end(args);
    static GHashTable *told;                            /* the same words once */
    if (!told) told = g_hash_table_new(g_str_hash, g_str_equal);
    char *both = g_strconcat(name, what, NULL);
    if (!g_hash_table_add(told, both)) {
        g_hash_table_replace(fails, g_strdup(name), GINT_TO_POINTER(n - 1));
        g_free(what);
        return;
    }
    char *in = readable(now_data, now_len);
    printf("FAIL %s: %s\n     input %s\n", name, what, in);
    fflush(stdout);
    keep_input(name, n);
    g_free(in);
    g_free(what);
}

/* the sanitizer calls these when it has something to say */
NOCOV void __asan_on_error(void);
NOCOV void __asan_on_error(void) {
    static int n;
    if (n++ < 10) keep_input("asan", n);
}
NOCOV void __ubsan_on_report(void);
NOCOV void __ubsan_on_report(void) {
    static int n;
    if (n++ < 10) keep_input("ubsan", n);
}

OWN GLogWriterOutput on_log(GLogLevelFlags level, const GLogField *f, gsize n, gpointer d) {
    static gboolean inside;
    if (inside || !(level & (G_LOG_LEVEL_CRITICAL | G_LOG_LEVEL_WARNING | G_LOG_LEVEL_ERROR))) return G_LOG_WRITER_HANDLED;
    inside = TRUE;
    const char *msg = "?", *domain = "";
    for (gsize i = 0; i < n; i++) {
        if (g_str_equal(f[i].key, "MESSAGE")) msg = f[i].value;
        if (g_str_equal(f[i].key, "GLIB_DOMAIN")) domain = f[i].value;
    }
    char *kind = g_strdup_printf("%s %s: %.70s", level & G_LOG_LEVEL_WARNING ? "warning" : "critical", domain, msg);
    for (char *c = kind; *c; c++) if (g_ascii_isdigit(*c)) *c = '#';
    char *valid = g_utf8_make_valid(kind, -1);
    if (!strstr(msg, "dconf") && !strstr(msg, "session bus")) fail(valid, "%.200s", msg);
    g_free(valid);
    g_free(kind);
    inside = FALSE;
    return G_LOG_WRITER_HANDLED;
}

OWN void too_slow(int sig) {
    keep_input("hang", 1);
    static const char t[] = "FAIL hang: one input took longer than the limit\n";
    if (write(1, t, sizeof t - 1) < 0) { }
    abort();
}

OWN double cpu_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---------- checks ---------- */

static void fz_shown(const char *where, const char *s) {
    if (big_mode || !s) return;
    if (!g_utf8_validate(s, -1, NULL)) {
        char *r = readable(s, strlen(s)), *k = g_strconcat("not UTF-8 in ", where, NULL);
        fail(k, "%s", r);
        g_free(r);
        g_free(k);
    }
}

static void fz_markup(const char *s) {
    if (big_mode) return;
    GError *e = NULL;
    fz_shown("markup", s);
    if (!pango_parse_markup(s, -1, 0, NULL, NULL, NULL, &e)) fail("markup refused", "%s in %s", e->message, s);
    g_clear_error(&e);
}

/* The dictionary has elements called zz9 and attributes called yy8: they must never appear as
 * such in a page Sparrow makes. The page is taken apart as a browser does it. */
static void fz_html(const char *html) {
    if (big_mode) return;
    fz_shown("page", html);
    static const char *const tags[] = { "!doctype", "meta", "title", "style", "h1", "h2", "h3", "h4", "p", "a", "ul", "li",
        "br", "small", "b", "i", "table", "tr", "td", "th", "code", "svg", "g", "path", "circle", "ellipse", "polygon", "rect",
        "details", "summary", "defs", "lineargradient", "radialgradient", "stop", "use", "line", "polyline", NULL };
    const char *p = html;
    int depth_a = 0;
    while ((p = strchr(p, '<'))) {
        const char *start = p++;
        gboolean end = *p == '/';
        if (end) p++;
        if (!g_ascii_isalpha(*p) && *p != '!') continue;        /* text for a browser */
        size_t n = strcspn(p, " \t\r\n\f/>");
        char *name = g_ascii_strdown(p, n);
        p += n;
        if (!g_strv_contains(tags, name)) fail("html element", "<%s> at %.80s", name, start);
        if (g_str_equal(name, "a")) depth_a += end ? -1 : 1;
        for (;;) {
            p += strspn(p, " \t\r\n\f/");
            if (!*p) { fail("html unfinished tag", "%.80s", start); g_free(name); return; }
            if (*p == '>') break;
            size_t k = strcspn(p, " \t\r\n\f=>/");
            if (!k) k = 1;
            char *attr = g_ascii_strdown(p, k);
            p += k;
            p += strspn(p, " \t\r\n\f");
            char *value = NULL;
            if (*p == '=') {
                p++;
                p += strspn(p, " \t\r\n\f");
                if (*p == '"' || *p == '\'') {
                    const char *q = strchr(p + 1, *p);
                    if (!q) { fail("html open quote", "%.80s", start); g_free(attr); g_free(name); return; }
                    value = g_strndup(p + 1, q - p - 1);
                    p = q + 1;
                } else {
                    size_t v = strcspn(p, " \t\r\n\f>");
                    value = g_strndup(p, v);
                    p += v;
                }
            }
            if (g_str_has_prefix(attr, "on") || g_str_has_prefix(attr, "yy8") || strpbrk(attr, "\"'<"))
                fail("html attribute", "%s=%s at %.80s", attr, value ? value : "", start);
            if (g_str_equal(attr, "href") && value && !g_ascii_strncasecmp(value, "javascript:", 11))
                fail("html script address", "%.80s", start);
            g_free(value);
            g_free(attr);
        }
        if (!end && (g_str_equal(name, "style") || g_str_equal(name, "title"))) {
            char *close = g_strdup_printf("</%s>", name), *q = strstr(p, close);
            if (!q) { fail("html unfinished element", "%.80s", start); g_free(close); g_free(name); return; }
            p = q;
            g_free(close);
        }
        g_free(name);
    }
    if (depth_a) fail("html links not closed", "%d", depth_a);
}

/* What the engine makes of an address, and the host it would connect to (NULL: none). */
OWN char *engine_uri(const char *s) {
    WebKitURIRequest *r = webkit_uri_request_new(s);
    char *u = g_strdup(webkit_uri_request_get_uri(r));
    g_object_unref(r);
    return u;
}
OWN char *engine_host(const char *s) {
    WebKitSecurityOrigin *o = webkit_security_origin_new_for_uri(s);
    char *h = g_strdup(webkit_security_origin_get_host(o));
    webkit_security_origin_unref(o);
    if (h && *h == '[') {                               /* GLib gives an IPv6 address bare */
        size_t n = strlen(h);
        memmove(h, h + 1, n);
        if (n >= 2 && h[n - 2] == ']') h[n - 2] = 0;
    }
    if (h && !*h) g_clear_pointer(&h, g_free);
    return h;
}

OWN void write_file(const char *dir, const char *name, u8 *d, size_t n) {
    char *p = g_build_filename(dir, name, NULL);
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || write(fd, d, n) != (gssize)n) { printf("cannot write %s\n", p); exit(3); }
    close(fd);
    g_free(p);
}

OWN char *zero(u8 *d, size_t n) { return g_strndup((const char *)d, n); }    /* up to a NUL */

/* ---------- addresses ---------- */

static const char *const listed[] = { "evil.example", "bad.test", "192.168.7.9", "xn--fsqu00a.xn--0zwm56d", "::7", NULL };

OWN gboolean under(const char *host, const char *name) {
    if (g_str_equal(host, name)) return TRUE;
    size_t h = strlen(host), n = strlen(name);
    return h > n && host[h - n - 1] == '.' && g_str_equal(host + h - n, name);
}

OWN void check_uri(const char *uri) {                   /* as the engine gives it */
    if (!is_web(uri)) return;
    char *host = engine_host(uri), *ours = clean_host(uri), *low = host_of(uri);
    if (host) {
        if (!ours) fail("no host seen", "%s has host %s", uri, host);
        /* the network library decides where the connection goes; the engine names the page by its own host */
        GUri *g = g_uri_parse(uri, SOUP_HTTP_URI_FLAGS | G_URI_FLAGS_PARSE_RELAXED, NULL);
        if (!g || !g_uri_get_host(g) || !*g_uri_get_host(g)) { if (g) g_uri_unref(g); g_free(host); g_free(ours); g_free(low); return; }    /* never connects */
        if (g_ascii_strcasecmp(g_uri_get_host(g), host)) {
            if (g_getenv("FUZZ_LIBRARY")) fail("engine and library differ", "%s: %s and %s", uri, host, g_uri_get_host(g));
            g_free(host);
            host = g_strdup(g_uri_get_host(g));
        }
        if (ours && g_ascii_strcasecmp(ours, host)) fail("other host", "%s: connects to %s, Sparrow sees %s", uri, host, ours);
        g_uri_unref(g);
        /* danger */
        char *bare = g_ascii_strdown(host, -1);
        for (size_t n = strlen(bare); n && bare[n - 1] == '.';) bare[--n] = 0;
        gboolean want = FALSE;
        for (int i = 0; listed[i]; i++) want |= under(bare, listed[i]);
        const char *why = danger(uri);
        if (want && !why) fail("danger missed", "%s", uri);
        if (!want && why) fail("danger for nothing", "%s", uri);
        /* https */
        gboolean open_name = strchr(bare, '.') && !g_hostname_is_ip_address(bare);
        if (open_name && https_exempt_host(ours)) {
            static const char *const home[] = { ".localhost", ".local", ".lan", ".internal", ".home.arpa", NULL };
            gboolean ok = FALSE;
            for (int i = 0; home[i]; i++) ok |= g_str_has_suffix(bare, home[i]);
            if (!ok) fail("left on http", "%s", uri);
        }
        g_free(bare);
        /* what the address bar shows */
        char *shown = without_userinfo(uri), *shost = engine_host(shown), *full = engine_host(uri);
        if (g_strcmp0(shost, full)) fail("shown host differs", "%s is shown as %s", uri, shown);
        const char *a = strstr(shown, "://");
        if (a && memchr(a + 3, '@', strcspn(a + 3, "/?#"))) fail("login shown", "%s", shown);
        /* Enter pressed in the address bar, a bookmark opened, a session restored */
        char *again = resolve_input(shown), *norm = engine_uri(again), *same = engine_uri(shown);
        if (g_strcmp0(norm, same)) fail("address changes when entered again", "%s becomes %s", shown, norm);
        char *whole = resolve_input(uri), *norm2 = engine_uri(whole);
        if (g_strcmp0(norm2, uri)) fail("bookmark opens another address", "%s becomes %s", uri, norm2);
        g_free(whole); g_free(norm2);
        g_free(again); g_free(norm); g_free(same); g_free(shown); g_free(shost); g_free(full);
        char *site = site_of(uri);
        if (!site || !under(low, site)) fail("site", "%s: %s", uri, site);
        g_free(site);
        /* settings of the site survive */
        if (low && (execs & 15) == 0) {
            site_set(low, "clean", FALSE);
            GKeyFile *k = g_key_file_new();
            char *p = g_build_filename(B.confdir, "sites.ini", NULL);
            GError *e = NULL;
            if (!g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, &e)) fail("site settings unreadable", "%s: %s", low, e->message);
            else if (g_key_file_get_boolean(k, settings_host(low), "clean", NULL) ||
                     !g_key_file_has_key(k, settings_host(low), "clean", NULL)) fail("site setting lost", "%s", low);
            g_clear_error(&e);
            g_key_file_free(k);
            g_free(p);
            g_key_file_remove_group(B.sites, settings_host(low), NULL);
        }
        char *to = NULL;
        int rule = lighter_rule_for(uri, &to);
        if (rule >= 0 && (!to || (!g_str_has_prefix(to, "https://") && !g_str_equal(to, "sparrow:simple"))))
            fail("light version", "%s -> %s", uri, to);
        g_free(to);
        g_free(lighter_redirect(uri, NULL));
        video_page_address(uri);
        g_free(short_address(uri));
    } else if (ours && *ours && g_ascii_strncasecmp(uri, "http", 4) == 0 && danger(uri)) {
        /* the engine calls it invalid and loads nothing: fine either way */
    }
    g_free(host); g_free(ours); g_free(low);
}

OWN void t_address(u8 *d, size_t n) {
    char *s = zero(d, n);
    char *r = resolve_input(s);
    if (big_mode) { char *l = link_for(r, NULL); g_free(without_userinfo(l)); danger(l); g_free(l); g_free(r); g_free(s); return; }
    if (!r || !*r) fail("nothing", "no address");
    else {
        fz_shown("address", r);
        for (const guchar *c = (const guchar *)r; *c; c++) if (*c < 32 || *c == 127) { fail("control character", "%s", r); break; }
        const char *scheme = g_uri_peek_scheme(r);
        static const char *const ok[] = { "http", "https", "file", "data", "about", "sparrow", "mailto", "tel", NULL };
        char *l = link_for(r, NULL), *u = engine_uri(l);
        if (!scheme || !g_strv_contains(ok, scheme)) fail("scheme", "%s", r);
        const char *after = g_uri_peek_scheme(u);
        if (after && !g_strv_contains(ok, after)) fail("scheme after the engine", "%s from %s", u, r);
        /* the host the tab's settings are chosen by before the engine has answered */
        char *h1 = host_of(l), *h2 = engine_host(u);
        if (is_web(u) && h2 && g_utf8_validate(s, -1, NULL) && g_strcmp0(h1, h2)) fail("typed host differs", "%s: %s, then %s", l, h1, h2);
        g_free(h1); g_free(h2);
        check_uri(u);
        g_free(l); g_free(u);
    }
    /* a link in a page */
    if (g_utf8_validate(s, -1, NULL)) {
        char *u = engine_uri(s);
        if (u) check_uri(u);
        g_free(u);
    }
    char *h = host_of(s), *si = site_of(s), *w = without_userinfo(s);
    danger(s);
    https_exempt_host(s);
    local_address(s);
    g_free(short_address(g_utf8_validate(s, -1, NULL) ? s : ""));
    g_free(h); g_free(si); g_free(w); g_free(r); g_free(s);
}

/* Typed text that looks like an address must open it, not go to the start page or a search. */
OWN void t_typed(u8 *d, size_t n) {
    /* bytes choose the parts, so that the input is always an address of some kind */
    static const char *const names[] = { "", "bob:pw@", "bob:p%40w@", "a.b:c-d@", "bob:p:w@", "x:@" };
    static const char *const hosts[] = { "example.com", "www.example.co.uk", "web.archive.org", "192.168.1.1", "nas.local",
        "localhost", "10.0.0.3", "router.lan", "[::1]", "[fe80::1]", "xn--bcher-kva.example", "b\xc3\xbc" "cher.example", "EXAMPLE.org",
        "a-b.example", "1.example", "example.com." };
    static const char *const ports[] = { "", "", ":8080", ":80", ":1" };
    static const char *const paths[] = { "/", "/a/b.html", "/web/2020/https://example.org/", "/login?next=https://example.com/x",
        "/?q=a+b", "/a@b", "/@user/post", "/#top", "/x?mail=a@b.example", "/a:b", "/%zz", "/%E4%BD%A0", "/\xe4\xbd\xa0", "/a;b,c", "/?u=http://x/#y",
        "?q=1", "#a", "/x?ref=.local", "?a=.lan", "/!w" };
    if (n < 5) return;
    static const char *const schemes[] = { "", "", "http://", "https://", "HTTPS://" };
    const char *scheme = schemes[d[0] % 5], *name = names[d[1] % 6], *host = hosts[d[2] % 16], *port = ports[d[3] % 5], *path = paths[d[4] % 20];
    char *s = g_strconcat(scheme, name, host, port, path, NULL);
    char *r = resolve_input(s), *u = engine_uri(r), *got = engine_host(u);
    char *full = g_strconcat("http://", host, "/", NULL), *norm = engine_uri(full), *want = engine_host(norm);
    if (g_strcmp0(got, want)) fail(!*scheme && strstr(path, "://") ? "typed address with :// later in it not opened" : "typed address not opened", "%s -> %s", s, r);
    else {
        if (!*scheme && !https_exempt_host(want) && !g_str_has_prefix(u, "https:")) fail("opened without encryption", "%s -> %s", s, r);
        const char *tail = strstr(u, "://") + 3;
        tail += strcspn(tail, "/?#");
        char *plain = g_strconcat("http://h", path, NULL), *pn = engine_uri(plain);
        if (g_strcmp0(tail, pn + 8)) fail("typed path changed", "%s -> %s", s, u);
        g_free(plain); g_free(pn);
    }
    if (*name && strstr(r, "duckduckgo")) fail("password sent to the search engine", "%s -> %s", s, r);
    g_free(s); g_free(r); g_free(u); g_free(got); g_free(full); g_free(norm); g_free(want);
}

/* Searches: the words arrive as they were typed. */
OWN void t_search(u8 *d, size_t n) {
    char *raw = zero(d, n), *s = g_utf8_make_valid(raw, -1);
    g_strstrip(s);
    for (char *c = s; *c; c++) if ((guchar)*c < 32 || *c == 127) *c = ' ';
    g_strstrip(s);
    if (*s) {
        g_key_file_set_boolean(B.cfg, "browser", "bangs", FALSE);
        char *u = search_url(s);
        const char *pre = "https://lite.duckduckgo.com/lite/?q=";
        if (!big_mode) {
            char *back = g_str_has_prefix(u, pre) ? g_uri_unescape_string(u + strlen(pre), NULL) : NULL;
            if (g_strcmp0(back, s)) fail("words changed", "%s", u);
            char *e = engine_uri(u);
            if (g_strcmp0(e, u)) fail("search address changed by the engine", "%s: %s", u, e);
            g_free(e);
            g_free(back);
        }
        g_free(u);
        g_key_file_set_boolean(B.cfg, "browser", "bangs", TRUE);
        u = search_url(s);
        fz_shown("search", u);
        if (!big_mode) {
            char *h = engine_host(u);
            if (!h && !g_str_equal(u, "sparrow:bangs")) fail("bang without a site", "%s", u);
            g_free(h);
        }
        g_free(u);
        /* the settings' own search */
        Found f = { 0 };
        char *hay = search_form(s);
        fz_shown("search form", hay);
        f.hay = hay; f.hay_label = hay;
        char **w = g_strsplit(hay, " ", -1);
        for (int i = 0; w[i] && i < 20; i++) if (*w[i]) word_score(&f, w[i]);
        g_strfreev(w);
        g_free(hay);
    }
    g_free(raw); g_free(s);
}

/* ---------- cleaning addresses ---------- */

OWN gboolean kept_in_order(const char *less, const char *all) {
    for (; *less; less++, all++) {
        all = strchr(all, *less);
        if (!all) return FALSE;
    }
    return TRUE;
}

OWN void t_clean(u8 *d, size_t n) {
    char *raw = zero(d, n);
    char *s = g_utf8_validate(raw, -1, NULL) ? engine_uri(raw) : g_strdup(raw);
    if (!big_mode) {                                    /* only addresses a page can have */
        char *h = engine_host(s);
        gboolean ok = h && is_web(s);
        g_free(h);
        if (!ok) { g_free(s); g_free(raw); return; }
    }
    char *once = clean_strip(s);
    if (big_mode) { g_free(clean_unwrap(s)); g_free(once); g_free(s); g_free(raw); return; }
    if (once) {
        char *h1 = engine_host(s), *h2 = engine_host(once), *norm = engine_uri(once);
        if (g_strcmp0(h1, h2)) fail("cleaning changes the host", "%s -> %s", s, once);
        if (!kept_in_order(once, s)) fail("cleaning adds something", "%s -> %s", s, once);
        size_t p1 = strcspn(s, "?#"), p2 = strcspn(once, "?#");
        gboolean raw_rule = FALSE;
        if (p1 != p2 || strncmp(s, once, p1)) {
            /* only the "raw" rules may do that */
            char *low = clean_lower(s);
            for (guint i = 0; i < clean_count; i++)
                if (clean_rules[i].kind == 'W' && clean_match(&clean_rules[i], s, low, NULL)) raw_rule = TRUE;
            g_free(low);
            if (!raw_rule) fail("cleaning changes the path", "%s -> %s", s, once);
        }
        const char *f1 = strchr(s, '#'), *f2 = strchr(once, '#');
        if (!raw_rule && g_strcmp0(f1, f2)) fail("cleaning changes the part after #", "%s -> %s", s, once);
        if (g_strcmp0(norm, once)) fail("cleaned address is written differently by the engine", "%s, engine %s", once, norm);
        char *twice = clean_strip(once);
        if (twice) fail("cleaning twice gives more", "%s -> %s -> %s", s, once, twice);
        g_free(twice); g_free(h1); g_free(h2); g_free(norm);
    }
    char *to = clean_unwrap(s);
    if (to) {
        if (!clean_web(to) || !g_utf8_validate(to, -1, NULL)) fail("redirect target", "%s -> %s", s, to);
        g_free(to);
    }
    char *l = link_for(s, NULL), *l2 = link_for(l, NULL);
    if (is_web(s) && g_ascii_strncasecmp(l, "http", 4)) fail("link is no web address any more", "%s -> %s", s, l);
    g_free(l); g_free(l2);
    g_free(once); g_free(s); g_free(raw);
}

OWN void t_cleanrules(u8 *d, size_t n) {
    static const char *const uris[] = { "https://www.amazon.com/dp/B0/ref=sr_1_1?keywords=a&qid=1&sr=8-1", "http://x.example/?utm_source=a&b=c#d",
        "https://www.google.com/url?q=https%3A%2F%2Fexample.org%2F&sa=D", "https://a.example/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa?aaaaaaaaaaaaaaaaaaaaaaaaaa=1!" };
    char *s = zero(d, n);
    clean_load(s);
    for (guint i = 0; i < G_N_ELEMENTS(uris); i++) {
        char *a = clean_strip(uris[i]), *b = clean_unwrap(uris[i]);
        if (a) {
            fz_shown("cleaned", a);
            char *h1 = engine_host(uris[i]), *h2 = engine_host(a);
            if (g_strcmp0(h1, h2)) fail("cleaning changes the host", "%s -> %s", uris[i], a);
            g_free(h1); g_free(h2);
            /* the quick look for plain text must not change the answer */
        }
        g_free(a);
        /* with "need" switched off everything must come out the same */
        char *before = clean_strip(uris[i]);
        for (guint k = 0; k < clean_count; k++) clean_rules[k].need = NULL;
        char *after = clean_strip(uris[i]), *b2 = clean_unwrap(uris[i]);
        if (g_strcmp0(before, after) || g_strcmp0(b, b2)) fail("the shortcut changes the answer", "%s: %s, %s", uris[i], before, after);
        g_free(before); g_free(after); g_free(b); g_free(b2);
        if (i + 1 < G_N_ELEMENTS(uris)) clean_load(s);
    }
    g_free(s);
}

/* ---------- bookmarks ---------- */

OWN char *marks_text(GPtrArray *a, gboolean sorted) {   /* one line each, to compare */
    GPtrArray *l = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        g_ptr_array_add(l, g_strdup_printf("%s|%s|%s|%d", b->uri, b->title, b->folder, b->fav));
    }
    if (sorted) g_ptr_array_sort(l, cmpstr);
    g_ptr_array_add(l, NULL);
    char *s = g_strjoinv("\n", (char **)l->pdata);
    g_ptr_array_unref(l);
    return s;
}

OWN void first_difference(const char *name, const char *a, const char *b) {
    char **x = g_strsplit(a, "\n", -1), **y = g_strsplit(b, "\n", -1);
    int i = 0;
    while (x[i] && y[i] && g_str_equal(x[i], y[i])) i++;
    fail(name, "\n     before %.200s\n     after  %.200s", x[i] ? x[i] : "(none)", y[i] ? y[i] : "(none)");
    g_strfreev(x);
    g_strfreev(y);
}

OWN void check_marks(GPtrArray *a) {
    for (guint i = 0; i < a->len; i++) {
        Bm *b = a->pdata[i];
        const char *t[] = { b->uri, b->title, b->folder };
        for (int k = 0; k < 3; k++) {
            fz_shown("bookmark", t[k]);
            if (strpbrk(t[k], "\t\n\r")) fail("bookmark with a separator", "%s", t[k]);
        }
    }
}

OWN void round_trip(GPtrArray *a) {                     /* a is what is in the file */
    for (guint i = 0; i < a->len; i++) {                /* the export writes control characters as &#x..;, known */
        Bm *b = a->pdata[i];
        const char *t[] = { b->uri, b->title, b->folder };
        for (int k = 0; k < 3; k++)
            for (const char *p = t[k]; *p; p = g_utf8_next_char(p)) if (g_unichar_iscntrl(g_utf8_get_char(p))) return;
    }
    char *file = g_build_filename(g_get_tmp_dir(), "fuzz-export.html", NULL), *text = NULL;
    bm_export_to(file);
    if (g_file_get_contents(file, &text, NULL, NULL)) {
        GPtrArray *back = g_ptr_array_new_with_free_func(bm_free), *had = g_ptr_array_new();
        char *valid = g_utf8_make_valid(text, -1);
        bm_import_text(valid, back);
        GHashTable *once = g_hash_table_new(g_str_hash, g_str_equal);
        for (guint i = 0; i < a->len; i++) {            /* what an import takes */
            Bm *b = a->pdata[i];
            if ((g_str_has_prefix(b->uri, "http://") || g_str_has_prefix(b->uri, "https://") || g_str_has_prefix(b->uri, "file:///")) &&
                strlen(b->uri) < 4000 && g_hash_table_add(once, b->uri)) g_ptr_array_add(had, b);
        }
        char *x = marks_text(had, TRUE), *y = marks_text(back, TRUE);
        /* of two with one address the first in the export counts: only compare without such */
        if (had->len == a->len && !g_str_equal(x, y)) first_difference("bookmarks change by export and import", x, y);
        if (had->len != back->len) fail("bookmarks lost by export and import", "%u, then %u", had->len, back->len);
        g_free(x); g_free(y); g_free(valid);
        g_hash_table_unref(once);
        g_ptr_array_unref(had);
        g_ptr_array_unref(back);
    }
    g_free(text);
    g_free(file);
}

OWN void t_bookmarks(u8 *d, size_t n) {                 /* the file itself */
    write_file(B.datadir, "bookmarks", d, n);
    GPtrArray *a = bm_load();
    if (big_mode) { bm_save(a); g_ptr_array_unref(a); return; }
    check_marks(a);
    char *x = marks_text(a, FALSE);
    bm_save(a);
    GPtrArray *b = bm_load();
    char *y = marks_text(b, FALSE);
    if (!g_str_equal(x, y)) first_difference("bookmarks change by saving", x, y);
    round_trip(b);
    g_ptr_array_unref(b);
    static const char *const pages[] = { "sparrow:home", "sparrow:about", "sparrow:bangs", "sparrow:portal", "sparrow:nonsense" };
    fz_page_asked = pages[execs % 4 == 0 ? (execs / 4) % 5 : 0];
    fz_page_from = "sparrow:home";
    static GtkWidget *view;                             /* only its address is asked */
    if (view) { on_internal_page((gpointer)view, NULL); if (fz_page_html) fz_html(fz_page_html); }
    else {
        GString *s = g_string_new(NULL);
        for (guint i = 0; i < a->len; i++) { Bm *m = a->pdata[i]; bookmark_li(m->uri, m->title, s); }
        if (execs % 16 == 0) bangs_page(s);
        if (execs % 16 == 1) about_page(s);
        fz_html(s->str);
        g_string_free(s, TRUE);
    }
    char *u = zero(d, MIN(n, 200));
    is_bookmarked(u);
    toggle_bookmark("https://added.example/", u);
    if (g_utf8_validate(u, -1, NULL) && !is_bookmarked("https://added.example/") && !strstr(x, "https://added.example/")) fail("bookmark not added", " ");
    g_free(u);
    g_free(x); g_free(y);
    g_ptr_array_unref(a);
}

OWN void t_import(u8 *d, size_t n) {                    /* another browser's list */
    char *valid = g_utf8_make_valid((const char *)d, n);
    GPtrArray *a = g_ptr_array_new_with_free_func(bm_free);
    bm_import_text(valid, a);
    if (!big_mode) {
        check_marks(a);
        for (guint i = 0; i < a->len; i++) {
            const char *u = ((Bm *)a->pdata[i])->uri;
            if (!is_web(u) && !g_str_has_prefix(u, "file:///")) fail("import of another kind of address", "%s", u);
        }
        bm_unreadable = FALSE;
        bm_save(a);
        GPtrArray *b = bm_load();
        char *x = marks_text(a, FALSE), *y = marks_text(b, FALSE);
        if (!g_str_equal(x, y)) first_difference("bookmarks change by saving", x, y);
        round_trip(b);
        g_free(x); g_free(y);
        g_ptr_array_unref(b);
    }
    g_ptr_array_unref(a);
    g_free(valid);
}

OWN void t_merge(u8 *d, size_t n) {                     /* what userdata.py says */
    char *s = zero(d, n);
    write_file(B.datadir, "bookmarks", (u8 *)"", 0);
    merge_bookmarks(s);
    GPtrArray *a = bm_load();
    check_marks(a);
    g_ptr_array_unref(a);
    char **l = g_strsplit(s, "\n", -1);
    if (B.ctx && !big_mode) add_cookies(s);
    g_strfreev(l);
    g_free(s);
}

/* ---------- files of the profile ---------- */

OWN void read_settings(void) {
    char *t = search_template();
    if (!is_web(t) && !g_ascii_strncasecmp(t, "http", 4) == 0) fail("search engine", "%s", t);
    g_free(t);
    g_free(search_url("two words"));
    char *h = home_address();
    if (!h || !*h) fail("no start page", " ");
    g_free(h);
    int a, b;
    update_days();
    update_time_of_day(&a, &b);
    scheduled_before_now();
    lists_due(g_get_real_time() / G_USEC_PER_SEC);
    char *u = update_status_text();
    fz_shown("update status", u);
    g_free(u);
    global_images();
    char *x[] = { image_modes_table(), https_off_hosts(), gpc_off_hosts(), clean_off_hosts(), dns_provider_url(), NULL };
    for (int i = 0; i < 5; i++) g_free(x[i]);
    char *on, *off;
    bandwidth_hosts(&on, &off);
    g_free(on); g_free(off);
    for (guint i = 0; i < G_N_ELEMENTS(light_rules); i++) light_choice(light_rules[i].id);
    clean_set_off(NULL);
    GString *s = g_string_new(NULL);
    bangs_page(s);
    fz_html(s->str);
    g_string_free(s, TRUE);
    g_free(bang_url("!w linux"));
    g_free(bang_url("linux !own"));
    g_free(bang_url("!own"));
    page_cache_on();
    mem_opt("no-jit");
    compile_seconds();
    lists_updated_at();
    dep_silenced("mpv");
    char **own = g_key_file_get_string_list(B.cfg, "browser", "bangs-custom", NULL, NULL);
    for (int i = 0; own && own[i]; i++) { char *tag; bang_line(own[i], &tag); }
    g_strfreev(own);
    load_host_lists();
}

OWN void t_config(u8 *d, size_t n) {                    /* every .ini file, the same text */
    GKeyFile *cfg = B.cfg, *sites = B.sites, *lists = B.lists;
    B.cfg = g_key_file_new();
    B.sites = g_key_file_new();
    B.lists = g_key_file_new();
    write_file(B.confdir, "config.ini", d, n);
    char *p = g_build_filename(B.confdir, "config.ini", NULL);
    load_ini(B.cfg, p);
    load_ini(B.sites, p);
    load_ini(B.lists, p);
    if (!big_mode) {
        /* a line that is good by itself, after a good heading, is not lost */
        gsize len;
        char *all = g_key_file_to_data(B.cfg, &len, NULL);
        GKeyFile *k = g_key_file_new();
        GError *e = NULL;
        if (*all && !g_key_file_load_from_data(k, all, len, G_KEY_FILE_NONE, &e)) fail("settings cannot be written", "%s", e->message);
        g_clear_error(&e);
        g_key_file_free(k);
        g_free(all);
        write_file(B.datadir, "setup.ini", d, n);
        write_file(B.datadir, "dependencies.ini", d, n);
        read_settings();
    }
    g_free(p);
    g_key_file_free(B.cfg); g_key_file_free(B.sites); g_key_file_free(B.lists);
    B.cfg = cfg; B.sites = sites; B.lists = lists;
    if (!big_mode) { write_file(B.datadir, "setup.ini", (u8 *)"", 0); }
}

OWN void t_hosts(u8 *d, size_t n) {                     /* a list of dangerous sites */
    write_file(B.datadir, "security/malware.hosts", d, n);
    g_ptr_array_set_size(host_lists, 0);
    char *p = g_build_filename(B.datadir, "security", "malware.hosts", NULL);
    add_host_list(p, "x");
    g_free(p);
    if (big_mode) return;
    char *s = zero(d, n), **l = g_strsplit(s, "\n", -1);
    for (int i = 0; l[i] && i < 40; i++) {
        if (!*l[i] || strspn(l[i], "abcdefghijklmnopqrstuvwxyz0123456789.-") != strlen(l[i]) || *l[i] == '.' || g_str_has_suffix(l[i], ".")) continue;
        char *u = g_strdup_printf("https://%s/", l[i]), *e = engine_uri(u), *h = engine_host(e);
        if (h && g_str_equal(h, l[i]) && !danger(e)) fail("listed site missed", "%s", e);
        g_free(u); g_free(e); g_free(h);
    }
    danger("https://www.nothing.example/");
    g_strfreev(l);
    g_free(s);
}

OWN void t_bench(u8 *d, size_t n) {                     /* results of the speed test */
    char *dir = g_build_filename(B.datadir, "benchmarks", NULL);
    g_mkdir_with_parents(dir, 0700);
    write_file(dir, "a.ini", d, n);
    g_free(dir);
    GString *s = g_string_new(NULL);
    bench_page(s);
    fz_html(s->str);
    g_string_free(s, TRUE);
}

OWN void t_session(u8 *d, size_t n) {
    if (!B.win) { printf("this target needs a display\n"); exit(3); }
    write_file(B.datadir, "session", d, n);
    if (!B.tabs) tab_alloc("sparrow:home");
    g_signal_handlers_block_by_func(B.book, on_switch, NULL);       /* or it loads the pages */
    restore_session(FALSE);
    char *was[60] = { 0 }, *file = NULL, *file2 = NULL, *p = g_build_filename(B.datadir, "session", NULL);
    int k = 0;
    for (GList *l = B.tabs->next; l && k < 59; l = l->next) was[k++] = g_strdup(((Tab *)l->data)->uri);
    save_session();
    g_file_get_contents(p, &file, NULL, NULL);
    /* and what was saved comes back the same */
    while (B.tabs->next) { Tab *t = B.tabs->next->data; t->uri[0] = 0; tab_destroy(t); }
    if (file) {
        write_file(B.datadir, "session", (u8 *)file, strlen(file));
        restore_session(FALSE);
        GList *l = B.tabs->next ? B.tabs->next->next : NULL;        /* the "sparrow:home" that was there */
        for (int i = 0; i < k; i++, l = l ? l->next : NULL)
            if (!l || g_strcmp0(((Tab *)l->data)->uri, was[i])) { fail("tab lost", "%s", was[i]); break; }
        while (B.tabs->next) { Tab *t = B.tabs->next->data; t->uri[0] = 0; tab_destroy(t); }
    }
    g_signal_handlers_unblock_by_func(B.book, on_switch, NULL);
    for (int i = 0; i < k; i++) g_free(was[i]);
    g_free(file); g_free(file2); g_free(p);
}

/* ---------- names shown and saved ---------- */

typedef GObject FzDownload;
typedef GObjectClass FzDownloadClass;
G_DEFINE_TYPE(FzDownload, fz_download, G_TYPE_OBJECT)
static void fz_download_init(FzDownload *d) { }
static void fz_download_class_init(FzDownloadClass *c) {
    g_signal_new("received-data", G_TYPE_FROM_CLASS(c), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT64);
}

OWN void check_plain(const char *s) {
    fz_shown("plain text", s);
    for (const char *p = s; *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if (g_unichar_iscntrl(c) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0x2028 || c == 0x2029) {
            fail("plain text is not plain", "U+%04X", c);
            break;
        }
    }
}

OWN void t_names(u8 *d, size_t n) {
    char *s = zero(d, n);
    char *t = plain_text(s), *name = file_name(s);
    if (!big_mode) {
        check_plain(t);
        char *t2 = plain_text(t);
        if (!g_str_equal(t, t2)) fail("plain text twice", "%s / %s", t, t2);
        g_free(t2);
        check_plain(name);
        if (!*name || (strchr(name, '/') && !g_str_equal(name, "/"))) fail("file name", "%s", name);
    }
    gboolean warned = runs_programs(name);
    if (!big_mode && B.win) {
        const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
        GObject *dl = g_object_new(fz_download_get_type(), NULL);
        save_download((gpointer)dl, s);
        char *path = fz_dl_dest ? g_filename_from_uri(fz_dl_dest, NULL, NULL) : NULL;
        if (!path) fail("no place to save", "%s", fz_dl_dest);
        else {
            char *in = g_path_get_dirname(path), *base = g_path_get_basename(path);
            char *home = g_build_filename(g_get_home_dir(), "Downloads", NULL);
            if (g_strcmp0(in, dir && !g_str_equal(dir, g_get_home_dir()) ? dir : home)) fail("saved elsewhere", "%s", path);
            if (*base == '.') fail("hidden file", "%s", path);
            int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
            if (fd < 0) fail("cannot be saved", "%s: %s", path, g_strerror(errno));
            else { close(fd); unlink(path); }
            if (runs_programs(base) && !warned) fail("a program saved without the warning", "%s", base);
            g_free(home); g_free(in); g_free(base);
        }
        g_free(path);
        GError *e = g_error_new_literal(WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_NETWORK, "x");
        g_error_free(e);
        Dl *item = DM.items->data;
        item->state = DL_DONE;
        dm_describe(item);
        dm_forget(item);
        g_object_unref(dl);
    }
    g_free(exec_word(t));
    if (!big_mode && *t) {                              /* the Exec= line of the autostart file */
        char *w = exec_word(t), *ini = g_strdup_printf("[Desktop Entry]\nType=Application\nName=x\nExec=%s --preload\n", w);
        GKeyFile *k = g_key_file_new();
        char **argv = NULL;
        if (g_key_file_load_from_data(k, ini, -1, G_KEY_FILE_NONE, NULL)) {
            char *exec = g_key_file_get_string(k, "Desktop Entry", "Exec", NULL);
            if (!exec || !g_shell_parse_argv(exec, NULL, &argv, NULL)) fail("start-up line", "%s", w);
            else {
                char **parts = g_strsplit(argv[0], "%%", -1), *plain = g_strjoinv("%", parts);
                if (!g_str_equal(plain, t)) fail("start-up line changes the path", "%s -> %s", t, plain);
                g_free(plain);
                g_strfreev(parts);
            }
            g_free(exec);
        }
        g_strfreev(argv);
        g_key_file_free(k);
        g_free(ini);
        g_free(w);
    }
    g_free(name); g_free(t); g_free(s);
}

OWN void t_cert(u8 *d, size_t n) {
    char *raw = zero(d, n), *s = g_utf8_make_valid(raw, -1);
    static const char *const keys[] = { "CN", "O", "OU", "C" };
    for (int i = 0; i < 4; i++) g_free(name_part(s, keys[i]));
    g_free(name_part(NULL, "CN"));
    char *w = who(s);
    fz_shown("certificate", w);
    /* names written by RFC 4514 come back whole */
    if (!big_mode) {
        char *plain = plain_text(s);
        if (*plain && strlen(plain) < 100 && !strpbrk(plain, "\\\"<>;+#=")) {
            char **p = g_strsplit(plain, ",", -1), *esc = g_strjoinv("\\,", p), *dn = g_strconcat("C=US,O=", esc, ",CN=x.example", NULL);
            char *o = name_part(dn, "O");
            if (g_strcmp0(o, plain)) fail("name of the authority cut", "%s shown for %s", o, dn);
            g_strfreev(p); g_free(esc); g_free(dn); g_free(o);
        }
        g_free(plain);
        if (B.win) {
            GtkWidget *grid = g_object_ref_sink(gtk_grid_new());
            cert_row(grid, 0, "x", w, execs & 1);
            gtk_widget_destroy(grid);
            g_object_unref(grid);
        }
    }
    g_free(w); g_free(raw); g_free(s);
}

/* ---------- pages Sparrow makes itself, tabs and titles ---------- */

OWN void t_pages(u8 *d, size_t n) {
    char *raw = zero(d, n), *s = g_utf8_make_valid(raw, -1);
    static Tab tab;
    char *cut = strchr(s, '\n');                        /* the address, then the title */
    if (cut) *cut++ = 0;
    char *uri = execs & 1 ? engine_uri(s) : g_strdup(s);
    tab.uri = uri;
    show_error_page(&tab, uri, execs % 9, cut, execs & 2);
    if (B.win) {
        if (!B.tabs) tab_alloc("sparrow:home");
        Tab *t = B.tabs->data;
        g_free(t->uri); g_free(t->title);
        t->uri = g_strdup(uri);
        t->title = cut ? plain_text(cut) : NULL;
        if (t->title && !*t->title) g_clear_pointer(&t->title, g_free);
        show_name(t);
        gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book), 0);
        update_ui();
        if (uri) status(uri, 1);
        on_terminated(NULL, WEBKIT_WEB_PROCESS_CRASHED, t);
    }
    g_free(uri);
    g_free(s); g_free(raw);
}

/* ---------- encrypted DNS ---------- */

OWN void t_dns(u8 *d, size_t n) {
    if (n < 1) return;
    guint ttl = 300;
    guint8 *exact = g_memdup2(d + 1, n - 1);           /* so that reading beyond it is seen */
    for (int i = 0; i < 2; i++) {
        GList *l = dns_parse(exact ? exact : (u8 *)"", (int)(n - 1), i ? 28 : 1, &ttl);
        for (GList *k = l; k; k = k->next) {
            char *a = g_inet_address_to_string(k->data);
            if (!a) fail("dns address", " ");
            g_free(a);
        }
        if (g_list_length(l) > 16) fail("dns too many", " ");
        g_list_free_full(l, g_object_unref);
    }
    g_free(exact);
    char *name = zero(d + 1, n - 1);
    GBytes *q = dns_query(name, 1);
    if (q) {                                            /* the question reads back as asked */
        gsize len;
        u8 *b = g_bytes_get_data(q, &len);
        GString *back = g_string_new(NULL);
        gsize pos = 12;
        while (pos < len && b[pos]) { g_string_append_len(back, (const char *)b + pos + 1, b[pos]); g_string_append_c(back, '.'); pos += b[pos] + 1; }
        if (back->len && !g_str_has_suffix(name, ".")) g_string_truncate(back, back->len - 1);
        if (strcmp(back->str, name)) fail("dns question", "%s for %s", back->str, name);
        g_string_free(back, TRUE);
        g_bytes_unref(q);
    }
    home_name(name);
    g_free(name);
}

/* What the network process says to the DNS helper. */
OWN gpointer socks_side(gpointer fd) {
    GSocket *s = g_socket_new_from_fd(GPOINTER_TO_INT(fd), NULL);
    GSocketConnection *c = g_socket_connection_factory_create_connection(s);
    socks_run(NULL, c, NULL, NULL);
    g_object_unref(c);
    g_object_unref(s);
    return NULL;
}

OWN void t_socks(u8 *d, size_t n) {
    static gboolean ready;
    if (!ready) {
        ready = TRUE;
        doh_token = g_strdup("tok");
        doh_url = "https://127.0.0.1:1/dns-query";
        doh_cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, doh_entry_free);
    }
    int fd[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fd)) return;
    GThread *t = g_thread_new("socks", socks_side, GINT_TO_POINTER(fd[0]));
    static const guint8 hello[] = { 5, 1, 2, 1, 1, 'u', 3, 't', 'o', 'k', 5, 1, 0 };
    if (n && d[0] & 3) send(fd[1], hello, sizeof hello, MSG_NOSIGNAL);      /* most inputs get past the greeting */
    if (n > 1) send(fd[1], d + 1, MIN(n - 1, 4000), MSG_NOSIGNAL);
    shutdown(fd[1], SHUT_WR);
    char buf[512];
    while (recv(fd[1], buf, sizeof buf, 0) > 0) ;
    g_thread_join(t);
    close(fd[1]);
}

/* ---------- /proc and /sys, the cookie file, the helper's answers ---------- */

OWN void t_system(u8 *d, size_t n) {
    static char *root;
    static const char *const files[] = { "proc/meminfo", "proc/swaps", "proc/mounts", "proc/device-tree/model", "etc/os-release",
        "proc/sys/vm/swappiness", "sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", "sys/devices/system/cpu/cpu0/cpufreq/scaling_driver",
        "sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors", "sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "proc/77/comm" };
    if (!root) {
        root = g_build_filename(g_get_tmp_dir(), "sysroot", NULL);
        for (guint i = 0; i < G_N_ELEMENTS(files); i++) {
            char *p = g_build_filename(root, files[i], NULL), *dir = g_path_get_dirname(p);
            g_mkdir_with_parents(dir, 0700);
            g_free(dir); g_free(p);
        }
        g_setenv("SPARROW_SYSROOT", root, TRUE);
    }
    for (guint i = 0; i < G_N_ELEMENTS(files); i++) write_file(root, files[i], d, n);
    GPtrArray *a = system_checks(B.datadir);
    for (guint i = 0; i < a->len; i++) {
        Check *c = a->pdata[i];
        fz_shown("system check", c->detail);
        fz_shown("system command", c->command);
    }
    g_ptr_array_unref(a);
    char *b = board_name();
    fz_shown("computer name", b);
    g_free(b);
    b = pkg_command("mpv");
    if (!strstr(b, "mpv")) fail("install command", "%s", b);
    g_free(b);
    if (B.win) suggested_quality();
    GString *s = g_string_new(NULL);
    if (execs % 8 == 0) { about_page(s); fz_html(s->str); }
    g_string_free(s, TRUE);
}

OWN void t_cookies(u8 *d, size_t n) {
    write_file(B.datadir, "cookies.sqlite", d, n);
    char *p = g_build_filename(B.datadir, "cookies.sqlite", NULL);
    cookies_damaged = FALSE;
    check_cookie_file(p);
    if (cookies_damaged && g_file_test(p, G_FILE_TEST_EXISTS)) fail("damaged cookies stay", " ");
    cookies_damaged = FALSE;
    g_unlink(p);
    g_free(p);
}

OWN void t_browsers(u8 *d, size_t n) {                  /* PATH has a python3 that prints this file */
    write_file(g_get_tmp_dir(), "fuzz-json", d, n);
    char *why = NULL;
    GPtrArray *a = find_browsers(&why);
    for (guint i = 0; i < a->len; i++) { Browser *b = a->pdata[i]; fz_shown("browser name", b->name); fz_shown("browser path", b->path); }
    g_ptr_array_unref(a);
    fz_shown("why", why);
    g_free(why);
}

OWN void t_storage(u8 *d, size_t n) {
    char *s = zero(d, n), *c = strchr(s, '\n');
    if (c) *c++ = 0;
    gboolean m = store_matches(s, c), r = store_matches(c, s);
    if (m != r) fail("not the same both ways", "%s %s", s, c);
    storage_category("data", s);
    storage_category("cache", s);
    static const char *const kinds[] = { "local", "lan" };
    (void)kinds;
    char *x = dl_duration(strtod(s, NULL));
    fz_shown("duration", x);
    g_free(x);
    kb_text(atol(s));
    g_free(s);
}

/* ---------- the targets ---------- */

#define COMMON "%zz", "%FF", "%00", "%2F", "%40", "%", "\x00", "\xff", "\xc3", "\xed\xa0\x80", "\xe2\x80\xae", "\xe2\x80\xa8", "\xe2\x81\xa6", \
    "\xc2\x85", "\xe2\x80\x8b", "\xf0\x9f\x98\x80", "\xd8\x9c", "\xef\xbb\xbf", "\n", "\r", "\t", " ", "\\", "\"", "'", "<", ">", "&", "&amp;", "&#39;", \
    "<zz9 yy8=1>", "\"' yy8=1 ", "</a>", "</title>", "-->", "0", "-1", "99999999999999999999", "2147483648", "%s", "%n"
#define ADDRESS "http://", "https://", "HTTP://", "http:", "https:", "//", "/", "?", "#", "@", ":", ":80", ":443", ":65536", ":0", ".", "..", "[::1]", "[::7]", \
    "[", "]", "user:pw@", "evil.example", "www.evil.example.", "EVIL.example", "bad.test", "192.168.7.9", "0xc0a80709", "3232237321", "xn--", \
    "\xe4\xbe\x8b\xe5\xad\x90.\xe6\xb5\x8b\xe8\xaf\x95", "\xef\xbd\x85vil.example", "e%76il.example", "\xe3\x80\x82", "\xc2\xad", "localhost", ".local", ".lan", \
    "javascript:", "data:", "file:///", "about:", "sparrow:", "mailto:", "tel:", "blob:", "view-source:", "youtube.com", "www.youtube.com/watch?v=", "cnn.com", "npr.org/2020/01/02/12", "a.a.a.a.", "!w", " !g", "_", "*", "$", "~", ",", ";", "=", "!", "(", "{", "^", "|", "`"
#define TRACK "utm_source=a", "utm_=", "fbclid=1", "gclid=2", "ref=", "ref_=", "&", "=", "?", "#", "/ref=sr_1", "%3Futm_source%3Da", "https://www.google.com/url?", "q=https%3A%2F%2Fexample.org%2F", "url=", \
    "https://www.amazon.com/dp/B0/", "https://www.youtube.com/watch?v=x", "feature=share", "https://l.facebook.com/l.php?u=", "https://out.reddit.com/", "https://t.co/", "https://www.bing.com/", "https://twitter.com/", "si=", "tag=", "&amp;", ";", "https://github.com/a/b?ref=x", "https://steamcommunity.com/linkfilter/?url="

typedef struct {
    const char *name;
    void (*run)(u8 *, size_t);
    gboolean display;
    const char *const *seeds, *const *words;
    int most;                           /* length of ordinary inputs */
} Target;

#define L(...) (const char *const[]){ __VA_ARGS__, NULL }

#define NETSCAPE "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks Menu</H1>\n\n<DL><p>\n"
static const char *const import_seeds[] = {
    NETSCAPE "    <DT><H3 ADD_DATE=\"1\" PERSONAL_TOOLBAR_FOLDER=\"true\">Bookmarks bar</H3>\n    <DL><p>\n        <DT><A HREF=\"https://a.example/?a=1&amp;b=2\" ADD_DATE=\"1\" ICON=\"data:image/png;base64,iVBOR==\">A &quot;b&quot; &#39;c&#39; &lt;d&gt;</A>\n        <DT><H3>In</H3>\n        <DL><p>\n            <DT><A HREF=\"http://b.example/\">B</A>\n        </DL><p>\n    </DL><p>\n    <DT><A HREF=\"file:///home/x/a.html\" SPARROW_FAVORITE=\"1\">F</A>\n<HR>\n<DD>text\n</DL><p>\n",
    NETSCAPE "<DT><A HREF=\"https://c.example/\"></A>\n<DT><H3></H3><DL><p><DT><A HREF=\"javascript:alert(1)\">j</A><DT><A HREF='https://q.example/'>q</A></DL><p></DL>", NULL };
static const char *const config_seeds[] = {
    "[browser]\nsearch-engine=custom\nsearch=example.org/?q=%s\nhomepage=example.com\nbangs-custom=!own https://own.example/?q=%s;x http://%s;\nlist-update=time\nlist-update-days=3\nlist-update-hour=30\nlist-update-minute=-4\nimages=large\ndns-provider=custom\ndns-url=https://d.example/q\nmax-live-tabs=3\nvideo-quality=480\n[light-versions]\ncnn=always\n",
    "[www.a.example]\nclean=false\nslow=true\nimage-mode=none\nhttps-only=false\ngpc=false\n[www.youtube.com]\nclean=false\nslow=false\nlight=true\n[abc123]\nsource=/x\nenabled=true\n",
    "[setup]\nran=true\nlists-updated=1767000000\nlists-tried=99999999999\ncompile-seconds=1e400\n[silenced]\nmpv=true\n", NULL };
static const char *const system_seeds[] = {
    "MemTotal:        8117000 kB\nMemFree: 12 kB\nMemAvailable:    6500000 kB\n",
    "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n/dev/zram0                              partition\t1024000\t\t0\t\t100\n/swapfile file 5 5 -2\n",
    "tmpfs /tmp tmpfs rw 0 0\n", "PRETTY_NAME=\"Debian\"\nID=debian\nID_LIKE=\"ubuntu debian\"\n", "ID='postmarketos'\nID_LIKE=alpine\n", "powersave\n", "60\n", "earlyoom\n", "Raspberry Pi 4 Model B Rev 1.4", NULL };
static const char *const bench_seeds[] = {
    "[info]\ndate=2026-12-29 10:00\nprocessor=Intel(R) <b>Core</b>\ncores=8\nmemory-mb=7927\n[run0]\nvariant=default\nsite=Wikipedia\nmemory=200\ncpu=1.2\nload=900\nfps=50\nscrollcpu=1.1\nload2=300\n[run1]\nvariant=gpu\nsite=Wikipedia\nmemory=250\ncpu=1.0\nload=700\nfps=60\nscrollcpu=0.5\n[run2]\nvariant=default\nsite=Speedometer\nscore=3.4\n[run3]\nvariant=prefetch\nsite=Wikipedia\nmemory=nan\nload=inf\ncpu=-1\nnext=1e308\n", NULL };

static const Target targets[] = {
    { "address", t_address, FALSE, L("https://www.example.com/a?b=c#d", "example.com", "http://user:pw@evil.example:8080/x", "http://[::1]:80/", "linux kernel", "name:pass@192.168.1.1/x",
        "https://xn--fsqu00a.xn--0zwm56d/", "http://192.168.7.9/", "file:///etc/passwd", "/etc/hosts", "data:text/html,<b>x</b>", "sparrow:home?x", "https://edition.cnn.com/2020/01/02/x/index.html", "nas:8080", "http://evil.example./", "about:blank", "mailto:a@b.example"), L(ADDRESS, COMMON), 300 },
    { "typed", t_typed, FALSE, L("\1\1\1\1\1", "\2\2\2\2\2", "\3\3\3\3\3"), L("\1", "\2", "\3", "\4", "\5", "\6", "\7", "\10", "\11", "\12", "\13", "\14", "\15", "\16", "\17", "\20", "\21", "\22", "\23"), 5 },
    { "search", t_search, FALSE, L("linux kernel", "!w linux", "linux !w", "!g", "!bangs", "a%20b+c&d=e#f", "100% sure?"), L("!w", " !g", "!", "%s", "+", ADDRESS, COMMON), 200 },
    { "clean", t_clean, FALSE, L("https://x.example/?utm_source=a&b=c&fbclid=d#e", "https://www.amazon.com/dp/B0/ref=sr_1_1?keywords=a&qid=1&sr=8-1", "https://www.google.com/url?q=https%3A%2F%2Fexample.org%2F&sa=D", "https://www.youtube.com/watch?v=abc&feature=youtu.be&t=1",
        "https://www.facebook.com/x?ref=share&__tn__=a&eid=b", "http://a.example/p?a&b&&c=&=d&utm_medium=x", "https://www.google.com/search?q=a&ei=b&ved=c&gs_lcp=d", "https://www.ebay.com/itm/1?hash=item&_trkparms=x", "https://l.instagram.com/?u=https%3A%2F%2Fa.example&e=x", "https://www.aliexpress.com/item/1.html?spm=a&algo_pvid=b", "https://www.reddit.com/r/x?utm_name=a&ref_source=b", "https://twitter.com/a/status/1?s=20&t=x"), L(TRACK, ADDRESS, COMMON), 300 },
    { "cleanrules", t_cleanrules, FALSE, L("P\t.*\nQ\tutm(?:_[a-z_]*)?\nQ\tfbclid\nP\t^https?:\\/\\/(?:[a-z0-9-]+\\.)*?amazon(?:\\.[a-z]{2,}){1,}\nX\t^https?:\\/\\/x\nW\t\\/ref=[^/?]*\nQ\tqid\nP\t^https?:\\/\\/www\\.google\\.com\nD\t^https?:\\/\\/[^/]+\\/url\\?.*?(?:url|q)=(https?[^&]+)\n"),
        L("P\t", "X\t", "Q\t", "W\t", "D\t", "\n", ".*", "(?:", "(", ")", "[", "]", "[^", "{2,}", "{1}", "{", "}", "+", "*", "?", "|", "^", "$", "\\", "\\Q", "\\E", "\\d", "\\b", "\\x41", "\\1", "(?i)", "(?=", "(?!", "(?#", "(a+)+", "a", "utm", "https", COMMON), 400 },
    { "bookmarks", t_bookmarks, FALSE, L("https://a.example/\tA name\tFolder\t1\nhttp://b.example/?a=1&b=2\tB <b>\t\t0\nhttps://old.example/\tOld\n\tno address\nx\n"), L("\t", "\n", "\t1\n", "\t0\n", "https://", "file:///", "javascript:x", "Folder", COMMON), 600 },
    { "import", t_import, FALSE, import_seeds, L("<DT>", "<DL><p>", "</DL><p>", "</DL>", "<H3>", "</H3>", "<h3", "<A HREF=\"", "\">", "</A>", "<a ", "HREF=\"https://x.example/\"", " SPARROW_FAVORITE=\"1\"", "<HR>", "<DD>", "<!--", "&quot;", "&lt;", "&#x27;", "&nbsp;", "https://", "file:///", COMMON), 1200 },
    { "merge", t_merge, FALSE, L("https://a.example/\tA\tF\t1\nhttps://b.example/\tB\t\t0\n", ".a.example\t/\tname\tvalue\t1999999999\t1\t1\t0\na.example\t/x\tn\tv\t1999999999\t0\t0\t2\n"), L("\t", "\n", "\t1\n", "1999999999", "https://", COMMON), 500 },
    { "config", t_config, FALSE, config_seeds, L("[browser]\n", "[", "]", "=", "\n", ";", "#", "\\s", "\\n", "true", "false", "nan", "1e400", "-9223372036854775808", "9223372036854775807", "search=", "homepage=", "bangs-custom=", "list-update=idle", "lists-updated=", "[setup]\n", "[www.youtube.com]\n", "image-mode=", COMMON), 800 },
    { "hosts", t_hosts, FALSE, L("evil.example\nwww.bad.test\nxn--a.example\n1.2.3.4\nco.uk\ncom\n", "a.b.c.d.example.co.uk\r\nx\n\n"), L("\n", ".", "com", "co.uk", "github.io", "a.", "-", "x", COMMON), 600 },
    { "bench", t_bench, FALSE, bench_seeds, L("[run9]\n", "variant=default\n", "variant=", "site=Wikipedia\n", "memory=", "load=", "cpu=", "fps=", "nan", "inf", "-inf", "1e308", "-1e308", "date=", "processor=", COMMON), 1000 },
    { "session", t_session, TRUE, L("1\nhttps://a.example/\nsparrow:home\nfile:///x\n", "-5\nhttps://a.example/\nnonsense\n\ndata:text/html,x\nABOUT:blank\n", "99999999999\nhttps://b.example/"), L("\n", "https://", "sparrow:", "about:", ":", COMMON), 300 },
    { "names", t_names, TRUE, L("report.pdf", "invoice.desktop", "a/b/../../c.sh", "photo\xe2\x80\xaegnp.exe", ".bashrc", "very long name aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.desktopaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"), L(".sh", ".desktop", ".exe", ".pdf", ".", "..", "/", "../", "~", "$", "`", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "\xe4\xbd\xa0\xe4\xbd\xa0\xe4\xbd\xa0\xe4\xbd\xa0", COMMON), 400 },
    { "cert", t_cert, TRUE, L("C=US,O=Let's Encrypt,CN=R3", "CN=a.example", "C=US,ST=Arizona,O=GoDaddy.com\\, Inc.,CN=Go Daddy", "O=\"A, B\",CN=x"), L("CN=", "O=", ",", "\\,", "\\", "\"", "+", "=", "\\2C", COMMON), 200 },
    { "pages", t_pages, TRUE, L("https://a.example/x?a=b\nA title", "http://x/<b>\nTitle <i>", "file:///no such\n", "https://b.example/\n\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82 \xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82"), L("\n", ADDRESS, "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82", COMMON), 500 },
    { "dns", t_dns, FALSE, L("xwww.example.com", "x\1\1\1\1\1\1a"), L("\1\1", "a.b", ".", "example", "\300\14", "\1\1\1\1\1\1\1\1\1\4\1\1\1\1", COMMON), 200 },
    { "socks", t_socks, FALSE, L("\1\1\3\11localhost\1\1", "\1\1\1\1\177\1\1\1\1\1", "\2\5\1\2\1\1u\3tok\5\1\1\3\13www.a.example\1\1"), L("\5", "\1", "\2", "\3", "\4", "\3\5a.lan\1\1", "localhost", COMMON), 120 },
    { "system", t_system, FALSE, system_seeds, L("MemTotal:", "zram", " /tmp tmpfs ", "ID=", "ID_LIKE=", "debian", "fedora", "alpine", "\n", " ", "\t", "powersave", "schedutil", COMMON), 400 },
    { "cookies", t_cookies, FALSE, NULL, L("SQLite format 3", "moz_cookies", COMMON), 20000 },
    { "browsers", t_browsers, TRUE, L("[{\"name\": \"Firefox (x)\", \"kind\": \"firefox\", \"path\": \"/x\", \"cookies\": \"\"}]", "[1,null,{\"name\":{}}]", "{\"length\": 5}"), L("[", "]", "{", "}", "\"", "name", "\"kind\":", "null", "1", ",", ":", "\\u0000", "\\ud800", "\"length\": 99", COMMON), 200 },
    { "storage", t_storage, FALSE, L("a.example\nwww.a.example", "com\nexample.com", "12345"), L("\n", ".", "a", "1e99", "nan", COMMON), 100 },
};

/* ---------- changing inputs ---------- */

static GPtrArray *corpus;               /* GBytes */

OWN GByteArray *mutate(const Target *t) {
    GBytes *from = corpus->pdata[below(corpus->len)];
    gsize n;
    u8 *d = g_bytes_get_data(from, &n);
    GByteArray *a = g_byte_array_new();
    g_byte_array_append(a, d, n);
    int words = 0;
    while (t->words[words]) words++;
    guint rounds = 1 + below(below(4) ? 4 : 16);
    for (guint r = 0; r < rounds; r++) {
        guint at = below(a->len + 1);
        switch (below(9)) {
        case 0: if (a->len) a->data[below(a->len)] ^= 1 << below(8); break;
        case 1: if (a->len) a->data[below(a->len)] = rnd(); break;
        case 2: if (a->len) { guint i = below(a->len); g_byte_array_remove_range(a, i, 1 + below(MIN(a->len - i, 40))); } break;
        case 3: case 4: case 5: {               /* a word, sometimes many times */
            const char *w = t->words[below(words)];
            gsize wl = *w ? strlen(w) : 1;
            int times = below(30) ? 1 : 1 + below(below(20) ? 60 : 3000);
            GByteArray *b = g_byte_array_new();
            g_byte_array_append(b, a->data, at);
            for (int i = 0; i < times && b->len < 60000; i++) g_byte_array_append(b, (u8 *)w, wl);
            g_byte_array_append(b, a->data + at, a->len - at);
            g_byte_array_unref(a);
            a = b;
            break;
        }
        case 6: {                               /* a piece of another input */
            gsize m;
            u8 *o = g_bytes_get_data(corpus->pdata[below(corpus->len)], &m);
            if (!m) break;
            guint s = below(m), l = 1 + below(m - s);
            GByteArray *b = g_byte_array_new();
            g_byte_array_append(b, a->data, at);
            g_byte_array_append(b, o + s, l);
            g_byte_array_append(b, a->data + at, a->len - at);
            g_byte_array_unref(a);
            a = b;
            break;
        }
        case 7: if (a->len) { guint i = below(a->len); a->data[i] = g_ascii_isupper(a->data[i]) ? g_ascii_tolower(a->data[i]) : g_ascii_toupper(a->data[i]); } break;
        default: if (a->len > 1) { guint i = below(a->len), k = below(a->len); guint8 x = a->data[i]; a->data[i] = a->data[k]; a->data[k] = x; }
        }
    }
    guint most = below(50) ? (guint)t->most : 60000;
    if (a->len > most) g_byte_array_set_size(a, most);
    return a;
}

OWN double run_one(const Target *t, u8 *d, size_t n) {
    if (!d) d = (u8 *)"";
    now_data = d;
    now_len = n;
    double before = cpu_now();
    cov_prev = 0;
    t->run(d, n);
    static double most;
    double took = cpu_now() - before;
    if (took > 0.5 && took > most && !big_mode) { most = took; keep_input("slow", 1); }
    now_len = 0;
    execs++;
    while (g_main_context_pending(NULL) && !big_mode && (execs & 255) == 0) g_main_context_iteration(NULL, FALSE);
    return took;
}

OWN gboolean look_at_cov(void) {
    gboolean fresh = FALSE;
    guint64 *c = (guint64 *)cov, *s = (guint64 *)seen_cov;
    for (size_t i = 0; i < sizeof cov / 8; i++) {
        if (!c[i]) continue;
        if (c[i] & ~s[i]) { fresh = TRUE; cov_total += __builtin_popcountll(c[i] & ~s[i]); s[i] |= c[i]; }
        c[i] = 0;
    }
    return fresh;
}

OWN void load_seeds(const Target *t) {
    corpus = g_ptr_array_new_with_free_func((GDestroyNotify)g_bytes_unref);
    for (int i = 0; t->seeds && t->seeds[i]; i++) g_ptr_array_add(corpus, g_bytes_new_static(t->seeds[i], strlen(t->seeds[i])));
    const char *dir = g_getenv("FUZZ_SEEDS");           /* files named TARGET.* */
    GDir *d = dir ? g_dir_open(dir, 0, NULL) : NULL;
    const char *name;
    while (d && (name = g_dir_read_name(d))) {
        size_t n = strlen(t->name);
        if (strncmp(name, t->name, n) || name[n] != '.') continue;
        char *p = g_build_filename(dir, name, NULL), *text;
        gsize len;
        if (g_file_get_contents(p, &text, &len, NULL)) g_ptr_array_add(corpus, g_bytes_new_take(text, len));
        g_free(p);
    }
    if (d) g_dir_close(d);
    if (!corpus->len) g_ptr_array_add(corpus, g_bytes_new_static("x", 1));
}

/* Each word repeated, alone and after the start of a good input: how the time grows. */
OWN void run_big(const Target *t) {
    big_mode = TRUE;
    gsize most = g_getenv("FUZZ_BIG") ? atol(g_getenv("FUZZ_BIG")) : 1 << 20;
    gsize sn;
    u8 *seed = g_bytes_get_data(corpus->pdata[0], &sn);
    double worst = 0;
    for (int form = 0; form < 3; form++)
        for (int w = -1; w < 0 || t->words[w]; w++) {
            const char *word = w < 0 ? "a" : t->words[w];
            gsize wl = *word ? strlen(word) : 1;
            double took[3];
            gsize size = most / 16;
            for (int k = 0; k < 3; k++, size *= 4) {
                GByteArray *a = g_byte_array_new();
                if (form == 1) g_byte_array_append(a, seed, sn);
                if (form == 2) g_byte_array_append(a, seed, MIN(sn, 9));
                while (a->len < size) g_byte_array_append(a, (u8 *)word, wl);
                took[k] = run_one(t, a->data, a->len);
                g_byte_array_unref(a);
                if (took[k] > 15) { took[2] = took[k]; break; }
            }
            worst = MAX(worst, took[2]);
            if (took[2] > 0.5) {
                char *r = readable(word, wl);
                printf("SLOW %s form %d word %s: %.3f s at %zu KB, %.3f s at %zu KB, %.3f s at the end\n", t->name, form, r, took[0], most / 16 / 1024, took[1], most / 4 / 1024, took[2]);
                fflush(stdout);
                g_free(r);
            }
        }
    printf("%s: 1 MB inputs, the slowest took %.3f s\n", t->name, worst);
}

/* The real cleaning rules against addresses made of their own words, repeated: some patterns
 * try every way to split a long text. "fuzz rules big"; and where danger()'s time goes. */
OWN void run_rules(void) {
    big_mode = TRUE;
    double worst = 0;
    char *site = NULL;
    for (guint i = 0; i < clean_count; i++) {
        GString *w = g_string_new(NULL);                /* the text without the brackets */
        for (const char *p = clean_rules[i].text; *p; p++) {
            if (g_str_has_prefix(p, "(?:")) p += 2;
            else if (*p == '[') { const char *e = clean_skip_class(p); g_string_append_c(w, 'a'); if (!e) break; p = e - 1; }
            else if (*p == '\\' && p[1]) { p++; g_string_append_c(w, g_ascii_isalnum(*p) ? 'a' : *p); }
            else if (*p == '|') break;
            else if (!strchr("^$()*+?{}", *p)) g_string_append_c(w, *p);
        }
        if (clean_rules[i].kind == 'P') { g_free(site); site = g_strdup(w->str); }
        const char *tails[] = { "", "=a&", "/", "?", ".", "%3D" };
        for (guint k = 0; w->len && k < G_N_ELEMENTS(tails); k++) {
            GString *u = g_string_new(g_str_has_prefix(site, "http") ? site : "https://a.example");
            g_string_append(u, "/?");
            while (u->len < 16000) g_string_append_printf(u, "%s%s", w->str, tails[k]);
            double from = cpu_now();
            g_free(clean_strip(u->str));
            g_free(clean_unwrap(u->str));
            double took = cpu_now() - from;
            worst = MAX(worst, took);
            if (took > 0.1) printf("SLOW rules %c %s with \"%s\": %.2f s for 16 KB\n", clean_rules[i].kind, clean_rules[i].text, tails[k], took);
            g_string_free(u, TRUE);
        }
        g_string_free(w, TRUE);
    }
    printf("rules: %u rules against their own words, 16 KB, the slowest took %.3f s\n", clean_count, worst);
    for (int n = 10000; n <= 90000; n *= 3) {
        GString *u = g_string_new("https://");
        for (int i = 0; i < n; i++) g_string_append(u, "a.");
        g_string_append(u, "example/");
        double a = cpu_now();
        char *h = host_of(u->str);
        double b = cpu_now();
        soup_tld_get_base_domain(h, NULL);
        double c = cpu_now();
        danger(u->str);
        printf("host of %d labels: host_of %.3f s, base domain %.3f s, danger %.3f s\n", n, b - a, c - b, cpu_now() - c);
        g_free(h);
        g_string_free(u, TRUE);
    }
}

OWN void prepare(const Target *t) {
    g_setenv("SPARROW_SKIP_SETUP", "1", TRUE);
    B.confdir = g_build_filename(g_get_user_config_dir(), "sparrow", NULL);
    B.datadir = g_build_filename(g_get_user_data_dir(), "sparrow", NULL);
    B.cachedir = g_build_filename(g_get_user_cache_dir(), "sparrow", NULL);
    char *sec = g_build_filename(B.datadir, "security", NULL);
    g_mkdir_with_parents(B.confdir, 0700);
    g_mkdir_with_parents(sec, 0700);
    g_mkdir_with_parents(B.cachedir, 0700);
    g_free(sec);
    B.lists = g_key_file_new();
    B.cfg = g_key_file_new();
    B.sites = g_key_file_new();
    B.allowed = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    B.http_ok = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    B.self = g_strdup(g_getenv("FUZZ_SELF") ? g_getenv("FUZZ_SELF") : "/nowhere/sparrow");
    B.filterdir = find_filters(B.self);
    B.extdir = g_strdup("/nowhere");                    /* link_for() works only with it */
    B.lightdir = g_strdup("/nowhere");
    write_file(B.datadir, "security/phishing.hosts", (u8 *)"evil.example\nbad.test\n192.168.7.9\nxn--fsqu00a.xn--0zwm56d\n::7\n", 63);
    load_host_lists();
    load_clean_rules();
    if (!clean_text) printf("note: no clean.rules found, only the built-in ones are used\n");
    B.completions = gtk_list_store_new(1, G_TYPE_STRING);
    if (t->display) {
        if (!gtk_init_check(NULL, NULL)) { printf("no display\n"); exit(3); }
        g_clear_pointer(&B.extdir, g_free);
        B.app = gtk_application_new(NULL, G_APPLICATION_NON_UNIQUE);
        g_application_register(G_APPLICATION(B.app), NULL, NULL);
        setup_context();
        make_scripts();
        build_window();
        fz_dl_request = webkit_uri_request_new("https://files.example/x");
    } else {
        fz_dl_request = webkit_uri_request_new("https://files.example/x");
    }
}

OWN void quiet(const char *s) { }

/* Whether the engine takes these lists (fuzz.py makes them): one bad rule refuses a whole file. */
OWN void compiled_one(GObject *o, GAsyncResult *r, gpointer d) {
    GError *e = NULL;
    WebKitUserContentFilter *f = webkit_user_content_filter_store_save_from_file_finish(WEBKIT_USER_CONTENT_FILTER_STORE(o), r, &e);
    char *file = ((char **)d)[0];
    double took = cpu_now() - *(double *)((char **)d)[1];
    if (f) { printf("taken %.2f %s\n", took, file); webkit_user_content_filter_unref(f); }
    else { printf("REFUSED %.2f %s: %s\n", took, file, e->message); g_error_free(e); }
    g_main_loop_quit((gpointer)((char **)d)[2]);
}
OWN int compile_files(char **files) {
    char *dir = g_build_filename(g_get_tmp_dir(), "store", NULL);
    WebKitUserContentFilterStore *store = webkit_user_content_filter_store_new(dir);
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    for (int i = 0; files[i]; i++) {
        GFile *f = g_file_new_for_path(files[i]);
        double from = cpu_now();
        gpointer d[] = { files[i], &from, loop };
        webkit_user_content_filter_store_save_from_file(store, "x", f, NULL, compiled_one, d);
        g_main_loop_run(loop);
        g_object_unref(f);
    }
    return 0;
}

NOCOV int main(int argc, char **argv) {
    if (argc == 2 && g_str_equal(argv[1], "list")) {
        for (guint i = 0; i < G_N_ELEMENTS(targets); i++) printf("%s%s\n", targets[i].name, targets[i].display ? " display" : "");
        return 0;
    }
    if (argc > 2 && g_str_equal(argv[1], "compile")) { setvbuf(stdout, NULL, _IOLBF, 0); return compile_files(argv + 2); }
    const Target *t = NULL;
    for (guint i = 0; argc > 2 && i < G_N_ELEMENTS(targets); i++) if (g_str_equal(targets[i].name, argv[1])) t = &targets[i];
    if (!t) { fprintf(stderr, "usage: fuzz TARGET SECONDS SEED OUT | TARGET one FILE... | TARGET big | list\n"); return 2; }
    target_name = t->name;
    fails = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    setvbuf(stdout, NULL, _IOLBF, 0);
    prepare(t);
    g_log_set_writer_func(on_log, NULL, NULL);
    g_set_printerr_handler(quiet);
    load_seeds(t);
    if (t->run == t_address && g_str_equal(argv[2], "show")) {      /* what becomes of each line of a file */
        char *text = NULL;
        if (argc < 4 || !g_file_get_contents(argv[3], &text, NULL, NULL)) return 2;
        char **l = g_strsplit(text, "\n", -1);
        for (int i = 0; l[i]; i++) if (*l[i]) printf("%-50s -> %s\n", l[i], resolve_input(l[i]));
        return 0;
    }
    if (t->display && argc > 3 && g_str_equal(argv[2], "addcookies")) {     /* userdata.py's lines, as an import stores them */
        char *text = NULL;
        if (!g_file_get_contents(argv[3], &text, NULL, NULL)) return 2;
        printf("%d added\n", add_cookies(text));
        gint64 end = g_get_monotonic_time() + 3 * G_USEC_PER_SEC;
        while (g_get_monotonic_time() < end) { g_main_context_iteration(NULL, FALSE); g_usleep(5000); }
        return 0;
    }
    if (g_str_equal(argv[2], "one")) {
        big_mode = g_getenv("FUZZ_QUICK") != NULL;          /* the time of the program's own work only */
        for (int i = 3; i < argc; i++) {
            char *text;
            gsize n;
            if (g_file_get_contents(argv[i], &text, &n, NULL)) printf("%s: %.3f s\n", argv[i], run_one(t, (u8 *)text, n));
        }
        return g_hash_table_size(fails) ? 1 : 0;
    }
    if (g_str_equal(argv[2], "big")) { if (t->run == t_clean) run_rules(); run_big(t); return 0; }
    if (g_str_equal(argv[2], "rules")) { run_rules(); return 0; }
    int seconds = atoi(argv[2]);
    rng = (argc > 3 ? g_ascii_strtoull(argv[3], NULL, 10) : 1) * G_GUINT64_CONSTANT(0x9E3779B97F4A7C15) | 1;
    outdir = argc > 4 ? argv[4] : NULL;
    signal(SIGALRM, too_slow);
    double worst = 0;
    char *worst_in = NULL;
    for (guint i = 0; i < corpus->len; i++) {
        gsize n;
        u8 *d = g_bytes_get_data(corpus->pdata[i], &n);
        alarm(30);
        run_one(t, d, n);
        look_at_cov();
    }
    gint64 end = g_get_monotonic_time() + seconds * G_USEC_PER_SEC;
    while (g_get_monotonic_time() < end) {
        GByteArray *a = mutate(t);
        alarm(30);
        double took = run_one(t, a->data, a->len);
        if (took > worst) {
            worst = took;
            g_free(worst_in);
            worst_in = readable(a->data, a->len);
        }
        if (look_at_cov() && corpus->len < 20000) {
            cov_new++;
            g_ptr_array_add(corpus, g_byte_array_free_to_bytes(a));
        } else g_byte_array_unref(a);
    }
    alarm(0);
    printf("%s: seed %s, %" G_GUINT64_FORMAT " inputs in %d s, %u kept, %" G_GUINT64_FORMAT " places reached, slowest %.3f s %.120s\n", t->name,
           argc > 3 ? argv[3] : "1", execs, seconds, corpus->len, cov_total, worst, worst_in ? worst_in : "");
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, fails);
    while (g_hash_table_iter_next(&it, &k, &v)) printf("%s: %d times: %s\n", t->name, GPOINTER_TO_INT(v), (char *)k);
    fflush(stdout);
    _exit(g_hash_table_size(fails) ? 1 : 0);
}
