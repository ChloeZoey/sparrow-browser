/* Encrypted DNS. The engine has no setting for it and resolves names through the
 * system, so Sparrow starts a small helper of its own (this program, started with
 * --doh-proxy): a SOCKS5 proxy on the local machine, protected by a random password,
 * which looks names up over HTTPS (RFC 8484) and then connects. The engine is told to
 * use it for everything outside the local network. Included by sparrow.c.
 *
 * Left out on purpose: sites' addresses are still visible to your provider as the
 * connections go out, and the name is still sent in the TLS handshake of most sites; this hides the
 * lookups only. */

#include <libsoup/soup.h>
#include <sys/resource.h>

/* ---------- the helper ---------- */

static const char *doh_url;
static char *doh_token;
static GPrivate doh_session_key = G_PRIVATE_INIT(g_object_unref);
static GMutex doh_lock;
static GHashTable *doh_cache;           /* name -> DohEntry */

typedef struct { GList *addresses; gint64 expires; } DohEntry;

static void doh_entry_free(gpointer p) {
    DohEntry *e = p;
    g_list_free_full(e->addresses, g_object_unref);
    g_free(e);
}

static GBytes *dns_query(const char *name, int type) {
    size_t len = strlen(name);
    if (!len || len > 253) return NULL;
    GByteArray *q = g_byte_array_new();
    const guint8 head[12] = { 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0 };    /* id 0, recursion wanted */
    g_byte_array_append(q, head, 12);
    char **label = g_strsplit(name, ".", -1);
    for (int i = 0; label[i]; i++) {
        size_t n = strlen(label[i]);
        if (!n && !label[i + 1]) break;                     /* a trailing dot */
        if (!n || n > 63) { g_strfreev(label); g_byte_array_free(q, TRUE); return NULL; }
        for (size_t k = 0; k < n; k++) {
            char c = label[i][k];
            if (!g_ascii_isalnum(c) && c != '-' && c != '_') {
                g_strfreev(label);
                g_byte_array_free(q, TRUE);
                return NULL;
            }
        }
        guint8 l = (guint8)n;
        g_byte_array_append(q, &l, 1);
        g_byte_array_append(q, (const guint8 *)label[i], n);
    }
    g_strfreev(label);
    const guint8 tail[5] = { 0, 0, (guint8)type, 0, 1 };
    g_byte_array_append(q, tail, 5);
    return g_byte_array_free_to_bytes(q);
}

static int dns_skip_name(const guint8 *b, int len, int pos) {
    while (pos < len) {
        guint8 c = b[pos];
        if (c == 0) return pos + 1;
        if ((c & 0xC0) == 0xC0) return pos + 2;
        pos += c + 1;
    }
    return -1;
}

static guint dns_u16(const guint8 *p) { return p[0] << 8 | p[1]; }

/* The addresses of one kind in an answer, and the shortest time they stay valid. */
static GList *dns_parse(const guint8 *b, int len, int type, guint *ttl) {
    GList *out = NULL;
    if (len < 12 || (b[3] & 15) != 0) return NULL;          /* an error such as "no such name" */
    int questions = dns_u16(b + 4), answers = dns_u16(b + 6), pos = 12;
    for (int i = 0; i < questions && pos >= 0; i++) {
        pos = dns_skip_name(b, len, pos);
        if (pos >= 0) pos += 4;
    }
    for (int i = 0, found = 0; i < answers && pos >= 0 && pos < len && found < 16; i++) {
        pos = dns_skip_name(b, len, pos);
        if (pos < 0 || pos + 10 > len) break;
        guint t = dns_u16(b + pos), rdlen = dns_u16(b + pos + 8);
        guint secs = (guint)b[pos + 4] << 24 | b[pos + 5] << 16 | b[pos + 6] << 8 | b[pos + 7];
        const guint8 *data = b + pos + 10;
        if (pos + 10 + (int)rdlen > len) break;
        if (t == (guint)type && rdlen == (type == 1 ? 4u : 16u)) {
            out = g_list_append(out, g_inet_address_new_from_bytes(
                data, type == 1 ? G_SOCKET_FAMILY_IPV4 : G_SOCKET_FAMILY_IPV6));
            if (secs < *ttl) *ttl = secs;
            found++;
        }
        pos += 10 + rdlen;
    }
    return out;
}

