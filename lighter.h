/* Light versions of busy sites: finds one for an address, asks the user once,
 * and remembers the answer. The same list, with what each gives, is in
 * portal/lighter.tsv for the portal page: keep the two in step. Included by
 * sparrow.c. */

typedef struct { const char *id, *site, *name; gboolean simple; } LightRule;

/* Order matters: the settings page lists them in this order. */
static const LightRule light_rules[] = {
    { "cnn",      "CNN",                           "CNN Lite",                 FALSE },
    { "npr",      "NPR",                           "NPR Text",                 FALSE },
    { "cbc",      "CBC",                           "CBC Lite",                 FALSE },
    { "csm",      "The Christian Science Monitor", "its text edition",         FALSE },
    { "youtube",  "YouTube",                       "Sparrow's simple view",    TRUE  },
    { "espn",     "ESPN",                          "Plain Text Sports",        FALSE },
    { "guardian", "The Guardian",                  "a plain page of today's paper (unofficial)", FALSE },
    { "slashdot", "Slashdot",                      "Alterslash (unofficial)",  FALSE },
    { "weather",  "weather.com",                   "wttr.in, a plain-text forecast", FALSE },
};

enum { LIGHT_ASK, LIGHT_NEVER, LIGHT_ALWAYS };
enum { LB_OPEN = 1, LB_ALWAYS, LB_LATER, LB_NEVER };

static gboolean host_in(const char *h, ...) {
    va_list ap;
    va_start(ap, h);
    gboolean found = FALSE;
    for (const char *d; !found && (d = va_arg(ap, const char *));) found = g_str_equal(h, d);
    va_end(ap);
    return found;
}

/* The rule that has a light version of this address, or -1. *target is the
 * address to open instead ("sparrow:simple" for the browser's own simple view). */
static int lighter_rule_for(const char *uri, char **target) {
    *target = NULL;
    if (!uri || !(g_str_has_prefix(uri, "https://") || g_str_has_prefix(uri, "http://")))
        return -1;
    GUri *u = g_uri_parse(uri, G_URI_FLAGS_PARSE_RELAXED, NULL);
    if (!u) return -1;
    char *host = g_ascii_strdown(g_uri_get_host(u) ? g_uri_get_host(u) : "", -1);
    const char *path = g_uri_get_path(u);
    gboolean front = !*path || g_str_equal(path, "/");
    int rule = -1;
    if (g_getenv("SPARROW_TEST_LIGHT") && g_str_equal(host, "127.0.0.1")) {      /* for tests */
        rule = 0;
        *target = g_strdup(g_getenv("SPARROW_TEST_LIGHT"));
    } else if (host_in(host, "cnn.com", "www.cnn.com", "edition.cnn.com", NULL)) {
        if (front) { rule = 0; *target = g_strdup("https://lite.cnn.com/"); }
        else if (g_regex_match_simple("^/[0-9]{4}/[0-9]{2}/[0-9]{2}/", path, 0, 0)) {
            char *p = g_str_has_suffix(path, "/index.html")
                ? g_strndup(path, strlen(path) - strlen("index.html")) : g_strdup(path);
            rule = 0;
            *target = g_strconcat("https://lite.cnn.com", p, NULL);
            g_free(p);
        }
    } else if (host_in(host, "npr.org", "www.npr.org", NULL)) {
        if (front) { rule = 1; *target = g_strdup("https://text.npr.org/"); }
        else {
            GRegex *re = g_regex_new("^/[0-9]{4}/[0-9]{2}/[0-9]{2}/([a-z]+-s[0-9]-[0-9]+|[0-9]+)(/|$)",
                                     0, 0, NULL);
            GMatchInfo *mi = NULL;
            if (g_regex_match(re, path, 0, &mi)) {
                char *id = g_match_info_fetch(mi, 1);
                rule = 1;
                *target = g_strconcat("https://text.npr.org/", id, NULL);
                g_free(id);
            }
            g_match_info_free(mi);
            g_regex_unref(re);
        }
    } else if (host_in(host, "cbc.ca", "www.cbc.ca", NULL)) {
        if (front || g_str_equal(path, "/news")) {
            rule = 2;
            *target = g_strdup("https://www.cbc.ca/lite/news");
        }
    } else if (host_in(host, "csmonitor.com", "www.csmonitor.com", NULL)) {
        if (front) {
            rule = 3;
            *target = g_strdup("https://www.csmonitor.com/layout/set/text/textedition");
        }
    } else if (host_in(host, "youtube.com", "www.youtube.com", "m.youtube.com", NULL)) {
        if (front || g_str_equal(path, "/results") || g_str_equal(path, "/watch")) {
            rule = 4;
            *target = g_strdup("sparrow:simple");
        }
    } else if (host_in(host, "espn.com", "www.espn.com", NULL)) {
        if (front) { rule = 5; *target = g_strdup("https://plaintextsports.com/"); }
    } else if (host_in(host, "theguardian.com", "www.theguardian.com", NULL)) {
        if (front) { rule = 6; *target = g_strdup("https://guardian.gyford.com/"); }
    } else if (host_in(host, "slashdot.org", "www.slashdot.org", NULL)) {
        if (front) { rule = 7; *target = g_strdup("https://alterslash.org/"); }
    } else if (host_in(host, "weather.com", "www.weather.com", NULL)) {
        if (front) { rule = 8; *target = g_strdup("https://wttr.in/"); }
    }
    g_free(host);
    g_uri_unref(u);
    return rule;
}

