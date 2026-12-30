/* What the engine itself keeps for every tab opened and closed, without Sparrow: views are made,
 * load a small page and are destroyed. endure-control ROUNDS STEP FLAGS; letters switch things on:
 *   S one settings object for all, U one content manager for all, m message handlers in a world, s settings of its own, p policies, n in a notebook as a tab, u the "1" script asked first
 *   as Sparrow does, f favicons, d data manager with pressure settings, i ITP off, r resource signals, h the page is about:blank,
 *   W an ordinary widget and no view at all, L a view that loads nothing
 * Prints private memory, files and living views. */
#include <webkit2/webkit2.h>
#include <malloc.h>
#include <string.h>
static WebKitWebContext *ctx; static GtkWidget *book, *win; static int rounds, step, done, alive; static const char *fl; static char *url;
static gboolean has(char c) { return strchr(fl, c) != NULL; }
static long anon(const char *k) { char *t = NULL; g_file_get_contents("/proc/self/smaps_rollup", &t, NULL, NULL); char *p = strstr(t, k); long v = atol(p + strlen(k)); g_free(t); return v; }
static int files(void) { GDir *d = g_dir_open("/proc/self/fd", 0, NULL); int n = 0; while (g_dir_read_name(d)) n++; g_dir_close(d); return n; }
static void gone(gpointer d, GObject *o) { alive--; }
static gboolean next(gpointer);
static gboolean report(gpointer d) { struct mallinfo2 m = mallinfo2(); printf("  %5d | anon %6ld KB | malloc in use %6zu KB | files %d | views alive %d\n", done, anon("Pss_Anon:"), m.uordblks / 1024, files(), alive); fflush(stdout);
    const char *tr = g_getenv("ENDURE_TRACE");
    if (tr && (done == step || done >= rounds)) { char *f = g_build_filename(tr, done == step ? "from" : "to", NULL); g_file_set_contents(f, "", 0, NULL); while (g_file_test(f, G_FILE_TEST_EXISTS)) g_usleep(50000); g_free(f); }
    if (done >= rounds) gtk_main_quit(); else next(NULL); return FALSE; }
static void answered(GObject *o, GAsyncResult *r, gpointer d) { JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, NULL); if (v) g_object_unref(v); gtk_widget_destroy(GTK_WIDGET(o)); g_object_unref(o); }
static gboolean shut(gpointer v) {
    GtkWidget *w = v, *box = gtk_widget_get_parent(w);
    if (has('u')) { g_object_ref(w); gtk_container_remove(GTK_CONTAINER(box), w); webkit_web_view_evaluate_javascript(v, "1", -1, "w", NULL, NULL, answered, NULL); } else gtk_widget_destroy(w);
    gtk_widget_destroy(box); done++;
    if (done % step == 0) g_timeout_add(1500, report, NULL); else g_timeout_add(60, next, NULL);
    return FALSE; }
static void loaded(WebKitWebView *v, WebKitLoadEvent e, gpointer d) { if (e == WEBKIT_LOAD_FINISHED) g_timeout_add(100, shut, v); }
static void res_done(WebKitWebResource *r, gpointer v) {}
static void res(WebKitWebView *v, WebKitWebResource *r, WebKitURIRequest *q, gpointer d) { g_signal_connect_object(r, "finished", G_CALLBACK(res_done), v, 0); }
static gboolean next(gpointer d) {
    static WebKitUserContentManager *all_m; static WebKitSettings *all_s;
    if (has('U') && !all_m) all_m = webkit_user_content_manager_new();
    if (has('S') && !all_s) all_s = webkit_settings_new();
    WebKitUserContentManager *m = has('U') ? g_object_ref(all_m) : webkit_user_content_manager_new(); WebKitSettings *s = has('S') ? g_object_ref(all_s) : webkit_settings_new(); WebKitWebsitePolicies *p = webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_DENY, NULL);
    g_object_set(s, "hardware-acceleration-policy", WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER, "enable-page-cache", FALSE, NULL);
    if (has('m')) { const char *n[] = {"dirty", "play", "frames", "held"}; for (int i = 0; i < 4; i++) webkit_user_content_manager_register_script_message_handler_in_world(m, n[i], "w"); }
    GtkWidget *v = has('W') ? gtk_drawing_area_new() : g_object_new(WEBKIT_TYPE_WEB_VIEW, "web-context", ctx, "user-content-manager", m, "settings", s, has('p') ? "website-policies" : NULL, p, NULL);
    g_object_unref(m); g_object_unref(s); g_object_unref(p); alive++; g_object_weak_ref(G_OBJECT(v), gone, NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_box_pack_start(GTK_BOX(box), v, TRUE, TRUE, 0); gtk_widget_show_all(box);
    if (has('r') && !has('W')) g_signal_connect(v, "resource-load-started", G_CALLBACK(res), NULL);
    gtk_notebook_append_page(GTK_NOTEBOOK(book), box, gtk_label_new("tab")); gtk_notebook_set_current_page(GTK_NOTEBOOK(book), -1);
    if (has('W') || has('L')) { g_timeout_add(150, shut, v); return FALSE; }
    g_signal_connect(v, "load-changed", G_CALLBACK(loaded), NULL);
    char *u = has('h') ? g_strdup("about:blank") : g_strdup_printf("%s%d", url, done % 30); webkit_web_view_load_uri(WEBKIT_WEB_VIEW(v), u); g_free(u); return FALSE; }
int main(int c, char **a) {
    gtk_init(&c, &a); rounds = atoi(a[1]); step = atoi(a[2]); fl = a[3]; url = a[4];
    char *dir = g_dir_make_tmp("ctlXXXXXX", NULL); WebKitWebsiteDataManager *dm; WebKitMemoryPressureSettings *mp = NULL;
    if (has('d')) { mp = webkit_memory_pressure_settings_new(); webkit_memory_pressure_settings_set_memory_limit(mp, 800); webkit_website_data_manager_set_memory_pressure_settings(mp); }
    dm = webkit_website_data_manager_new("base-data-directory", dir, "base-cache-directory", dir, NULL);
    webkit_website_data_manager_set_itp_enabled(dm, !has('i'));
    ctx = g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "website-data-manager", dm, mp ? "memory-pressure-settings" : NULL, mp, NULL);
    if (has('f')) webkit_web_context_set_favicon_database_directory(ctx, dir);
    win = gtk_window_new(GTK_WINDOW_TOPLEVEL); gtk_window_set_default_size(GTK_WINDOW(win), 900, 600); book = gtk_notebook_new(); gtk_container_add(GTK_CONTAINER(win), book); gtk_widget_show_all(win);
    printf("control, flags %s\n", fl); g_timeout_add(500, report, NULL); gtk_main(); return 0; }