static GList *doh_ask(const char *name, int type, guint *ttl) {
    GBytes *q = dns_query(name, type);
    if (!q) return NULL;
    SoupSession *session = g_private_get(&doh_session_key);
    if (!session) {
        session = soup_session_new();
        soup_session_set_timeout(session, 8);
        g_private_set(&doh_session_key, session);
    }
    SoupMessage *msg = soup_message_new("POST", doh_url);
    GList *out = NULL;
    if (msg) {
        soup_message_set_request_body_from_bytes(msg, "application/dns-message", q);
        soup_message_headers_append(soup_message_get_request_headers(msg), "Accept",
                                    "application/dns-message");
        GInputStream *answer = soup_session_send(session, msg, NULL, NULL);
        if (answer && soup_message_get_status(msg) == 200) {
            enum { MOST = 65535 };                          /* a DNS answer is never longer */
            guint8 *data = g_malloc(MOST);
            gsize n = 0;
            if (g_input_stream_read_all(answer, data, MOST, &n, NULL, NULL))
                out = dns_parse(data, (int)n, type, ttl);
            g_free(data);
        }
        if (answer) {
            g_input_stream_close(answer, NULL, NULL);
            g_object_unref(answer);
        }
        g_object_unref(msg);
    }
    g_bytes_unref(q);
    return out;
}

/* Addresses of a name (copies the caller owns), asking again only after the time to live. */
static GList *doh_resolve(const char *name) {
    gint64 now = g_get_monotonic_time();
    g_mutex_lock(&doh_lock);
    DohEntry *hit = g_hash_table_lookup(doh_cache, name);
    GList *copy = NULL;
    if (hit && hit->expires > now)
        for (GList *l = hit->addresses; l; l = l->next) copy = g_list_append(copy, g_object_ref(l->data));
    g_mutex_unlock(&doh_lock);
    if (copy) return copy;

    guint ttl = 300;
    GList *found = doh_ask(name, 1, &ttl);
    if (!found) found = doh_ask(name, 28, &ttl);
    if (g_getenv("SPARROW_DOH_DEBUG")) {
        char *first = found ? g_inet_address_to_string(found->data) : NULL;
        g_printerr("doh: %s -> %s\n", name, first ? first : "nothing");
        g_free(first);
    }
    if (!found) return NULL;
    DohEntry *e = g_new0(DohEntry, 1);
    for (GList *l = found; l; l = l->next) e->addresses = g_list_append(e->addresses, g_object_ref(l->data));
    e->expires = now + (gint64)CLAMP(ttl, 30, 600) * G_USEC_PER_SEC;
    g_mutex_lock(&doh_lock);
    if (g_hash_table_size(doh_cache) > 2000) g_hash_table_remove_all(doh_cache);
    g_hash_table_replace(doh_cache, g_strdup(name), e);
    g_mutex_unlock(&doh_lock);
    return found;
}

/* Names of the home network, such as "nas" or "printer.local.": the provider cannot know them,
 * and need not hear of them. The engine leaves out the usual ones itself (doh_apply), but not
 * names without a dot, nor those written with one at the end. */
static gboolean home_name(const char *name) {
    static const char *const ends[] = { ".local", ".lan", ".internal", ".home.arpa", ".localhost",
        /* the settings page of common home routers, which only the router itself knows */
        ".fritz.box", ".speedport.ip", ".routerlogin.net", ".tplinkwifi.net", ".router.asus.com" };
    char *low = g_ascii_strdown(name, -1), *n = g_strconcat(".", low, NULL);
    g_free(low);
    for (size_t len = strlen(n); len > 1 && n[len - 1] == '.'; ) n[--len] = 0;
    gboolean home = !strchr(n + 1, '.');
    for (guint i = 0; i < G_N_ELEMENTS(ends); i++) home |= g_str_has_suffix(n, ends[i]);
    g_free(n);
    return home;
}