static int light_choice(const char *id) {
    char *v = g_key_file_get_string(B.cfg, "light-versions", id, NULL);
    int c = g_strcmp0(v, "never") == 0 ? LIGHT_NEVER : g_strcmp0(v, "always") == 0 ? LIGHT_ALWAYS
                                                                                    : LIGHT_ASK;
    g_free(v);
    return c;
}

static void set_light_choice(int rule, int choice) {
    const LightRule *r = &light_rules[rule];
    if (choice == LIGHT_ASK) g_key_file_remove_key(B.cfg, "light-versions", r->id, NULL);
    else g_key_file_set_string(B.cfg, "light-versions", r->id,
                               choice == LIGHT_NEVER ? "never" : "always");
    /* Sparrow's own simple view is a site setting; "always" is that setting. */
    if (r->simple) site_set("www.youtube.com", "light", choice == LIGHT_ALWAYS);
    save_config();
}

static gboolean light_wanted(void) { return cfg_bool("suggest-light", TRUE); }

/* "Not now" lasts until Sparrow closes. */
static GHashTable *light_later;

static void light_bar_answer(GtkInfoBar *bar, int response, Tab *t) {
    int rule = t->lrule;
    char *target = g_steal_pointer(&t->ltarget);
    if (rule < 0 || !target) { gtk_widget_hide(GTK_WIDGET(bar)); g_free(target); return; }
    const LightRule *r = &light_rules[rule];
    gtk_widget_hide(GTK_WIDGET(bar));
    if (response == LB_NEVER) {
        set_light_choice(rule, LIGHT_NEVER);
        status("Sparrow will not offer a light version of this site again. Settings, Page content "
               "changes that.", 8);
    } else if (response == LB_OPEN || response == LB_ALWAYS) {
        if (response == LB_ALWAYS) set_light_choice(rule, LIGHT_ALWAYS);
        if (r->simple) {
            if (response == LB_OPEN) site_set("www.youtube.com", "light", TRUE);
            reload_current();
        } else {
            tab_go(t, target);
        }
        if (response == LB_ALWAYS)
            status("Sparrow will open the light version of this site from now on. Settings > "
                   "General changes that.", 8);
    } else {
        if (!light_later) light_later = g_hash_table_new(g_str_hash, g_str_equal);
        g_hash_table_add(light_later, (gpointer)r->id);
    }
    g_free(target);
}

static void light_bar_clicked(GtkButton *b, Tab *t) {
    if (g_getenv("SPARROW_TEST_LIGHT")) g_printerr("light bar: response %d\n", GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "response")));
    light_bar_answer(GTK_INFO_BAR(t->lbar), GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "response")), t);
}

/* After a page has been committed: offer its light version, if there is one
 * and the user has not already answered. */
static void offer_lighter(Tab *t) {
    if (t->lbar) gtk_widget_hide(t->lbar);
    if (!t->view || t->light || t->opener || !light_wanted()) return;
    char *target = NULL;
    int rule = lighter_rule_for(webkit_web_view_get_uri(t->view), &target);
    if (rule < 0) return;
    const LightRule *r = &light_rules[rule];
    if ((r->simple && !B.lightdir) || light_choice(r->id) != LIGHT_ASK ||
        (light_later && g_hash_table_contains(light_later, r->id))) {
        g_free(target);
        return;
    }
    g_free(t->ltarget);
    t->ltarget = target;
    t->lrule = rule;
    if (t->lbar) gtk_widget_destroy(t->lbar);
    t->lbar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(t->lbar), GTK_MESSAGE_QUESTION);
    char *msg = g_strdup_printf("%s has a lighter version: %s. It uses much less data and memory.",
                                r->site, r->name);
    GtkWidget *label = gtk_label_new(msg);
    g_free(msg);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 70);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    /* The buttons sit under the text, not beside it: side by side they made the
     * window wider than a small screen. */
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    static const struct { const char *label; int id; } buttons[] = {
        { "Open it", LB_OPEN }, { "Always open it", LB_ALWAYS },
        { "Not now", LB_LATER }, { "Never ask", LB_NEVER } };
    for (guint i = 0; i < G_N_ELEMENTS(buttons); i++) {
        GtkWidget *b = gtk_button_new_with_label(buttons[i].label);
        g_object_set_data(G_OBJECT(b), "response", GINT_TO_POINTER(buttons[i].id));
        g_signal_connect(b, "clicked", G_CALLBACK(light_bar_clicked), t);
        gtk_box_pack_start(GTK_BOX(row), b, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(col), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gtk_info_bar_get_content_area(GTK_INFO_BAR(t->lbar))), col,
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(t->page), t->lbar, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(t->page), t->lbar, 0);
    gtk_widget_show_all(t->lbar);
}

/* For a page the user asked for: where "always open it" sends it. Not when they are
 * on the light version already and asked for the full site from there. */
static char *lighter_redirect(const char *uri, const char *from) {
    if (!light_wanted()) return NULL;
    char *target = NULL;
    int rule = lighter_rule_for(uri, &target);
    if (rule < 0 || light_rules[rule].simple || light_choice(light_rules[rule].id) != LIGHT_ALWAYS) {
        g_free(target);
        return NULL;
    }
    char *to = host_of(target), *here = from ? host_of(from) : NULL;
    gboolean came_from_light = to && here && g_str_equal(to, here);
    g_free(to);
    g_free(here);
    if (came_from_light) {
        g_free(target);
        return NULL;
    }
    return target;
}
