/* HTTPS-only mode: which addresses are left alone. Used by sparrow.c and
 * images-ext.c (which does the upgrading). */

/* Names that cannot have a certificate from a public authority: this computer, the
 * home network, address numbers. They stay as typed. */
static gboolean https_exempt_host(const char *host) {
    if (!host || !*host) return TRUE;
    char *h = g_ascii_strdown(host, -1);
    size_t n = strlen(h);
    while (n && h[n - 1] == '.') h[--n] = 0;        /* "localhost." is the same name */
    if (!*h) { g_free(h); return TRUE; }
    gboolean yes = g_hostname_is_ip_address(h) || !strchr(h, '.') ||
                   g_str_equal(h, "localhost") || g_str_has_suffix(h, ".localhost") ||
                   g_str_has_suffix(h, ".local") || g_str_has_suffix(h, ".lan") ||
                   g_str_has_suffix(h, ".internal") || g_str_has_suffix(h, ".home.arpa");
    g_free(h);
    return yes;
}
