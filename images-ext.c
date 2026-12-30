/* Runs inside each page process. It takes tracking parts out of the addresses a
 * page asks for (clean.h). It reports each request the content blocker stops, so
 * the browser can count them. In the click-to-load image modes it stops
 * image requests before they are sent, so a held-back image costs no network
 * traffic and no memory. images.js marks the ones to fetch with "#sw-ok".
 * (The engine's content blocker cannot do this: it never sees "#...".) */
#define _GNU_SOURCE             /* memfd_create */
#include <webkit2/webkit-web-extension.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/mman.h>
#include "clean.h"
#include "https.h"

/* HTTPS-only: http:// requests become https:// (same host and port), for web sites
 * that are not exempt and not listed. "*" in the list: the mode is off. Redirects, frames
 * and pictures are covered too. */
static char **https_off;

static void https_set_off(const char *hosts) {
    g_strfreev(https_off);
    https_off = g_strsplit(hosts ? hosts : "", "\n", -1);
}

static void https_upgrade(WebKitWebPage *page, WebKitURIRequest *req, WebKitURIResponse *redirect) {
    const char *uri = webkit_uri_request_get_uri(req);
    if (!https_off || !g_str_has_prefix(uri, "http://") ||
        g_strv_contains((const char *const *)https_off, "*")) return;
    /* What a site left on http loads is left alone, but not where the site itself sends the
     * visitor: during such a redirect the engine still names the old page. */
    const char *here = webkit_web_page_get_uri(page);
    gboolean leaving = redirect && g_strcmp0(webkit_uri_response_get_uri(redirect), here) == 0;
    char *host = clean_host(uri), *page_host = leaving ? NULL : clean_host(here);
    gboolean skip = https_exempt_host(host) ||
                    g_strv_contains((const char *const *)https_off, host) ||
                    (page_host && *page_host && g_strv_contains((const char *const *)https_off, page_host));
    if (!skip) {
        char *secure = g_strconcat("https://", uri + 7, NULL);
        webkit_uri_request_set_uri(req, secure);
        g_free(secure);
    }
    g_free(host);
    g_free(page_host);
}

/* Global Privacy Control: "Sec-GPC: 1" on every request, unless the user switched it
 * off for everything ("*") or for this page's site. */
static char **gpc_off;

static void gpc_set_off(const char *hosts) {
    g_strfreev(gpc_off);
    gpc_off = g_strsplit(hosts ? hosts : "", "\n", -1);
}

static void gpc_header(WebKitWebPage *page, WebKitURIRequest *req) {
    SoupMessageHeaders *h = webkit_uri_request_get_http_headers(req);
    if (!h || !gpc_off) return;
    char *host = clean_host(webkit_web_page_get_uri(page));
    if (g_strv_contains((const char *const *)gpc_off, "*") ||
        (host && *host && g_strv_contains((const char *const *)gpc_off, host)))
        soup_message_headers_remove(h, "Sec-GPC");          /* a reload repeats the old headers */
    else
        soup_message_headers_replace(h, "Sec-GPC", "1");
    g_free(host);
}

/* Slow-connection mode: sites that honour "Save-Data" send lighter pages. The
 * browser says which sites are in the mode (on) and which are not (off). */
static char **bw_on, **bw_off;

static void bandwidth_set(const char *on, const char *off) {
    g_strfreev(bw_on);
    g_strfreev(bw_off);
    bw_on = g_strsplit(on ? on : "", "\n", -1);
    bw_off = g_strsplit(off ? off : "", "\n", -1);
}

