/* Pages shown when a page cannot be loaded. Plain HTML built here: no scripts,
 * nothing fetched. Included by sparrow.c. */

enum { ERR_NOT_FOUND, ERR_CONNECT, ERR_TIMEOUT, ERR_OFFLINE, ERR_CERT, ERR_PORT, ERR_FILE, ERR_OTHER };

static void show_error_page(Tab *t, const char *uri, int kind, const char *detail,
                            gboolean offer_http) {
    char *host = host_of(uri);
    char *shown = g_markup_escape_text(host && *host ? host : uri, -1);
    char *extra = detail ? g_markup_escape_text(detail, -1) : g_strdup("");
    const char *title, *text;
    switch (kind) {
    case ERR_NOT_FOUND:
        title = "Can't find that site";
        text = "Check the address for typing mistakes, and that this computer is online.";
        break;
    case ERR_CONNECT:
        title = "Can't connect to that site";
        text = "The site may be down or busy, or the network connection may be down. "
               "Try again in a moment.";
        break;
    case ERR_TIMEOUT:
        title = "The site took too long to answer";
        text = "It may be busy, or the connection may be slow. Try again.";
        break;
    case ERR_OFFLINE:
        title = "This computer is offline";
        text = "Connect to a network, then try again.";
        break;
    case ERR_CERT:
        title = "Sparrow can't trust this site's security certificate";
        text = "Anyone on the network could be pretending to be this site, or the site is "
               "set up wrongly. Sparrow does not offer to continue, because passwords and "
               "payments would not be safe. If the clock of this computer is far off, "
               "correct it and try again.";
        break;
    case ERR_PORT:
        title = "Sparrow won't use that network port";
        text = "Browsers refuse a few ports because they are used by other services.";
        break;
    case ERR_FILE:
        title = "That file does not exist";
        text = "Check the name, or whether the file was moved.";
        break;
    default:
        title = "Can't open this page";
        text = "Something went wrong while loading it.";
    }
    /* Unguessable, and good for this address only: a page, or an advert framed in it, must
     * not press these buttons (one of them gives up encryption for the whole site). */
    g_free(t->err_url);
    g_free(t->err_key);
    t->err_url = g_strdup(uri);
    t->err_key = g_uuid_string_random();
    char *http = offer_http ? g_strdup_printf(
        "<p class=d>HTTPS-only mode is on, so Sparrow tried the secure address. "
        "Some old sites have no secure version. You can open this one without "
        "encryption: what you send and receive can then be read on the way, so do not "
        "enter passwords or payment details.<br><a class=b href='sparrow-error:%s:http'>Open "
        "the unencrypted version anyway</a></p>", t->err_key) : g_strdup("");
    char *bird = sparrow_svg(64);       /* the same bird as the icon */
    char *html = g_strdup_printf(
        "<!doctype html><meta charset=utf-8><title>Can't open page</title>"
        "<meta name=sparrow-page><meta name=viewport content='width=device-width'>"
        "<style>body{font:16px sans-serif;max-width:34em;margin:4em auto;padding:0 1em;"
        "line-height:1.45}h2{margin-bottom:.2em}.host{font-weight:bold;word-break:break-all}"
        ".d{color:#777;font-size:13px}a.b{display:inline-block;margin:.8em .6em 0 0;"
        "padding:.5em 1.1em;border:1px solid #888;border-radius:4px;text-decoration:none;"
        "color:inherit}a.main{background:#2a6fd6;border-color:#2a6fd6;color:#fff}"
        "@media(prefers-color-scheme:dark){:root{color-scheme:dark}"
        "body{background:#1b1d1f;color:#d6d3cd}.d{color:#999}}</style>"
        "%s<h2>%s</h2><p class=host>%s</p><p>%s</p>%s%s%s"
        "<p><a class='b main' href='sparrow-error:%s:retry'>Try again</a>"
        "<a class=b href='sparrow-error:%s:back'>Go back</a></p>%s",
        bird, title, shown, text, *extra ? "<p class=d>" : "", extra, *extra ? "</p>" : "",
        t->err_key, t->err_key, http);
    webkit_web_view_load_alternate_html(t->view, html, uri, uri);
    g_free(http);
    g_free(html);
    g_free(bird);
    g_free(extra);
    g_free(shown);
    g_free(host);
}