static gboolean read_exact(GInputStream *in, void *buf, gsize n) {
    return g_input_stream_read_all(in, buf, n, NULL, NULL, NULL) && n > 0;
}

static gboolean send_all(GSocket *to, const guint8 *buf, gssize n) {
    while (n > 0) {
        gssize sent = g_socket_send(to, (const gchar *)buf, n, NULL, NULL);
        if (sent <= 0) return FALSE;
        buf += sent;
        n -= sent;
    }
    return TRUE;
}

/* Copies both ways with one poll loop. When one side ends, the other is told with a
 * half-close and what is still on its way is delivered. */
static void relay_sockets(GSocket *client, GSocket *up) {
    g_socket_set_timeout(client, 0);
    g_socket_set_timeout(up, 0);
    GSocket *side[2] = { client, up };
    gboolean open[2] = { TRUE, TRUE };
    guint8 *buf = g_malloc(16384);
    while (open[0] || open[1]) {
        GPollFD fds[2];
        for (int i = 0; i < 2; i++) {
            fds[i].fd = open[i] ? g_socket_get_fd(side[i]) : -1;
            fds[i].events = G_IO_IN;
            fds[i].revents = 0;
        }
        if (g_poll(fds, 2, 300000) <= 0) break;         /* five quiet minutes: let go */
        gboolean failed = FALSE;
        for (int i = 0; i < 2 && !failed; i++) {
            if (!fds[i].revents) continue;
            gssize n = g_socket_receive(side[i], (gchar *)buf, 16384, NULL, NULL);
            if (n > 0) {
                failed = !send_all(side[1 - i], buf, n);
            } else {                                    /* this side finished sending */
                open[i] = FALSE;
                g_socket_shutdown(side[1 - i], FALSE, TRUE, NULL);
            }
        }
        if (failed) break;
    }
    g_free(buf);
}

static void socks_reply(GOutputStream *out, guint8 code) {
    const guint8 r[10] = { 5, code, 0, 1, 0, 0, 0, 0, 0, 0 };
    g_output_stream_write_all(out, r, 10, NULL, NULL, NULL);
}