static void save_data_header(WebKitWebPage *page, WebKitURIRequest *req) {
    SoupMessageHeaders *h = webkit_uri_request_get_http_headers(req);
    if (!h) return;
    char *host = clean_host(webkit_web_page_get_uri(page));
    gboolean on = FALSE;
    if (host && *host) {
        on = !g_strv_contains((const char *const *)bw_off, host) &&
             (g_strv_contains((const char *const *)bw_on, "*") ||
              g_strv_contains((const char *const *)bw_on, host));
    } else {
        on = g_strv_contains((const char *const *)bw_on, "*");
    }
    if (on) soup_message_headers_replace(h, "Save-Data", "on");
    else soup_message_headers_remove(h, "Save-Data");       /* a reload repeats the old headers */
    g_free(host);
}

/* Changes only what follows the host, so the checks made on the address before
 * this still hold. Forms that are sent (POST) are left alone. */
static void clean_request(WebKitWebPage *page, WebKitURIRequest *req,
                          WebKitURIResponse *redirect) {
    const char *method = webkit_uri_request_get_http_method(req);
    if (method && strcmp(method, "GET") != 0) return;
    const char *uri = webkit_uri_request_get_uri(req);
    /* A form sent with GET: what the user filled in is in the address. */
    const char *form = g_object_get_data(G_OBJECT(page), "form");
    if (form && g_str_has_prefix(uri, form) && strchr("?#", uri[strlen(form)])) {
        g_object_set_data(G_OBJECT(page), "form", NULL);
        return;
    }
    if (clean_skips(uri) || clean_skips(webkit_web_page_get_uri(page))) return;
    char *less = clean_strip(uri);
    /* A server that insists on a parameter would send us round in circles. */
    if (less && !(redirect && g_strcmp0(webkit_uri_response_get_uri(redirect), less) == 0))
        webkit_uri_request_set_uri(req, less);
    g_free(less);
}

/* What the browser says each site's picture mode is, for the first requests of a page:
 * the engine reads ahead while it parses and asks for pictures before the page's own
 * script (which sets the mode) has run. Lines "host=mode"; "*=mode" is the rest. */
static GHashTable *img_modes;
static char *img_default;

static void images_set(const char *table) {
    if (img_modes) g_hash_table_unref(img_modes);
    img_modes = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    g_free(img_default);
    img_default = NULL;
    char **line = g_strsplit(table ? table : "", "\n", -1);
    for (int i = 0; line[i]; i++) {
        char *eq = strchr(line[i], '=');
        if (!eq) continue;
        *eq = 0;
        if (g_str_equal(line[i], "*")) img_default = g_strdup(eq + 1);
        else g_hash_table_replace(img_modes, g_strdup(line[i]), g_strdup(eq + 1));
    }
    g_strfreev(line);
}

static char *images_fallback(WebKitWebPage *page) {
    char *host = clean_host(webkit_web_page_get_uri(page));
    const char *m = host && img_modes ? g_hash_table_lookup(img_modes, host) : NULL;
    char *out = g_strdup(m ? m : img_default);
    g_free(host);
    return out && !g_str_equal(out, "show") ? out : (g_free(out), NULL);
}

static gboolean on_request(WebKitWebPage *page, WebKitURIRequest *req,
                           WebKitURIResponse *redirect, gpointer world) {
    https_upgrade(page, req, redirect);
    clean_request(page, req, redirect);
    if (bw_on && bw_off) save_data_header(page, req);
    if (gpc_off) gpc_header(page, req);
    const char *uri = webkit_uri_request_get_uri(req);
    SoupMessageHeaders *h = webkit_uri_request_get_http_headers(req);
    const char *accept = h ? soup_message_headers_get_one(h, "Accept") : NULL;
    if (!accept || !g_str_has_prefix(accept, "image/") || !g_str_has_prefix(uri, "http") ||
        g_str_has_suffix(uri, "#sw-ok"))
        return FALSE;

    /* The mode of the current page, set by images.js; absent means "show all". */
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    WebKitFrame *frame = webkit_web_page_get_main_frame(page);
    G_GNUC_END_IGNORE_DEPRECATIONS
    JSCContext *js = webkit_frame_get_js_context_for_script_world(frame, world);
    JSCValue *v = jsc_context_get_value(js, "swImages");
    char *mode = jsc_value_is_string(v) ? jsc_value_to_string(v) : NULL;
    if (!mode) mode = images_fallback(page);        /* the page's script has not run yet */
    gboolean block = mode != NULL;

    /* "large" mode keeps what navigation is usually drawn with. */
    if (block && strcmp(mode, "large") == 0) {
        char *path = g_ascii_strdown(uri, strcspn(uri, "?#"));
        if (g_str_has_suffix(path, ".svg") || g_str_has_suffix(path, ".ico") ||
            strstr(path, "sprite") || strstr(path, "icon") || strstr(path, "logo"))
            block = FALSE;
        g_free(path);
    }
    g_free(mode);
    g_object_unref(v);
    g_object_unref(js);
    return block;
}