static gboolean on_load_failed(WebKitWebView *v, WebKitLoadEvent ev, const char *uri,
                               GError *e, Tab *t) {
    /* A refused download, a warning page, a link for another program: the
     * page the user is on stays. */
    if (g_error_matches(e, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_CANNOT_SHOW_URI) && !is_web(uri)) {
        /* The engine would put a page of its own in the place of the one the link is on. */
        char *scheme = g_uri_parse_scheme(uri), *kind = cut_text(scheme ? scheme : "?", 40);
        char *msg = g_strdup_printf("This link (\"%s:\") is for another program. Sparrow can't open it.", kind);
        status(msg, 10);
        g_free(msg);
        g_free(kind);
        g_free(scheme);
        return TRUE;
    }
    if (!(is_web(uri) || g_str_has_prefix(uri, "file:")) ||
        g_error_matches(e, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED) ||
        (e->domain == WEBKIT_POLICY_ERROR && e->code != WEBKIT_POLICY_ERROR_CANNOT_USE_RESTRICTED_PORT) ||
        e->domain == WEBKIT_PLUGIN_ERROR)
        return FALSE;
    /* The connection was cut after the page began to show: what came is worth reading. */
    if (ev == WEBKIT_LOAD_COMMITTED) {
        status("The connection was cut before all of this page arrived. Reload to try again.", 15);
        return TRUE;
    }
    int kind = ERR_OTHER;
    const char *m = e->message ? e->message : "";
    /* The system's own error codes first; its messages are in the user's language. */
    if (e->domain == WEBKIT_POLICY_ERROR) kind = is_web(uri) ? ERR_PORT : ERR_OTHER;
    else if (g_error_matches(e, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_FILE_DOES_NOT_EXIST) ||
             (g_str_has_prefix(uri, "file:") && g_error_matches(e, G_IO_ERROR, G_IO_ERROR_NOT_FOUND)))
        kind = ERR_FILE;
    else if (e->domain == G_RESOLVER_ERROR)
        kind = g_network_monitor_get_network_available(g_network_monitor_get_default())
             ? ERR_NOT_FOUND : ERR_OFFLINE;
    else if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_TIMED_OUT)) kind = ERR_TIMEOUT;
    else if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_NETWORK_UNREACHABLE)) kind = ERR_OFFLINE;
    else if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED) ||
             g_error_matches(e, G_IO_ERROR, G_IO_ERROR_HOST_UNREACHABLE) ||
             g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CONNECTION_CLOSED)) kind = ERR_CONNECT;
    else if (strstr(m, "resolving") || strstr(m, "Name or service") || strstr(m, "not known"))
        kind = ERR_NOT_FOUND;
    else if (strstr(m, "imed out") || strstr(m, "imeout")) kind = ERR_TIMEOUT;
    else if (!g_network_monitor_get_network_available(g_network_monitor_get_default()))
        kind = ERR_OFFLINE;
    else if (strstr(m, "refused") || strstr(m, "unreachable") || strstr(m, "onnect") ||
             strstr(m, "reset") || strstr(m, "closed")) kind = ERR_CONNECT;
    if (g_getenv("SPARROW_DEBUG_ERRORS"))
        g_printerr("load error %d: %s %d %s\n", kind, g_quark_to_string(e->domain), e->code, m);
    char *host = host_of(uri);
    gboolean offer = g_str_has_prefix(uri, "https:") && secure_only_for(host) &&
                     (kind == ERR_CONNECT || kind == ERR_TIMEOUT || kind == ERR_OTHER);
    g_free(host);
    show_error_page(t, uri, kind, kind == ERR_OTHER || kind == ERR_CONNECT ? m : NULL, offer);
    return TRUE;
}

static gboolean on_load_failed_tls(WebKitWebView *v, const char *uri, GTlsCertificate *c,
                                   GTlsCertificateFlags errors, Tab *t) {
    if (!is_web(uri)) return FALSE;
    show_error_page(t, uri, ERR_CERT, errors & G_TLS_CERTIFICATE_EXPIRED
        ? "The certificate has expired." : errors & G_TLS_CERTIFICATE_BAD_IDENTITY
        ? "The certificate is for a different site." : errors & G_TLS_CERTIFICATE_UNKNOWN_CA
        ? "The certificate was issued by an authority Sparrow does not know."
        : errors & G_TLS_CERTIFICATE_NOT_ACTIVATED ? "The certificate is not valid yet." : NULL, FALSE);
    return TRUE;
}

/* The links on the page above. */
static gboolean error_link(Tab *t, const char *what) {
    size_t n = t->err_key ? strlen(t->err_key) : 0;
    if (!n || strncmp(what, t->err_key, n) != 0 || what[n] != ':' ||
        g_strcmp0(t->uri, t->err_url) != 0) return TRUE;       /* not from that page */
    what += n + 1;
    if (g_str_equal(what, "http")) {
        /* the user's own decision, for this site and this session only */
        char *host = host_of(t->uri);
        if (host && g_str_has_prefix(t->uri, "https://")) {
            g_hash_table_add(B.http_ok, g_strdup(host));
            push_bandwidth();
            char *plain = g_strconcat("http://", t->uri + 8, NULL);
            tab_go(t, plain);
            g_free(plain);
        }
        g_free(host);
    } else if (g_str_equal(what, "retry")) {
        char *again = g_strdup(t->uri);
        tab_go(t, again);
        g_free(again);
    } else if (t->view && webkit_web_view_can_go_back(t->view)) {
        webkit_web_view_go_back(t->view);
    } else {
        char *home = home_address();
        tab_go(t, home);
        g_free(home);
    }
    return TRUE;
}