static gboolean socks_run(GThreadedSocketService *svc, GSocketConnection *c, GObject *src, gpointer d) {
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(c));
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(c));
    guint8 b[300];
    /* whoever connects and says nothing is let go; relay_sockets() lifts the limit */
    g_socket_set_timeout(g_socket_connection_get_socket(c), 15);
    /* greeting: only user name and password is accepted, and the password is the token */
    if (!read_exact(in, b, 2) || b[0] != 5 || !read_exact(in, b + 2, b[1])) return TRUE;
    gboolean has_auth = FALSE;
    for (int i = 0; i < b[1]; i++) has_auth |= b[2 + i] == 2;
    const guint8 choice[2] = { 5, has_auth ? 2 : 0xFF };
    g_output_stream_write_all(out, choice, 2, NULL, NULL, NULL);
    if (!has_auth) return TRUE;
    guint8 ulen, plen;
    char user[256], pass[256];
    if (!read_exact(in, b, 1) || b[0] != 1 || !read_exact(in, &ulen, 1) ||
        !read_exact(in, user, ulen) || !read_exact(in, &plen, 1) || !read_exact(in, pass, plen)) return TRUE;
    pass[plen] = 0;
    gboolean ok = strcmp(pass, doh_token) == 0;
    const guint8 verdict[2] = { 1, ok ? 0 : 1 };
    g_output_stream_write_all(out, verdict, 2, NULL, NULL, NULL);
    if (!ok) return TRUE;
    /* the request */
    if (!read_exact(in, b, 4) || b[0] != 5 || b[1] != 1) { socks_reply(out, 7); return TRUE; }
    GList *addresses = NULL;
    char name[256] = "";
    if (b[3] == 1 || b[3] == 4) {
        int n = b[3] == 1 ? 4 : 16;
        guint8 raw[16];
        if (!read_exact(in, raw, n)) return TRUE;
        addresses = g_list_append(NULL, g_inet_address_new_from_bytes(raw, b[3] == 1 ?
                                  G_SOCKET_FAMILY_IPV4 : G_SOCKET_FAMILY_IPV6));
    } else if (b[3] == 3) {
        guint8 n;
        if (!read_exact(in, &n, 1) || !read_exact(in, name, n)) return TRUE;
        name[n] = 0;
    } else {
        socks_reply(out, 8);
        return TRUE;
    }
    guint8 pb[2];
    if (!read_exact(in, pb, 2)) { g_list_free_full(addresses, g_object_unref); return TRUE; }
    guint port = pb[0] << 8 | pb[1];
    if (*name) {
        GInetAddress *literal = g_inet_address_new_from_string(name);
        if (literal) addresses = g_list_append(NULL, literal);
        else if (home_name(name))
            addresses = g_resolver_lookup_by_name(g_resolver_get_default(), name, NULL, NULL);
        else addresses = doh_resolve(name);
    }
    if (!addresses) { socks_reply(out, 4); return TRUE; }          /* host unreachable */

    GSocketClient *client = g_socket_client_new();
    g_socket_client_set_timeout(client, 12);
    GSocketConnection *up = NULL;
    int tries = 0;
    for (GList *l = addresses; l && !up && tries < 4; l = l->next, tries++) {
        GSocketAddress *sa = g_inet_socket_address_new(l->data, port);
        up = g_socket_client_connect(client, G_SOCKET_CONNECTABLE(sa), NULL, NULL);
        g_object_unref(sa);
    }
    g_object_unref(client);
    g_list_free_full(addresses, g_object_unref);
    if (!up) { socks_reply(out, 5); return TRUE; }
    socks_reply(out, 0);

    relay_sockets(g_socket_connection_get_socket(c), g_socket_connection_get_socket(up));
    g_object_unref(up);
    return TRUE;
}

static gpointer doh_watch_parent(gpointer d) {
    char buf[64];
    while (read(0, buf, sizeof buf) > 0) ;          /* stdin closes when the browser is gone */
    _exit(0);
    return NULL;
}

/* sparrow --doh-proxy URL: the password comes on the first line of standard input. */
static int doh_proxy_main(const char *url) {
    if (!g_str_has_prefix(url, "https://")) return 2;
    doh_url = url;
    char line[128];
    if (!fgets(line, sizeof line, stdin)) return 2;
    line[strcspn(line, "\r\n")] = 0;
    doh_token = g_strdup(line);
    struct rlimit files;                /* two per connection: the usual 1024 is soon used up */
    if (getrlimit(RLIMIT_NOFILE, &files) == 0) {
        files.rlim_cur = files.rlim_max;
        setrlimit(RLIMIT_NOFILE, &files);
    }
    doh_cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, doh_entry_free);
    GSocketService *svc = g_threaded_socket_service_new(-1);
    /* only this computer may connect: the listener is on 127.0.0.1 alone */
    GInetAddress *loopback = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress *wanted = g_inet_socket_address_new(loopback, 0), *got = NULL;
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(svc), wanted, G_SOCKET_TYPE_STREAM,
                                       G_SOCKET_PROTOCOL_DEFAULT, NULL, &got, NULL) || !got) return 3;
    guint16 port = g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(got));
    g_signal_connect(svc, "run", G_CALLBACK(socks_run), NULL);
    g_socket_service_start(svc);
    printf("PORT %u\n", port);
    fflush(stdout);
    g_thread_new("watch", doh_watch_parent, NULL);
    g_main_loop_run(g_main_loop_new(NULL, FALSE));
    return 0;
}

/* ---------- in the browser ---------- */

static const struct { const char *id, *name, *url; } dns_providers[] = {
    { "cloudflare", "Cloudflare (1.1.1.1)", "https://1.1.1.1/dns-query" },
    { "quad9", "Quad9 (9.9.9.9, blocks known bad sites)", "https://9.9.9.9/dns-query" },
    { "google", "Google (8.8.8.8)", "https://8.8.8.8/dns-query" },
    { "custom", "Another provider (address below)", NULL },
};