/* The engine says what its content blocker stopped only as a console message. */
static void on_console(WebKitWebPage *page, WebKitConsoleMessage *message, gpointer d) {
    const char *text = webkit_console_message_get_text(message);
    /* A page can write this text with console.log; only the engine's own
     * messages carry this source. */
    if (text && webkit_console_message_get_source(message) == WEBKIT_CONSOLE_MESSAGE_SOURCE_OTHER &&
        g_str_has_prefix(text, "Content blocker prevented"))
        webkit_web_page_send_message_to_view(page,
            webkit_user_message_new("blocked", NULL), NULL, NULL, NULL);
}

static gboolean on_page_request(WebKitWebPage *page, WebKitUserMessage *m, gpointer d);

/* Remembers where a GET form is being sent, for clean_request. */
static void on_form(WebKitWebPage *page, WebKitDOMElement *form, WebKitFormSubmissionStep step,
                    WebKitFrame *source, WebKitFrame *target, GPtrArray *names, GPtrArray *values,
                    gpointer d) {
    if (step != WEBKIT_FORM_SUBMISSION_WILL_COMPLETE) return;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    JSCValue *f = webkit_frame_get_js_value_for_dom_object(source, WEBKIT_DOM_OBJECT(form));
    G_GNUC_END_IGNORE_DEPRECATIONS
    JSCValue *a = jsc_value_object_get_property(f, "action");
    char *to = jsc_value_is_string(a) ? jsc_value_to_string(a) : NULL;
    if (to) to[strcspn(to, "?#")] = 0;
    g_object_set_data_full(G_OBJECT(page), "form", to, g_free);
    g_object_unref(a);
    g_object_unref(f);
}

static void close_mark(gpointer fd) { close(GPOINTER_TO_INT(fd)); }

/* An empty, named file in memory, by which the browser finds the process of a page: in the
 * sandbox a process does not know its own number (see pause.h). */
static void mark_page(WebKitWebPage *page) {
    char *name = g_strdup_printf("sparrow-page-%" G_GUINT64_FORMAT, webkit_web_page_get_id(page));
    int fd = memfd_create(name, MFD_CLOEXEC);
    if (fd > 0) g_object_set_data_full(G_OBJECT(page), "mark", GINT_TO_POINTER(fd), close_mark);
    g_free(name);
}

static void on_page(WebKitWebExtension *ext, WebKitWebPage *page, gpointer world) {
    mark_page(page);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    g_signal_connect(page, "console-message-sent", G_CALLBACK(on_console), NULL);
    g_signal_connect(page, "will-submit-form", G_CALLBACK(on_form), NULL);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_signal_connect(page, "send-request", G_CALLBACK(on_request), world);
    g_signal_connect(page, "user-message-received", G_CALLBACK(on_page_request), NULL);
}

/* The user changed which sites are cleaned. */
static void on_browser_message(WebKitWebExtension *ext, WebKitUserMessage *m, gpointer d) {
    GVariant *v = webkit_user_message_get_parameters(m);
    if (g_strcmp0(webkit_user_message_get_name(m), "clean-off") == 0 && v &&
        g_variant_is_of_type(v, G_VARIANT_TYPE_STRING))
        clean_set_off(g_variant_get_string(v, NULL));
    if (g_strcmp0(webkit_user_message_get_name(m), "image-modes") == 0 && v &&
        g_variant_is_of_type(v, G_VARIANT_TYPE_STRING))
        images_set(g_variant_get_string(v, NULL));
    if (g_strcmp0(webkit_user_message_get_name(m), "https-off") == 0 && v &&
        g_variant_is_of_type(v, G_VARIANT_TYPE_STRING))
        https_set_off(g_variant_get_string(v, NULL));
    if (g_strcmp0(webkit_user_message_get_name(m), "gpc-off") == 0 && v &&
        g_variant_is_of_type(v, G_VARIANT_TYPE_STRING))
        gpc_set_off(g_variant_get_string(v, NULL));
    if (g_strcmp0(webkit_user_message_get_name(m), "bandwidth") == 0 && v &&
        g_variant_is_of_type(v, G_VARIANT_TYPE("(ss)"))) {
        const char *on, *off;
        g_variant_get(v, "(&s&s)", &on, &off);
        bandwidth_set(on, off);
    }
}

/* Page processes cannot be told apart by number inside the sandbox, so each one
 * gets a random name. Tabs that report the same name share a process. */
static guint64 process_tag(void) {
    static guint64 tag;
    if (!tag) tag = ((guint64)g_random_int() << 32) | g_random_int() | 1;
    return tag;
}

/* The performance window asks each page how much memory its process uses. */
static gboolean on_page_request(WebKitWebPage *page, WebKitUserMessage *m, gpointer d) {
    if (g_strcmp0(webkit_user_message_get_name(m), "stats") != 0) return FALSE;
    char *text = NULL;
    guint64 pss = 0, priv = 0;
    if (g_file_get_contents("/proc/self/smaps_rollup", &text, NULL, NULL)) {
        char *p = strstr(text, "\nPss:");
        if (p) pss = g_ascii_strtoull(p + 6, NULL, 10);
        p = strstr(text, "\nPrivate_Dirty:");
        if (p) priv = g_ascii_strtoull(p + 16, NULL, 10);
    }
    g_free(text);
    webkit_user_message_send_reply(m, webkit_user_message_new("stats",
        g_variant_new("(ttt)", pss, priv, process_tag())));
    return TRUE;
}

G_MODULE_EXPORT void webkit_web_extension_initialize_with_user_data(WebKitWebExtension *ext,
                                                                    const GVariant *data) {
    if (data && g_variant_is_of_type((GVariant *)data, G_VARIANT_TYPE("(sssssss)"))) {
        const char *rules, *off, *slow, *slow_off, *gpc, *secure, *pictures;
        g_variant_get((GVariant *)data, "(&s&s&s&s&s&s&s)", &rules, &off, &slow, &slow_off, &gpc,
                      &secure, &pictures);
        images_set(pictures);
        https_set_off(secure);
        clean_load(rules);
        clean_set_off(off);
        bandwidth_set(slow, slow_off);
        gpc_set_off(gpc);
    }
    /* The browser turned huge memory pages off for its processes; a page process on a
     * computer with memory to spare takes them back, for faster scripts (see main()). */
    if (g_getenv("SPARROW_PAGE_HUGE_PAGES")) prctl(PR_SET_THP_DISABLE, 0, 0, 0, 0);
    /* When the computer runs out of memory the system ends the program with the highest score.
     * Let that be a page, which can be loaded again, and not the browser with all its tabs or
     * the user's other programs. Any program may raise its own score. */
    int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (write(fd, "500", 3) != 3) g_debug("no out-of-memory score");
        close(fd);
    }
    g_signal_connect(ext, "user-message-received", G_CALLBACK(on_browser_message), NULL);
    g_signal_connect(ext, "page-created", G_CALLBACK(on_page),
                     webkit_script_world_new_with_name("sparrow"));
}