static char *dns_provider_url(void) {
    char *id = cfg_str("dns-provider", "off"), *url = NULL;
    for (guint i = 0; i < G_N_ELEMENTS(dns_providers); i++) {
        if (!g_str_equal(id, dns_providers[i].id)) continue;
        if (dns_providers[i].url) url = g_strdup(dns_providers[i].url);
        else {
            char *own = cfg_str("dns-url", "");
            if (g_str_has_prefix(own, "https://")) url = own; else g_free(own);
        }
    }
    g_free(id);
    return url;
}

static char *doh_uri;                   /* socks5://... for the engine, while the helper runs */
static GSubprocess *doh_helper;

static gboolean doh_start(void);
static void doh_apply(WebKitWebsiteDataManager *dm);

/* Without the helper no site opens, so one that was killed (memory ran out) is started
 * again; not if it died at once. */
static void doh_ended(GObject *o, GAsyncResult *r, gpointer d) {
    static gint64 last;
    gint64 now = g_get_monotonic_time();
    g_subprocess_wait_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    doh_helper = NULL;
    if (!B.win || !B.ctx) return;
    if ((last && now - last <= 10 * G_USEC_PER_SEC) || !doh_start()) {
        /* Anyone on this computer could now listen on the helper's port, and be sent every
         * page asked for. On this one only root can, and nobody does. */
        g_free(doh_uri);
        doh_uri = g_strdup("socks5://127.0.0.1:1");
        status("Encrypted DNS has stopped, so sites cannot be opened. Restart Sparrow.", 60);
    }
    doh_apply(webkit_web_context_get_website_data_manager(B.ctx));
    if (B.pctx) doh_apply(webkit_web_context_get_website_data_manager(B.pctx));
    last = now;
}

/* Starts the helper before the engine, so that every page uses it. If it cannot start,
 * browsing goes on with the system's DNS and the user is told. */
static gboolean doh_start(void) {
    char *url = dns_provider_url();
    if (!url) return FALSE;
    gboolean ok = FALSE;
    GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
                                      NULL, B.self, "--doh-proxy", url, NULL);
    if (p) {
        char token[33];
        for (int i = 0; i < 32; i += 8) g_snprintf(token + i, 9, "%08x", g_random_int());
        char *first = g_strdup_printf("%s\n", token);
        GOutputStream *to = g_subprocess_get_stdin_pipe(p);
        g_output_stream_write_all(to, first, strlen(first), NULL, NULL, NULL);
        g_free(first);
        GDataInputStream *from = g_data_input_stream_new(g_subprocess_get_stdout_pipe(p));
        char *line = g_data_input_stream_read_line(from, NULL, NULL, NULL);
        int port = 0;
        if (line && sscanf(line, "PORT %d", &port) == 1 && port > 0) {
            g_free(doh_uri);
            doh_uri = g_strdup_printf("socks5://sparrow:%s@127.0.0.1:%d", token, port);
            doh_helper = p;
            g_subprocess_wait_async(p, NULL, doh_ended, NULL);
            ok = TRUE;
        }
        g_free(line);
        g_object_unref(from);
        if (!ok) { g_subprocess_force_exit(p); g_object_unref(p); }
    }
    g_free(url);
    return ok;
}

/* Everything except this computer and the home network goes through the helper. */
static void doh_apply(WebKitWebsiteDataManager *dm) {
    if (!doh_uri) return;
    static const char *const local[] = { "localhost", "127.0.0.0/8", "::1", "10.0.0.0/8",
        "172.16.0.0/12", "192.168.0.0/16", "169.254.0.0/16", ".local", ".lan", ".internal",
        ".home.arpa", NULL };
    WebKitNetworkProxySettings *ps = webkit_network_proxy_settings_new(doh_uri, local);
    webkit_website_data_manager_set_network_proxy_settings(dm, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, ps);
    webkit_network_proxy_settings_free(ps);
}
