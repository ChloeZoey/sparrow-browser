/* Sparrow: a small web browser for old computers, on WebKitGTK 4.1.
 *
 * Memory strategy: the engine is configured to cache little, background tabs
 * are unloaded, and ads are blocked inside the engine (compiled rules, no
 * JavaScript extension).
 */
#include <webkit2/webkit2.h>
#include <glib/gstdio.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <glib-unix.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/file.h>
#include <sys/utsname.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "system-check.h"

/* Every small icon is drawn at one size. The size names GTK takes are only a request: a
 * theme that has an icon in larger sizes only (KDE's Breeze has some) gets it drawn large. */
#define ICON_PX 16

static GtkWidget *sized(GtkWidget *image) {
    gtk_image_set_pixel_size(GTK_IMAGE(image), ICON_PX);
    return image;
}

static GtkWidget *icon_image(const char *name) {
    return sized(gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_MENU));
}

static GtkWidget *icon_button(const char *name) {
    GtkWidget *b = gtk_button_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    sized(gtk_button_get_image(GTK_BUTTON(b)));
    return b;
}
#include "benchmark.h"
#include "clean.h"
#include "art.h"
#include "https.h"
#include "portal.h"

#define APP_ID "io.github.ChloeZoey.SparrowBrowser"
/* FrogFind answers modern browsers with a notice and no search; it serves old ones. */
#define VINTAGE_UA "Mozilla/4.0 (compatible; MSIE 6.0; Windows 98)"
#define MOBILE_UA "Mozilla/5.0 (iPhone; CPU iPhone OS 18_5 like Mac OS X) " \
    "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.5 Mobile/15E148 Safari/604.1"
#define WORLD "sparrow"

/* One group of compiled rule files: "ads" (on by default) or "annoy". */
typedef struct {
    const char *prefix;
    GPtrArray *filters;         /* WebKitUserContentFilter* in use */
    GPtrArray *incoming;        /* being loaded; replaces filters when complete */
    int pending;
    gboolean busy, again;       /* again: asked for once more while busy */
    GPtrArray *bad;             /* names of compiled files that did not load */
    gboolean starved;           /* the system ended the program that prepares them */
    gboolean mended;            /* those were compiled anew already: once is enough */
    gboolean damaged;           /* a rule file itself is no good */
    guint wanted;               /* how many files there are */
    gboolean started, ready;
} FilterSet;

/* What is held back: until clicked (large, none) or until scrolled to (visible). */
enum { IMG_SHOW, IMG_LARGE, IMG_NONE, IMG_VISIBLE, IMG_MODES };
static const char *const image_modes[] = { "show", "large", "none", "visible" };

/* Light-view pages only get the style sheet: the check runs afterwards, and only
 * if the page was left as it was. */
enum { DARK_NONE, DARK_AUTO, DARK_SHEET };

enum { AFTER_EXIT, AFTER_RESTART, AFTER_RESET, AFTER_RESTORE };

typedef struct Tab Tab;
struct Tab {
    GtkWidget *page, *label, *icon;
    cairo_surface_t *favicon;   /* small copy, kept while the tab is unloaded */
    char *icon_url;             /* where it came from (see site-icon.h) */
    gint64 icon_time;
    WebKitWebView *view;        /* NULL while the tab is unloaded */
    char *uri, *title;
    Tab *opener;                /* set for windows opened by a page */
    int children;               /* live windows this tab has opened */
    int downloading;            /* downloads that came from this view */
    gboolean asking;            /* a download question is open */
    gboolean no_downloads;      /* the user refused one: ignore more from this tab until the user acts */
    gboolean printed;           /* the page asked to print; again only after the user acts */
    gboolean went_outside;      /* ... and started another program, such as for mail */
    gboolean let_run, too_heavy;        /* see pause.h: the user let this page go on; or stopped it */
    gboolean popup;             /* a window a page opened, which it may close again */
    int dialogs;                /* alerts and the like shown by this page */
    int opened;                 /* windows opened in the current burst */
    gint64 opened_at;
    gboolean dirty;             /* the user typed into the current page */
    gboolean posted;            /* the page is the answer to a form: it cannot be fetched again */
    gboolean keep;              /* user asked never to unload it */
    char *login_site;           /* site a password was typed into, in this tab */
    gboolean ads_on, annoy_on, lite_on;   /* filters currently installed */
    gboolean gpc_on;            /* the Global Privacy Control script is installed */
    GtkWidget *lbar;            /* the "light version" question, if shown */
    int lrule;                  /* which light_rules entry it is about */
    char *ltarget;              /* where "open it" goes */
    gboolean yt_on, yt_want;    /* YouTube ad-removal script installed / wanted */
    gboolean prefetch_on, prefetch_want;    /* the hover-prefetch script */
    gboolean scroll_on;         /* the middle-click autoscroll script is installed */
    gboolean priv;              /* a private tab: kept in memory only, nothing is saved */
    gboolean ahead;             /* opened by Optimize for a moment: not one of the user's tabs */
    int images;                 /* image mode whose script is installed */
    gboolean light;             /* the light view applies to this page */
    int dark_on;                /* DARK_*: what of dark mode is installed */
    gboolean frames_on;         /* third-party frame blocking installed */
    gboolean frames_script_on;  /* the "load embedded content" buttons */
    gboolean frames_shown;      /* the user asked to see this page's frames */
    gboolean held_here;         /* the last right click was on a held-back picture */
    gboolean scripts3_on;       /* third-party script blocking installed */
    gboolean noscripts_on;      /* all downloaded scripts blocked (light view) */
    int blocked;                /* requests stopped on the current page */
    gboolean custom_on;         /* the user's own block lists are installed */
    char *warn_url, *warn_key;  /* the address a warning page is about */
    char *warn_from;            /* the page the user was on before it */
    char *err_url, *err_key;    /* the same for the page shown when loading failed */
    char *asked;                /* address Sparrow itself last told the view to open */
    char *pending;              /* address a navigation is about to load (see on_load) */
    gint64 used;
    guint64 bytes;              /* received for the current page */
    guint unsized;              /* its parts that did not state their size */
    guint64 pss_kb;             /* its page process's memory, from the last report */
    guint64 process_tag;        /* that process's name, to tell tabs that share one */
};

static struct {
    GtkApplication *app;
    GtkWidget *win, *book, *back, *fwd, *reload, *url, *shield, *status;
    GtkWidget *findbar, *findentry;
    GtkWidget *shield_img, *star;
    GtkWidget *notice, *notice_bar, *notice_what;       /* large, covers the page */
    GtkWidget *banner, *banner_bar, *banner_what;       /* small, while browsing */
    GtkListStore *completions;
    char *star_uri;
    int shield_state, shield_number;
    gboolean updating;          /* block lists are being downloaded */
    gboolean quiet_update;      /* ...by the scheduler: no progress banner */
    int after_quit;             /* AFTER_*: what main() does once the window is gone */
    GtkWidget *preview_close, *setup_bench;
    GtkWidget *toolbar, *notice_title, *notice_text, *setup_search, *setup_mpv, *setup_skip;
    WebKitWebContext *ctx;
    WebKitWebContext *pctx;     /* for private tabs, made when the first one opens */
    GList *tabs;
    FilterSet ads, annoy, custom;
    GKeyFile *lists;            /* the user's own block lists */
    GHashTable *allowed;        /* dangerous hosts visited anyway, this session */
    GHashTable *http_ok;        /* hosts the user chose to open without encryption, this session */
    gboolean gpu, threads;      /* as in effect for this run */
    gboolean gpu_fell_back;     /* it was switched off at this start */
    WebKitUserScript *input_script, *image_script[IMG_MODES];
    char *extdir;               /* holds the image extension; NULL if missing */
    char *lightdir, *light_js;  /* light view sources */
    GtkWidget *light_button;
    WebKitUserContentFilter *scripts3_filter, *frames_filter, *noscripts_filter;
    WebKitUserScript *frames_script, *dark_script, *gpc_script, *autoscroll_script, *youtube_script, *prefetch_script;
    WebKitUserStyleSheet *youtube_css;
    WebKitUserStyleSheet *backdrop_css, *dark_css;
    WebKitUserContentFilter *lite_filter;
    WebKitUserContentFilterStore *store;
    GKeyFile *cfg, *sites;
    char *confdir, *datadir, *cachedir, *filterdir, *self;
    int max_live, downloads;
    guint64 bytes_total;        /* received since start */
    guint unsized;              /* parts of pages whose size no one stated */
    guint blocked_total;        /* requests the blocker stopped since start */
    gboolean filters_ready, tuning, updating_url;
    guint status_timer;
} B;

static void tab_load(Tab *t);
static gboolean confirm(const char *title, const char *detail, const char *yes);
static void show_performance(void);
static void state_set_time(const char *key, gint64 t);
static gboolean leave_note(const char *name);
static void note_input(void);
static void list_schedule_start(void);
static gboolean cache_refresh_tick(gint64 now);
static void on_preload_toggled(GtkToggleButton *b, gpointer d);
static void spare_sync(void);
static void preload_apply(gboolean on);
static const char *env_set[32];      /* engine variables set by this process; see set_engine_env() */
static gboolean page_cache_on(void);
static void spare_drop(void);
static void dm_add(WebKitDownload *dl, const char *path, const char *name);
static void dm_failed(WebKitDownload *dl, GError *e);
static void dm_finished(WebKitDownload *dl);
static void dm_show(void);
static void push_bandwidth(void);
static int global_images(void);
static int site_images(const char *host);
static void hide_hover(void);
static void find_run(void);
static void find_step(gboolean forward);
static void switcher_hide(void);
static gboolean switcher_shown(void);
static gboolean switcher_refill_idle(gpointer d);
static void on_counted(WebKitFindController *fc, guint n, Tab *t);
static void on_not_found(WebKitFindController *fc, Tab *t);
static void ask_play(const char *url);
static char *link_for(const char *uri, const char *from);
static void push_clean(void);
static gboolean on_context_menu(WebKitWebView *v, WebKitContextMenu *menu, GdkEvent *e,
                                WebKitHitTestResult *hit, Tab *t);
static void show_tab_menu(Tab *t, GdkEventButton *e, GtkWidget *at);
static void show_tab(Tab *t);
static gboolean on_load_failed(WebKitWebView *v, WebKitLoadEvent ev, const char *uri,
                               GError *e, Tab *t);
static gboolean on_load_failed_tls(WebKitWebView *v, const char *uri, GTlsCertificate *c,
                                   GTlsCertificateFlags errors, Tab *t);
static gboolean error_link(Tab *t, const char *what);
static char *home_address(void);
static void tab_close(Tab *t, gboolean ask_page);
static void tab_destroy(Tab *t);
static void reopen_tab(void);
static GQueue closed_tabs = G_QUEUE_INIT;       /* addresses, newest first */
static Tab *tab_new(const char *uri, gboolean focus);
static Tab *tab_new_private(const char *uri, gboolean focus);
static Tab *tab_new_from(Tab *from, const char *uri, gboolean focus);
static WebKitWebContext *private_context(void);
static void on_switch(GtkNotebook *nb, GtkWidget *page, guint n, gpointer d);
static void update_ui(void);
static void url_show(Tab *t);
static void tab_icon(Tab *t);
static void update_shield(Tab *t);
static void show_settings(int page);
static void bench_apply(const char *key);
static void show_bookmarks(void);
static void data_section(GtkWidget *box);
static void on_import_browser(GtkButton *button, gpointer d);
static char *resolve_input(const char *in);
static gboolean is_web(const char *uri);
static void tab_go(Tab *t, const char *uri);
static void user_acts(Tab *t);
static void user_goes(Tab *t, const char *uri);
static void pause_end(Tab *t, int sig);
static gboolean paused(Tab *t);
static void pause_watch(void);
static void show_waiting_question(void);
static void drop_waiting_question(GtkWidget *page);
static Tab *tab_of_view(WebKitWebView *v);
static void reload_current(void);
static void offer_lighter(Tab *t);
static char *lighter_redirect(const char *uri, const char *from);
static gboolean site_light(const char *host);
static void apply_site(Tab *t, const char *uri);
static void load_in_view(Tab *t);

/* The phone layout ("compact"), used while the window is narrower than 600 pixels: the
 * address bar alone at the top, the main buttons in a bar at the bottom, and a list of
 * tabs instead of the tab row. See set_compact(). */
static struct {
    gboolean on;
    GtkWidget *bottom, *tabs_button, *tabs_count, *home, *menu, *stack, *browser;
    GtkWidget *switcher, *list, *title, *reopen;
    GtkWidget *notice_icon, *notice_row;        /* of the setup screens */
} C;

/* The usable part of the screen. Wayland has no "primary" monitor: then the first one. */
static void screen_area(GdkRectangle *a) {
    *a = (GdkRectangle){ 0, 0, 1280, 800 };
    GdkDisplay *d = gdk_display_get_default();
    GdkMonitor *m = d ? gdk_display_get_primary_monitor(d) : NULL;
    if (!m && d && gdk_display_get_n_monitors(d) > 0) m = gdk_display_get_monitor(d, 0);
    if (m) gdk_monitor_get_workarea(m, a);
}

/* Wayland (postmarketOS and most phones), not X11. Asked by name, which needs no
 * Wayland headers to build. */
static gboolean on_wayland(void) {
    GdkDisplay *d = gdk_display_get_default();
    return d && g_str_has_prefix(G_OBJECT_TYPE_NAME(d), "GdkWayland");
}

/* A window's first size, never bigger than the screen (a phone is about 360x720). */
static void fit_window(GtkWindow *w, int width, int height) {
    GdkRectangle a;
    screen_area(&a);
    gtk_window_set_default_size(w, MIN(width, a.width), MIN(height, MAX(a.height - 10, 200)));
    /* simple window managers put a window anywhere, partly off the screen too */
    if (GTK_WIDGET(w) != B.win) gtk_window_set_position(w, GTK_WIN_POS_CENTER_ON_PARENT);
}

static GtkWidget *settings_window;      /* closed before showing another screen */

/* The window a question belongs to: the one in use, so that closing the question goes back
 * there. Just after a file dialog none is in use yet. */
static GtkWindow *front_window(void) {
    GtkWidget *w = settings_window ? settings_window : B.win;
    GList *all = gtk_window_list_toplevels();
    for (GList *l = all; l; l = l->next)
        if (gtk_window_is_active(l->data) && gtk_window_get_window_type(l->data) == GTK_WINDOW_TOPLEVEL &&
            !gtk_widget_in_destruction(l->data)) w = l->data;
    g_list_free(all);
    return w ? GTK_WINDOW(w) : NULL;
}

/* For the phone layout, and for large text: make a window's contents fit a narrow screen, innermost first.
 * Long labels wrap; a row of widgets that is still too wide is stacked; a grid that is still
 * too wide becomes one column. Windows look as before on wider screens, where it does
 * nothing. Call it before the window is shown (see fit_to_screen). */
static void narrow_fit(GtkWidget *w, int limit) {
    if (GTK_IS_LABEL(w)) {
        GtkLabel *l = GTK_LABEL(w);
        if (gtk_label_get_ellipsize(l) == PANGO_ELLIPSIZE_NONE && !gtk_label_get_line_wrap(l)) {
            int mn = 0;
            gtk_widget_get_preferred_width(w, &mn, NULL);
            if (mn > limit / 2) {
                gtk_label_set_line_wrap(l, TRUE);
                gtk_label_set_line_wrap_mode(l, PANGO_WRAP_WORD_CHAR);
                if (gtk_label_get_max_width_chars(l) < 0) gtk_label_set_max_width_chars(l, 40);
            }
        }
        return;
    }
    if (!GTK_IS_CONTAINER(w) || GTK_IS_TEXT_VIEW(w) || GTK_IS_TREE_VIEW(w)) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(w));
    for (GList *l = ch; l; l = l->next) narrow_fit(l->data, limit);
    int mn = 0;
    gtk_widget_get_preferred_width(w, &mn, NULL);
    gboolean buttons = ch && ch->next;
    for (GList *l = ch; l; l = l->next)
        if (!GTK_IS_BUTTON(l->data) && !GTK_IS_COMBO_BOX(l->data)) buttons = FALSE;
    if (mn > limit && GTK_IS_BOX(w) && !GTK_IS_BUTTON_BOX(w) && buttons
        && gtk_orientable_get_orientation(GTK_ORIENTABLE(w)) == GTK_ORIENTATION_HORIZONTAL) {
        /* a row of buttons: as many to a line as fit */
        GtkWidget *flow = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
        gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), FALSE);
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 6);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 4);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 4);
        for (GList *l = ch; l; l = l->next) {
            g_object_ref(l->data);
            gtk_container_remove(GTK_CONTAINER(w), l->data);
            gtk_container_add(GTK_CONTAINER(flow), l->data);
            g_object_unref(l->data);
        }
        gtk_box_pack_start(GTK_BOX(w), flow, TRUE, TRUE, 0);
        gtk_widget_show_all(flow);
    } else if (mn > limit && GTK_IS_BOX(w) && !GTK_IS_BUTTON_BOX(w)
        && gtk_orientable_get_orientation(GTK_ORIENTABLE(w)) == GTK_ORIENTATION_HORIZONTAL) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(w), GTK_ORIENTATION_VERTICAL);
        gtk_box_set_spacing(GTK_BOX(w), MIN(gtk_box_get_spacing(GTK_BOX(w)), 4));
    } else if (mn > limit && GTK_IS_GRID(w)) {
        int cols = 1;
        for (GList *l = ch; l; l = l->next) {
            int left, width;
            gtk_container_child_get(GTK_CONTAINER(w), l->data, "left-attach", &left, "width", &width, NULL);
            cols = MAX(cols, left + width);
        }
        for (GList *l = ch; l; l = l->next) {
            int left, top;
            gtk_container_child_get(GTK_CONTAINER(w), l->data, "left-attach", &left, "top-attach", &top, NULL);
            gtk_container_child_set(GTK_CONTAINER(w), l->data, "left-attach", 0,
                                    "top-attach", top * cols + left, "width", 1, NULL);
            if (GTK_IS_LABEL(l->data)) gtk_widget_set_halign(l->data, GTK_ALIGN_START);
        }
    }
    g_list_free(ch);
}

static void fit_to_screen(GtkWidget *w) {
    /* hidden widgets measure 0: the contents are shown first (not yet the window) */
    gtk_widget_show_all(GTK_IS_WINDOW(w) ? gtk_bin_get_child(GTK_BIN(w)) : w);
    GdkRectangle a;
    screen_area(&a);
    int wide = 0;                       /* large text needs this on other screens as well */
    gtk_widget_get_preferred_width(w, &wide, NULL);
    if (C.on || wide > a.width) narrow_fit(w, a.width - 40);        /* borders and a scroll bar */
    /* wrapped, a window may be taller than the screen: then it scrolls (dialogs scroll
     * inside already) */
    GtkWidget *child = GTK_IS_WINDOW(w) && !GTK_IS_DIALOG(w) ? gtk_bin_get_child(GTK_BIN(w)) : NULL;
    int h = 0;
    if (child && !GTK_IS_SCROLLED_WINDOW(child)) {         /* at its narrowest, as GTK sizes windows */
        int mw = 0;
        gtk_widget_get_preferred_width(child, &mw, NULL);
        gtk_widget_get_preferred_height_for_width(child, mw, &h, NULL);
    }
    if (h > a.height - 10) {
        GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        g_object_ref(child);
        gtk_container_remove(GTK_CONTAINER(w), child);
        gtk_container_add(GTK_CONTAINER(sc), child);
        g_object_unref(child);
        gtk_container_add(GTK_CONTAINER(w), sc);
        gtk_widget_show(sc);
        int dw = -1;                        /* as much of it as the screen holds */
        gtk_window_get_default_size(GTK_WINDOW(w), &dw, NULL);
        gtk_window_set_default_size(GTK_WINDOW(w), dw, MAX(a.height - 100, 200));
    }
}

/* Escape closes a window that has nothing running: its start button can be pressed. */
static gboolean on_escape_closes(GtkWidget *w, GdkEventKey *e, gpointer start) {
    if (e->keyval != GDK_KEY_Escape || !gtk_widget_get_sensitive(start)) return FALSE;
    gtk_widget_destroy(w);
    return TRUE;
}

/* SPARROW_TIMING=1 prints how long start-up steps took, in ms since main() began. */
static gint64 t_main;
static void tmark(const char *what) {
    static int on = -1;
    if (on < 0) on = g_getenv("SPARROW_TIMING") != NULL;
    if (on) g_printerr("timing %6.1f ms  %s\n", (g_get_monotonic_time() - t_main) / 1000.0, what);
}
static void load_host_lists(void);
static gboolean close_empty_tab(gpointer t);
static void open_outside(const char *uri);
static const char *danger(const char *uri);
static char *security_dir(void);
static char *custom_dir(void);
static gboolean list_enabled(const char *id);
static void refresh_security(void);
static void refresh_custom_lists(void);
static void apply_custom_lists(void);
static void purge_cache(void);
static void show_site_dialog(void);
static void set_favicon(Tab *t, cairo_surface_t *src);
static gboolean favicons_wanted(void);
static void delete_tree(const char *path);
static void update_lists(void);
static void update_placeholder(void);
static void install_mpv(void);
static gboolean deps_check(gpointer d);
static GtkWidget *deps_bar_new(void);
static GtkWidget *newer_bar_new(void);
static void newer_section(GtkWidget *box);
static void newer_bar_layout(gboolean phone);
static char *newer_version(void);
static void nv_tick(gint64 now);
static gboolean nv_start(gpointer d);
static void setup_video(void);
static void setup_offer_test(void);
static gboolean setup_active(void);
static void save_state(const char *key);
static void stop_setup_helper(void);
static void clear_data(void);
static char *ytdlp_path(void);
static void save_config(void);
static void save_session(void);

static guint64 bytes_so_far(void) { return B.bytes_total; }

static int players_running;             /* mpv windows open (the scheduler leaves video alone) */

/* ---------- small helpers ---------- */

static gboolean cfg_bool(const char *key, gboolean def) {
    GError *e = NULL;
    gboolean v = g_key_file_get_boolean(B.cfg, "browser", key, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

static char *cfg_str(const char *key, const char *def) {
    char *v = g_key_file_get_string(B.cfg, "browser", key, NULL);
    if (v && *v) return v;
    g_free(v);
    return g_strdup(def);
}

/* Text from a page as it may be shown in Sparrow's own windows: without line breaks, and
 * without the invisible characters that turn the reading direction around, which can make
 * "gpj.exe" look like "exe.jpg". */
static char *plain_text(const char *s) {
    char *valid = g_utf8_make_valid(s, -1);
    GString *out = g_string_new(NULL);
    for (const char *p = valid; *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if ((c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) ||
            c == 0x200E || c == 0x200F || c == 0x061C) continue;
        /* U+2028 and U+2029 start a new line too, and are not control characters */
        g_string_append_unichar(out, g_unichar_iscntrl(c) || c == 0x2028 || c == 0x2029 ? ' ' : c);
    }
    g_free(valid);
    return g_strstrip(g_string_free(out, FALSE));
}

/* The first bytes of a text, without half a letter at the end. */
static char *cut_text(const char *s, gsize most) {
    char *cut = g_strndup(s, most);
    const char *bad;
    if (!g_utf8_validate(cut, -1, &bad)) cut[bad - cut] = 0;
    return cut;
}

static char *host_of(const char *uri) {
    char *h = clean_host(uri), *r = (h && *h) ? g_ascii_strdown(h, -1) : NULL;
    g_free(h);
    return r;
}

/* "login.bank.example" and "www.bank.example" are the same site. */
static char *site_of(const char *uri) {
    char *host = host_of(uri);
    if (!host) return NULL;
    const char *base = soup_tld_get_base_domain(host, NULL);
    char *r = g_strdup(base ? base : host);
    g_free(host);
    return r;
}

static gboolean is_youtube(const char *host);

/* The name settings are stored under. YouTube moves visitors between its
 * addresses, so they must share them. */
static const char *settings_host(const char *host) {
    return is_youtube(host) ? "www.youtube.com" : host;
}

static gboolean site_get(const char *host, const char *key, gboolean def) {
    host = settings_host(host);
    if (!host || !g_key_file_has_key(B.sites, host, key, NULL)) return def;
    return g_key_file_get_boolean(B.sites, host, key, NULL);
}

static void site_set(const char *host, const char *key, gboolean v) {
    host = settings_host(host);
    if (!host) return;
    g_key_file_set_boolean(B.sites, host, key, v);
    char *p = g_build_filename(B.confdir, "sites.ini", NULL);
    g_key_file_save_to_file(B.sites, p, NULL);
    g_free(p);
}

static gboolean status_clear(gpointer d) {
    gtk_widget_hide(B.status);
    B.status_timer = 0;
    return G_SOURCE_REMOVE;
}

static void status(const char *msg, int seconds) {
    if (!B.win) return;
    char *less = strlen(msg) > 600 ? cut_text(msg, 600) : NULL;     /* a link can be megabytes long */
    char *text = less ? g_strconcat(less, "...", NULL) : NULL;
    gtk_label_set_text(GTK_LABEL(B.status), text ? text : msg);
    g_free(text);
    g_free(less);
    gtk_widget_show(B.status);
    if (B.status_timer) g_source_remove(B.status_timer);
    B.status_timer = seconds ? g_timeout_add_seconds(seconds, status_clear, NULL) : 0;
}

static long meminfo_mb(const char *key);

static long total_ram_mb(void) {
    static long ram;                    /* it does not change while running */
    if (!ram) {
        ram = g_getenv("SPARROW_RAM_MB") ? atol(g_getenv("SPARROW_RAM_MB")) /* testing */
                                          : meminfo_mb("MemTotal:");
        if (ram <= 0) ram = 1024;
    }
    return ram;
}

static int auto_tabs(void) {
    long ram = total_ram_mb();
    return ram <= 768 ? 1 : ram <= 1536 ? 2 : 4;
}

static long meminfo_mb(const char *key) {
    char *s = NULL;
    long v = -1;
    if (g_file_get_contents("/proc/meminfo", &s, NULL, NULL)) {
        char *p = strstr(s, key);
        if (p) v = atol(p + strlen(key) + 1) / 1024;
        g_free(s);
    }
    return v;
}

/* ---------- search engines ---------- */

typedef struct { const char *group, *id, *name, *url, *about; } Engine;

/* "about" reports what was seen when loading each one in Sparrow. */
static const Engine engines[] = {
    { "Privacy-focused", "ddg-lite", "DuckDuckGo Lite",
      "https://lite.duckduckgo.com/lite/?q=%s",
      "Plain text results, the lightest of all. Works without JavaScript. The default." },
    { NULL, "ddg-html", "DuckDuckGo HTML", "https://html.duckduckgo.com/html/?q=%s",
      "Simple results, nearly as light as Lite. Works without JavaScript." },
    { NULL, "ddg-noai", "DuckDuckGo No AI", "https://noai.duckduckgo.com/?q=%s",
      "The full DuckDuckGo with its AI features switched off. Heavier." },
    { NULL, "ddg", "DuckDuckGo", "https://duckduckgo.com/?q=%s",
      "The full site, with its AI features. Heavier." },
    { NULL, "ddg-start", "DuckDuckGo Start", "https://start.duckduckgo.com/?q=%s",
      "Another address of DuckDuckGo. Results looked the same as the full site." },
    { NULL, "ddg-safe", "DuckDuckGo Safe", "https://safe.duckduckgo.com/?q=%s",
      "DuckDuckGo's \"safe\" address, meant for filtered results. Heavier." },
    { NULL, "startpage", "Startpage", "https://www.startpage.com/sp/search?query=%s",
      "Google results passed on anonymously. Needs JavaScript." },
    { NULL, "brave", "Brave Search", "https://search.brave.com/search?q=%s",
      "Brave's own index. Works without JavaScript." },
    { NULL, "mojeek", "Mojeek", "https://www.mojeek.com/search?q=%s",
      "Independent index. Needs JavaScript; may ask you to prove you are not a robot." },
    { NULL, "swisscows", "Swisscows", "https://swisscows.com/en/web?query=%s",
      "Family-filtered results. Shows an offer of a paid plan that can be cancelled." },
    { NULL, "metager", "MetaGer (paid key)", "https://metager.org/meta/meta.ger3?eingabe=%s",
      "Open source. Asks for a paid key before showing results." },
    { NULL, "kagi", "Kagi (paid account)", "https://kagi.com/search?q=%s",
      "No advertising; a paid service. Needs JavaScript." },
    { "Small web", "wiby", "Wiby", "https://wiby.me/?q=%s",
      "Searches a hand-picked index of small, old-style personal sites. About 190 MB in use; "
      "works without JavaScript. Few results, but no ads and no commercial sites." },
    { NULL, "frogfind", "FrogFind", "https://frogfind.com/?q=%s",
      "Made for old computers: plain results, and pages opened from it are cut down to text "
      "by its own proxy. Sparrow introduces itself to FrogFind as an old browser, because "
      "it shows no search box to modern ones. Mostly news and reference sites." },
    { NULL, "marginalia", "Marginalia", "https://marginalia-search.com/search?query=%s",
      "Finds small, independent and non-commercial sites; ignores most of the big web. "
      "About 220 MB in use; works without JavaScript." },
    { NULL, "teclis", "Teclis (Kagi small web)", "https://teclis.com/?q=%s",
      "Kagi's free index of non-commercial, text-rich sites. The page is small but its script "
      "is busy: about 370 MB in use while it shows results, the heaviest of this group." },
    { NULL, "searchmysite", "Search My Site", "https://searchmysite.net/search/?q=%s",
      "Searches only personal sites and blogs that their owners submitted. About 230 MB in use." },
    { NULL, "mwmbl", "Mwmbl", "https://mwmbl.org/?q=%s",
      "A community-run, open source search engine. About 290 MB in use." },
    { "Popular", "google", "Google", "https://www.google.com/search?q=%s",
      "The heaviest page tested, about three times DuckDuckGo Lite. Needs JavaScript." },
    { NULL, "google-web", "Google, web results only",
      "https://www.google.com/search?udm=14&q=%s",
      "Google without AI summaries and panels. Needs JavaScript; may ask for a robot check." },
    { NULL, "bing", "Bing", "https://www.bing.com/search?q=%s", "Works without JavaScript." },
    { NULL, "yahoo", "Yahoo", "https://search.yahoo.com/search?p=%s",
      "Works without JavaScript." },
    { NULL, "ecosia", "Ecosia", "https://www.ecosia.org/search?q=%s",
      "Funds tree planting. Needs JavaScript and shows a cookie notice." },
    { NULL, "yandex", "Yandex", "https://yandex.com/search/?text=%s",
      "Needs JavaScript; may ask you to prove you are not a robot." },
    { "Other", "custom", "Custom address", NULL,
      "Enter an address below; %s is replaced by what you type." },
};

static const Engine *engine_by_id(const char *id) {
    for (guint i = 0; i < G_N_ELEMENTS(engines); i++)
        if (g_strcmp0(engines[i].id, id) == 0) return &engines[i];
    return NULL;
}

static const Engine *current_engine(void) {
    char *id = g_key_file_get_string(B.cfg, "browser", "search-engine", NULL);
    const Engine *e = engine_by_id(id);
    g_free(id);
    if (!e) {   /* settings from before there was a list: a typed address wins */
        char *url = cfg_str("search", "");
        e = engine_by_id(*url && !g_str_equal(url, engines[0].url) ? "custom" : "ddg-lite");
        g_free(url);
    }
    return e;
}

static char *search_template(void) {
    const Engine *e = current_engine();
    if (e->url) return g_strdup(e->url);
    char *own = g_strstrip(cfg_str("search", engines[0].url));
    if (g_regex_match_simple("^[a-z0-9-]+(\\.[a-z0-9-]+)+(:[0-9]+)?[/?]", own, G_REGEX_CASELESS, 0)) {
        char *full = g_strconcat("https://", own, NULL);       /* typed without it */
        g_free(own);
        own = full;
    }
    if (g_ascii_strncasecmp(own, "https://", 8) && g_ascii_strncasecmp(own, "http://", 7)) {
        g_free(own);            /* only a web address can be a search engine */
        return g_strdup(engines[0].url);
    }
    return own;
}

static Tab *current_tab(void) {
    if (!B.win) return NULL;
    int n = gtk_notebook_get_current_page(GTK_NOTEBOOK(B.book));
    if (n < 0) return NULL;
    GtkWidget *w = gtk_notebook_get_nth_page(GTK_NOTEBOOK(B.book), n);
    return g_object_get_data(G_OBJECT(w), "tab");
}

/* A computer on the local network: routers and the like rarely have https. */
static gboolean local_address(const char *s) {
    unsigned a, b;
    if (g_ascii_strncasecmp(s, "localhost", 9) == 0 &&
        strchr(":/?#", s[9])) return TRUE;      /* or nothing more */
    char *host = g_strndup(s, strcspn(s, ":/?#"));
    gboolean numeric = *host && strspn(host, "0123456789.") == strlen(host);
    gboolean local = numeric && sscanf(host, "%u.%u", &a, &b) == 2 &&
        (a == 10 || a == 127 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31) ||
         (a == 169 && b == 254));
    local = local || g_str_has_suffix(host, ".local") || g_str_has_suffix(host, ".lan");
    g_free(host);
    return local;
}

static gboolean allowed_scheme(const char *s) {
    const char *scheme = g_uri_peek_scheme(s);
    static const char *const ok[] = { "http", "https", "file", "data", "about", "sparrow", NULL };
    return scheme && g_strv_contains(ok, scheme);
}

#include "graphics.h"
#include "bangs.h"

/* Turn what was typed into a URL or a search. */
static char *search_url(const char *words) {
    char *bang = bang_url(words);
    if (bang) return bang;
    char *tmpl = search_template();
    char *q = g_uri_escape_string(words, NULL, FALSE);
    char **parts = g_strsplit(tmpl, "%s", 2);
    char *out = g_strconcat(parts[0], q, parts[1] ? parts[1] : "", NULL);
    g_strfreev(parts);
    g_free(q);
    g_free(tmpl);
    return out;
}

/* ---------- cleaning addresses ---------- */

static char *clean_text;        /* the rules, as read; NULL: only the built-in ones */

static void load_clean_rules(void) {
    char *dir = g_path_get_dirname(B.self);
    char *places[] = {          /* updated lists, then those shipped with Sparrow */
        g_build_filename(B.filterdir, "clean.rules", NULL),
        g_build_filename(dir, "filters", "clean.rules", NULL),
        g_build_filename(dir, "..", "share", "sparrow", "filters", "clean.rules", NULL) };
    g_clear_pointer(&clean_text, g_free);
    for (guint i = 0; i < G_N_ELEMENTS(places); i++) {
        if (!clean_text) g_file_get_contents(places[i], &clean_text, NULL, NULL);
        g_free(places[i]);
    }
    if (clean_text && !g_utf8_validate(clean_text, -1, NULL))
        g_clear_pointer(&clean_text, g_free);
    clean_load(clean_text);
    g_free(dir);
}

static char *clean_off_hosts(void) {
    if (!cfg_bool("clean-urls", TRUE)) return g_strdup("*");
    GString *off = g_string_new(NULL);
    char **host = g_key_file_get_groups(B.sites, NULL);
    for (int i = 0; host[i]; i++)
        if (!site_get(host[i], "clean", TRUE)) {
            g_string_append_printf(off, "%s\n", host[i]);
            if (g_str_equal(host[i], "www.youtube.com"))    /* see settings_host() */
                g_string_append(off, "youtube.com\nm.youtube.com\nmusic.youtube.com\n");
        }
    g_strfreev(host);
    return g_string_free(off, FALSE);
}

/* Tells this process and every page process which sites to leave alone. */
/* A message for the page extensions of normal and private tabs alike. */
static void send_to_extensions(const char *name, GVariant *v) {
    g_variant_ref_sink(v);
    WebKitWebContext *all[] = { B.ctx, B.pctx };
    for (int i = 0; i < 2; i++)
        if (all[i])
            webkit_web_context_send_message_to_all_extensions(all[i],
                webkit_user_message_new(name, v));
    g_variant_unref(v);
}

static void push_clean(void) {
    char *off = clean_off_hosts();
    clean_set_off(off);
    send_to_extensions("clean-off", g_variant_new_string(off));
    g_free(off);
}

/* Which sites are in slow-connection mode ("*": all but those listed in off). */
static void bandwidth_hosts(char **on, char **off) {
    GString *yes = g_string_new(NULL), *no = g_string_new(NULL);
    if (cfg_bool("low-bandwidth", FALSE)) g_string_append(yes, "*\n");
    char **host = g_key_file_get_groups(B.sites, NULL);
    for (int i = 0; host[i]; i++) {
        if (!g_key_file_has_key(B.sites, host[i], "slow", NULL)) continue;
        GString *to = g_key_file_get_boolean(B.sites, host[i], "slow", NULL) ? yes : no;
        g_string_append_printf(to, "%s\n", host[i]);
        if (g_str_equal(host[i], "www.youtube.com"))
            g_string_append(to, "youtube.com\nm.youtube.com\nmusic.youtube.com\n");
    }
    g_strfreev(host);
    *on = g_string_free(yes, FALSE);
    *off = g_string_free(no, FALSE);
}

/* The picture mode of every site that has its own, and of all others ("*"), as the page
 * extension needs it for requests made before a page's script can answer. */
static char *image_modes_table(void) {
    GString *s = g_string_new(NULL);
    int def = cfg_bool("low-bandwidth", FALSE) ? IMG_NONE : global_images();
    g_string_append_printf(s, "*=%s\n", image_modes[B.extdir ? def : IMG_SHOW]);
    char **host = g_key_file_get_groups(B.sites, NULL);
    for (int i = 0; host[i]; i++)
        if (g_key_file_has_key(B.sites, host[i], "image-mode", NULL) ||
            g_key_file_has_key(B.sites, host[i], "slow", NULL))
            g_string_append_printf(s, "%s=%s\n", host[i], image_modes[site_images(host[i])]);
    g_strfreev(host);
    return g_string_free(s, FALSE);
}

/* Sites left on http: "*" when the mode is off, else those switched off or allowed. */
static char *https_off_hosts(void) {
    if (!cfg_bool("https-only", TRUE)) return g_strdup("*");
    GString *off = g_string_new(NULL);
    char **host = g_key_file_get_groups(B.sites, NULL);
    for (int i = 0; host[i]; i++)
        if (g_key_file_has_key(B.sites, host[i], "https-only", NULL) &&
            !g_key_file_get_boolean(B.sites, host[i], "https-only", NULL))
            g_string_append_printf(off, "%s\n", host[i]);
    g_strfreev(host);
    GHashTableIter it;
    gpointer k;
    g_hash_table_iter_init(&it, B.http_ok);
    while (g_hash_table_iter_next(&it, &k, NULL)) g_string_append_printf(off, "%s\n", (char *)k);
    return g_string_free(off, FALSE);
}

/* Whether a site is being kept to https. */
static gboolean secure_only_for(const char *host) {
    return host && cfg_bool("https-only", TRUE) && site_get(host, "https-only", TRUE) &&
           !https_exempt_host(host) && !g_hash_table_contains(B.http_ok, host);
}

/* Sites that do not get the signal: "*" for none at all. */
static char *gpc_off_hosts(void) {
    if (!cfg_bool("gpc", TRUE)) return g_strdup("*");
    GString *off = g_string_new(NULL);
    char **host = g_key_file_get_groups(B.sites, NULL);
    for (int i = 0; host[i]; i++) {
        if (!g_key_file_has_key(B.sites, host[i], "gpc", NULL) ||
            g_key_file_get_boolean(B.sites, host[i], "gpc", NULL)) continue;
        g_string_append_printf(off, "%s\n", host[i]);
        if (g_str_equal(host[i], "www.youtube.com"))
            g_string_append(off, "youtube.com\nm.youtube.com\nmusic.youtube.com\n");
    }
    g_strfreev(host);
    return g_string_free(off, FALSE);
}

/* Whatever is in the page cache was loaded under the rules of that day. The engine checks
 * a cached file with its server again when a page is revisited, and cannot be stopped from
 * doing so by a blocking rule, so a stricter rule (blocking switched on, pictures held back,
 * new block lists) must start from an empty cache. */
static void purge_cache(void) {
    if (!B.ctx) return;
    webkit_website_data_manager_clear(webkit_web_context_get_website_data_manager(B.ctx),
        WEBKIT_WEBSITE_DATA_DISK_CACHE | WEBKIT_WEBSITE_DATA_MEMORY_CACHE, 0, NULL, NULL, NULL);
}

/* "page-cache": off keeps nothing between visits (the engine's document viewer setting),
 * small (the default) the middle setting, full the browser setting. Slow-connection mode needs the
 * full one. Without a cache every revisit downloads the page's files again. */
static void set_cache_model(void) {
    char *level = cfg_str("page-cache", "small");
    WebKitCacheModel model = WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER;
    if (cfg_bool("low-bandwidth", FALSE) || g_str_equal(level, "full"))
        model = WEBKIT_CACHE_MODEL_WEB_BROWSER;
    else if (g_str_equal(level, "small"))
        model = WEBKIT_CACHE_MODEL_DOCUMENT_BROWSER;
    if (B.tuning || model != WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER)
        webkit_web_context_set_cache_model(B.ctx, model);
    g_free(level);
}

static void push_bandwidth(void) {
    char *on, *off;
    bandwidth_hosts(&on, &off);
    if (B.ctx) {
        send_to_extensions("bandwidth", g_variant_new("(ss)", on, off));
        char *gpc = gpc_off_hosts(), *secure = https_off_hosts(), *pictures = image_modes_table();
        send_to_extensions("image-modes", g_variant_new_string(pictures));
        g_free(pictures);
        send_to_extensions("gpc-off", g_variant_new_string(gpc));
        send_to_extensions("https-off", g_variant_new_string(secure));
        g_free(gpc);
        g_free(secure);
        set_cache_model();
    }
    g_free(on);
    g_free(off);
}

static void on_init_extensions(WebKitWebContext *c, gpointer d) {
    char *off = clean_off_hosts(), *on, *slow_off, *gpc = gpc_off_hosts(), *secure = https_off_hosts();
    char *pictures = image_modes_table();
    bandwidth_hosts(&on, &slow_off);
    webkit_web_context_set_web_extensions_initialization_user_data(c,
        g_variant_new("(sssssss)", clean_text ? clean_text : "", off, on, slow_off, gpc, secure,
                      pictures));
    g_free(pictures);
    g_free(secure);
    g_free(gpc);
    g_free(off);
    g_free(on);
    g_free(slow_off);
}

/* A link the user is opening or copying: redirect links are followed through and
 * tracking parts removed. Whoever loads the result loads it as a new page, so a
 * dangerous target is still caught. */
static char *link_for(const char *uri, const char *from) {
    char *now = g_strdup(uri);
    if (!B.extdir || strlen(uri) > 20000 || clean_skips(uri) || (from && clean_skips(from))) return now;
    for (int i = 0; i < 3; i++) {
        char *to = clean_unwrap(now);
        if (!to) break;
        g_free(now);
        now = to;
    }
    char *less = clean_strip(now);
    if (less) { g_free(now); now = less; }
    return now;
}

/* "https://example.org/my file.html": pasted with its spaces, still an address and nothing
 * to tell a search engine. A space before the path means words. */
static gboolean spaced_address(const char *s) {
    size_t n = g_ascii_strncasecmp(s, "https://", 8) == 0 ? 8
             : g_ascii_strncasecmp(s, "http://", 7) == 0 ? 7 : 0;
    if (!n || !strchr(s, ' ')) return FALSE;
    /* "https://name:my password@host/": never a search either */
    if (g_strrstr_len(s + n, strcspn(s + n, "/?#"), "@")) return TRUE;
    size_t host = strcspn(s + n, "/?# ");
    return host && s[n + host] && s[n + host] != ' ';
}

/* What follows "name:password@", which must never go to a search engine; else s itself. */
static const char *after_login(const char *s) {
    size_t n = strcspn(s, "/?#");
    const char *at = g_strrstr_len(s, n, "@"), *colon = memchr(s, ':', n);
    return at && colon && colon > s && colon < at && at[1] ? at + 1 : s;
}

/* "nas:8080", "router/", "[::1]:8080": names and numbers of the local network. */
static gboolean bare_host(const char *s) {
    if (*s == '[') {
        const char *end = strchr(s, ']');
        char *ip = end ? g_strndup(s + 1, end - s - 1) : NULL;
        gboolean yes = ip && g_hostname_is_ip_address(ip) && (!end[1] || strchr(":/?#", end[1]));
        g_free(ip);
        return yes;
    }
    size_t n = 0;
    while (g_ascii_isalnum(s[n]) || s[n] == '-') n++;
    if (!n || strspn(s, "0123456789") == n) return FALSE;      /* "12:30" is a time */
    if (s[n] == '/') return !s[n + 1];
    size_t digits = s[n] == ':' ? strspn(s + n + 1, "0123456789") : 0;
    return digits && digits <= 5 && (!s[n + 1 + digits] || strchr("/?#", s[n + 1 + digits]));
}

/* A full path, typed or pasted; NULL if it is not one. Its first folder being there is
 * enough: a mistyped path is told to be missing, not looked for on the network. */
static char *file_address(const char *s) {
    if (*s != '/' || s[1] == '/') return NULL;
    char *top = g_strndup(s, 1 + strcspn(s + 1, "/"));
    gboolean path = g_file_test(top, G_FILE_TEST_EXISTS);
    g_free(top);
    return path ? g_filename_to_uri(s, NULL, NULL) : NULL;
}

/* "ftp://x", but not "example.org/?next=https://x". */
static gboolean has_scheme(const char *s) {
    return g_str_has_prefix(s + strcspn(s, ":/?#"), "://");
}

static char *resolve_input(const char *in) {
    /* Browsers ignore tabs and line breaks inside addresses, so remove them
     * before looking at what kind of address this is. */
    char *utf8 = g_utf8_make_valid(in, -1);
    GString *clean = g_string_new(NULL);
    for (const char *p = utf8; *p; p++)
        if ((unsigned char)*p >= 32 && *p != 127) g_string_append_c(clean, *p);
    g_free(utf8);
    char *s = g_strstrip(g_string_free(clean, FALSE));
    char *out;
    if (!*s) {
        out = g_strdup("sparrow:home");
    } else if (g_ascii_strncasecmp(s, "javascript:", 11) == 0 ||
               g_ascii_strncasecmp(s, "vbscript:", 9) == 0) {
        out = g_strdup("sparrow:home");
    } else if (has_scheme(s) && !strchr(s, ' ') && !allowed_scheme(s)) {
        out = g_strdup("sparrow:home");
    } else if (g_ascii_strncasecmp(s, "sparrow:", 8) == 0) {
        size_t n = strcspn(s, "?#");
        char *name = g_ascii_strdown(s, n);
        out = g_strconcat(name, s + n, NULL);
        g_free(name);
    } else if ((out = file_address(s))) {
        /* done */
    } else if ((has_scheme(s) && !strchr(s, ' ')) || g_str_has_prefix(s, "about:") ||
               g_str_has_prefix(s, "data:") || g_str_has_prefix(s, "mailto:") || g_str_has_prefix(s, "tel:") ||
               g_str_has_prefix(s, "file:")) {
        out = g_strdup(s);
    } else if (spaced_address(s)) {
        char **parts = g_strsplit(s, " ", -1);
        out = g_strjoinv("%20", parts);
        g_strfreev(parts);
    } else if (!strchr(s, ' ') && (local_address(after_login(s)) || bare_host(after_login(s)))) {
        out = g_strconcat("http://", s, NULL);
    } else if (!strchr(s, ' ') && strchr(s, '.') && s[0] != '.' && s[strlen(s) - 1] != '.' &&
               (!strchr(s, '@') || (strchr(s, '/') && strchr(s, '/') < strchr(s, '@')) ||
                after_login(s) != s)) {
        /* an e-mail address is searched for, not opened as user@host */
        out = g_strconcat("https://", s, NULL);
    } else {
        out = search_url(s);
    }
    g_free(s);
    return out;
}

static char *home_address(void) {
    char *set = cfg_str("homepage", "sparrow:home"), *r = resolve_input(set);
    g_free(set);
    return r;
}

/* ---------- internal pages ---------- */

#include "bookmarks.h"

static void bookmark_li(const char *uri, const char *title, void *d) {
    char *host = host_of(uri), *h;
    if (allowed_scheme(uri))
        h = g_markup_printf_escaped("<li><a href=\"%s\">%s</a><br><small>%s</small></li>",
                                    uri, *title ? title : uri, host ? host : "");
    else        /* a script would run in this page of Sparrow's own */
        h = g_markup_printf_escaped("<li>%s<br><small>Sparrow does not open this kind of address</small></li>",
                                    *title ? title : uri);
    g_free(host);
    g_string_append(d, h);
    g_free(h);
}

static void bench_page(GString *s);

/* sparrow:about: what Sparrow is, what it runs on (worth copying into a problem report),
 * where it keeps its data, and whose work it uses. */
#ifndef SPARROW_VERSION
#define SPARROW_VERSION "0.1.6"
#endif

static void about_row(GString *s, const char *name, const char *value) {
    char *v = g_markup_escape_text(value ? value : "unknown", -1);
    g_string_append_printf(s, "<tr><th>%s</th><td>%s</td></tr>", name, v);
    g_free(v);
}

static void about_page(GString *s) {
    g_string_append(s,
        "<!doctype html><meta charset=utf-8><title>About Sparrow</title>"
        "<meta name=viewport content='width=device-width'>"
        "<style>body{font:16px sans-serif;max-width:36em;margin:3em auto;padding:0 1em;line-height:1.4}"
        "small,.dim{color:#777}table{border-collapse:collapse;width:100%}"
        "th,td{text-align:left;vertical-align:top;padding:.25em .6em .25em 0}"
        "th{font-weight:normal;color:#777;white-space:nowrap;width:1%}td{word-break:break-word}"
        "h2{display:flex;align-items:center;gap:.3em;margin-bottom:.2em}"
        "@media(prefers-color-scheme:dark){:root{color-scheme:dark}"
        "body{background:#1b1d1f;color:#d6d3cd}a{color:#8ab4f8}small,.dim,th{color:#999}}</style><h2>");
    char *bird = sparrow_svg(56);
    g_string_append(s, bird);
    g_free(bird);
    g_string_append(s, " Sparrow Browser</h2><p class=dim>Version " SPARROW_VERSION " &middot; "
        "<a href='https://github.com/ChloeZoey/sparrow-browser'>github.com/ChloeZoey/sparrow-browser</a></p>");
    char *newer = newer_version();
    if (newer) g_string_append_printf(s, "<p><b>Sparrow %s is out:</b> <a href='https://github.com/ChloeZoey/"
                                      "sparrow-browser/releases/tag/v%s'>what is new</a></p>", newer, newer);
    g_free(newer);
    g_string_append(s, "<p>A small web browser for old computers and phones. It is not a new engine: it is a "
        "thin program on top of your system's WebKitGTK, so security fixes for the engine "
        "arrive with your normal system updates. <b>Keep the system updated</b>, especially "
        "if you use Sparrow for banking.</p>"
        "<p><a href='sparrow:home'>Start page</a> &middot; <a href='sparrow:portal'>Light web "
        "portal</a> &middot; <a href='sparrow:bangs'>Search shortcuts</a></p>"
        "<h3>Running on</h3><table>");

    char *v = g_strdup_printf("WebKitGTK %u.%u.%u", webkit_get_major_version(), webkit_get_minor_version(),
                              webkit_get_micro_version());
    about_row(s, "Engine", v);
    g_free(v);
    v = g_strdup_printf("GTK %u.%u.%u, libsoup %u.%u.%u, GLib %u.%u.%u",
                        gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version(),
                        soup_get_major_version(), soup_get_minor_version(), soup_get_micro_version(),
                        glib_major_version, glib_minor_version, glib_micro_version);
    about_row(s, "Toolkit", v);
    g_free(v);
    char *os = g_get_os_info(G_OS_INFO_KEY_PRETTY_NAME);
    struct utsname u;
    v = uname(&u) == 0 ? g_strdup_printf("%s (%s, Linux %s)", os ? os : "Linux", u.machine, u.release)
                       : g_strdup(os);
    about_row(s, "System", v);
    g_free(v);
    g_free(os);
    if ((v = board_name())) about_row(s, "Computer", v);
    g_free(v);
    v = g_strdup_printf("%ld MB", total_ram_mb());
    about_row(s, "Memory", v);
    g_free(v);
    GdkDisplay *dpy = gdk_display_get_default();
    v = g_strdup_printf("%s, %s layout", dpy && g_str_has_prefix(G_OBJECT_TYPE_NAME(dpy), "GdkWayland")
                        ? "Wayland" : "X11", C.on ? "phone" : "wide");
    about_row(s, "Screen", v);
    g_free(v);
    about_row(s, "Drawing", B.gpu ? "graphics card" : "processor (graphics card off)");
    about_row(s, "Sandbox", B.ctx && webkit_web_context_get_sandbox_enabled(B.ctx)
                            ? "on: pages cannot read your files" : "off");
    g_string_append(s, "</table><p><small>When reporting a problem, these lines help. Check them "
                       "for anything private first.</small></p><h3>Your data</h3><table>");
    char *dir = g_build_filename(g_get_user_config_dir(), "sparrow", NULL);
    about_row(s, "Settings", dir);
    g_free(dir);
    dir = g_build_filename(g_get_user_data_dir(), "sparrow", NULL);
    about_row(s, "Bookmarks and other data", dir);
    g_free(dir);
    dir = g_build_filename(g_get_user_cache_dir(), "sparrow", NULL);
    about_row(s, "Cache (safe to delete)", dir);
    g_free(dir);
    g_string_append(s, "</table>"
        "<h3>Thanks</h3><p>Sparrow uses the work of others:</p><ul>"
        "<li><a href='https://webkitgtk.org/'>WebKitGTK</a>, the engine that draws the pages, and "
        "GTK, the toolkit of the window.</li>"
        "<li>EasyList and EasyPrivacy (<a href='https://easylist.to/'>easylist.to</a>), GPL 3 / "
        "CC BY-SA 3.0, and Fanboy's Annoyance List, CC BY 3.0: the block lists.</li>"
        "<li>The <a href='https://gitlab.com/ClearURLs/Rules'>ClearURLs</a> rules, LGPL 3: "
        "address cleaning.</li>"
        "<li>Mozilla Readability 0.6.0, Apache-2.0: the simple view.</li>"
        "<li><a href='https://mpv.io/'>mpv</a> and yt-dlp, when you play a video in the video "
        "player.</li></ul>"
        "<p>The sparrow picture was drawn for this project.</p>"
        "<h3>License</h3><p>Sparrow Browser is free software: you can share and change it under the "
        "<a href='https://www.gnu.org/licenses/gpl-3.0.html'>GNU General Public License</a>, "
        "version 3 or (at your option) any later version. It comes with no warranty. The parts "
        "above keep their own licenses.</p>");
}

static void on_internal_page(WebKitURISchemeRequest *req, gpointer d) {
    /* The start page lists bookmarks and the results page the processor: a web
     * page must not be able to fetch or frame either. */
    WebKitWebView *asker = webkit_uri_scheme_request_get_web_view(req);
    const char *from = asker ? webkit_web_view_get_uri(asker) : NULL;
    if (!from || !g_str_has_prefix(from, "sparrow:")) {
        GError *e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                                        "Only Sparrow can open its own pages");
        webkit_uri_scheme_request_finish_error(req, e);
        g_error_free(e);
        return;
    }
    if (g_str_equal(webkit_uri_scheme_request_get_uri(req), "sparrow:benchmark")) {
        GString *page = g_string_new(NULL);
        bench_page(page);
        gsize n = page->len;
        GInputStream *in = g_memory_input_stream_new_from_data(g_string_free(page, FALSE), n, g_free);
        webkit_uri_scheme_request_finish(req, in, n, "text/html");
        g_object_unref(in);
        return;
    }
    if (g_str_equal(webkit_uri_scheme_request_get_uri(req), "sparrow:about")) {
        GString *page = g_string_new(NULL);
        about_page(page);
        gsize n = page->len;
        GInputStream *in = g_memory_input_stream_new_from_data(g_string_free(page, FALSE), n, g_free);
        webkit_uri_scheme_request_finish(req, in, n, "text/html");
        g_object_unref(in);
        return;
    }
    if (g_str_equal(webkit_uri_scheme_request_get_uri(req), "sparrow:bangs")) {
        GString *page = g_string_new(NULL);
        bangs_page(page);
        gsize n = page->len;
        GInputStream *in = g_memory_input_stream_new_from_data(g_string_free(page, FALSE), n, g_free);
        webkit_uri_scheme_request_finish(req, in, n, "text/html");
        g_object_unref(in);
        return;
    }
    if (g_str_equal(webkit_uri_scheme_request_get_uri(req), "sparrow:portal")) {
        gsize n = sizeof portal_html - 1;
        GInputStream *in = g_memory_input_stream_new_from_data(portal_html, n, NULL);
        webkit_uri_scheme_request_finish(req, in, n, "text/html");
        g_object_unref(in);
        return;
    }
    GString *s = g_string_new(
        "<!doctype html><meta charset=utf-8><title>Start</title>"
        "<meta name=viewport content='width=device-width'>"
        "<style>body{font:16px sans-serif;max-width:36em;margin:3em auto;padding:0 1em}"
        "li{margin:.7em 0}small{color:#777}@media(prefers-color-scheme:dark){:root{color-scheme:dark}small{color:#999}"
        "body{background:#1b1d1f;color:#d6d3cd}a{color:#8ab4f8}}"
        "h2{display:flex;align-items:center;gap:.3em}</style><h2>");
    char *bird = sparrow_svg(56);
    g_string_append(s, bird);
    g_free(bird);
    g_string_append(s, " Sparrow</h2>"
        "<p>Type an address or a search in the bar above.</p>"
        "<p><a href='sparrow:portal'>Light web portal</a> &ndash; fast sites, light versions of busy "
        "sites, and lighter programs to use instead of web apps.</p>");
    if (asker && B.pctx && webkit_web_view_get_context(asker) == B.pctx)
        g_string_append(s, "<p style='border-left:4px solid #8e6cc4;padding:.2em .8em'><b>This is a "
            "private tab.</b> Sparrow keeps no cookies, cache, history or tabs from it: they "
            "are gone when the last private tab closes. Sites still see you, your provider "
            "still sees where you go, and files you download stay on this computer.</p>");
    g_string_append(s, "<h3>Favorites</h3><ul>");
    gsize before = s->len;
    GPtrArray *marks = bm_load();
    for (guint i = 0; i < marks->len; i++) {
        Bm *m = marks->pdata[i];
        if (m->fav) bookmark_li(m->uri, m->title, s);
    }
    if (s->len == before)
        g_string_append(s, "<li>No favorites yet. Press Ctrl+D on a page and tick Favorite.</li>");
    g_string_append(s, "</ul>");
    g_string_append_printf(s, "<p><a href='sparrow:bookmarks'>All bookmarks (%u)</a></p>", marks->len);
    g_string_append(s, "<p><small><a href='sparrow:about'>About Sparrow</a></small></p>");
    g_ptr_array_unref(marks);
    gsize len = s->len;
    GInputStream *in = g_memory_input_stream_new_from_data(g_string_free(s, FALSE), len, g_free);
    webkit_uri_scheme_request_finish(req, in, len, "text/html");
    g_object_unref(in);
}

/* ---------- per-site policy and ad blocking ---------- */

static int mode_from(const char *s, int def) {
    for (int i = 0; s && i < IMG_MODES; i++)
        if (g_str_equal(s, image_modes[i])) return i;
    return def;
}

static int global_images(void) {
    char *s = cfg_str("images", "show");
    int m = mode_from(s, g_str_equal(s, "false") ? IMG_NONE : IMG_SHOW);
    g_free(s);
    return m;
}

/* Slow-connection mode: on for all sites, or per site. */
static gboolean slow_for(const char *host) {
    return site_get(host, "slow", cfg_bool("low-bandwidth", FALSE));
}

static int site_images(const char *host) {
    char *s = host ? g_key_file_get_string(B.sites, settings_host(host), "image-mode", NULL) : NULL;
    int m = mode_from(s, global_images());
    if (!s && host && slow_for(host)) m = IMG_NONE;         /* every image waits for a click */
    g_free(s);
    return B.extdir ? m : IMG_SHOW;
}

/* Options under [memory] trade features or speed for RAM; all default to off. */
static gboolean mem_opt(const char *key) {
    return g_key_file_get_boolean(B.cfg, "memory", key, NULL);
}

static gboolean pause_wanted(void) {
    return !g_key_file_has_key(B.cfg, "memory", "pause-heavy-pages", NULL) || mem_opt("pause-heavy-pages");
}

static gboolean is_youtube(const char *host) {
    return host && (g_str_equal(host, "youtube.com") || g_str_has_suffix(host, ".youtube.com"));
}

static gboolean site_light(const char *host) {
    return B.lightdir && host &&
           site_get(host, "light", cfg_bool("light-all", FALSE) ||
                            (is_youtube(host) && cfg_bool("light-youtube", FALSE)));
}

/* A site's own choice wins over the setting for all sites, in both directions. */
static gboolean dark_for(const char *host) {
    return site_get(host, "dark", cfg_bool("dark", FALSE));
}

/* Whether pages without a dark theme get their colours inverted. */
static gboolean invert_all(void) {
    return cfg_bool("dark", FALSE) && cfg_bool("dark-invert", TRUE);
}

/* Replace the page scripts and style sheets; used from the next document on. */
static void install_content(Tab *t, int images, gboolean placeholders, int dark, gboolean gpc) {
    WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(t->view);
    webkit_user_content_manager_remove_all_scripts(m);
    webkit_user_content_manager_remove_all_style_sheets(m);
    webkit_user_content_manager_add_script(m, B.input_script);
    if (images) webkit_user_content_manager_add_script(m, B.image_script[images]);
    if (placeholders) webkit_user_content_manager_add_script(m, B.frames_script);
    if (B.backdrop_css) webkit_user_content_manager_add_style_sheet(m, B.backdrop_css);
    if (dark == DARK_AUTO) webkit_user_content_manager_add_script(m, B.dark_script);
    if (dark) webkit_user_content_manager_add_style_sheet(m, B.dark_css);
    if (gpc) webkit_user_content_manager_add_script(m, B.gpc_script);
    t->gpc_on = gpc;
    t->prefetch_on = t->prefetch_want;
    if (t->prefetch_on) webkit_user_content_manager_add_script(m, B.prefetch_script);
    t->yt_on = t->yt_want;
    if (t->yt_on) {
        webkit_user_content_manager_add_script(m, B.youtube_script);
        webkit_user_content_manager_add_style_sheet(m, B.youtube_css);
    }
    t->scroll_on = cfg_bool("autoscroll", TRUE);
    if (t->scroll_on) webkit_user_content_manager_add_script(m, B.autoscroll_script);
    t->images = images;
    t->frames_script_on = placeholders;
    t->dark_on = dark;
}

/* No white flash between pages in dark mode. */
static void set_view_background(WebKitWebView *v, gboolean dark) {
    GdkRGBA c = { 1, 1, 1, 1 };
    if (dark) c.red = c.green = c.blue = 0.11;
    webkit_web_view_set_background_color(v, &c);
}

static void add_filters(WebKitUserContentManager *m, FilterSet *set) {
    for (guint i = 0; i < set->filters->len; i++)
        webkit_user_content_manager_add_filter(m, set->filters->pdata[i]);
}

/* Apply the settings for the site in uri. Windows opened by a page share
 * settings with their opener, so they simply inherit its policy. */
#if WEBKIT_CHECK_VERSION(2, 42, 0)
static void set_feature(WebKitSettings *s, const char *name, gboolean on) {
    WebKitFeatureList *list = webkit_settings_get_all_features();
    for (gsize i = 0; i < webkit_feature_list_get_length(list); i++) {
        WebKitFeature *f = webkit_feature_list_get(list, i);
        if (g_str_equal(webkit_feature_get_identifier(f), name))
            webkit_settings_set_feature_enabled(s, f, on);
    }
    webkit_feature_list_unref(list);
}
#endif

static void apply_site(Tab *t, const char *uri) {
    if (!t->view || t->opener) return;
    char *host = host_of(uri);
    if (!host) {
        /* about:, data:, local files: keep the policy, but follow dark mode. */
        t->yt_want = t->prefetch_want = FALSE;
        /* ...and not the last site's simple view or "no JavaScript", which cannot be
         * switched off from here. The filters go too; the next site puts its own back. */
        gboolean js = cfg_bool("javascript", TRUE);
        WebKitSettings *own = webkit_web_view_get_settings(t->view);
        if (webkit_settings_get_enable_javascript_markup(own) != js)
            webkit_settings_set_enable_javascript_markup(own, js);
        t->light = FALSE;
        if (t->noscripts_on) {
            webkit_user_content_manager_remove_all_filters(
                webkit_web_view_get_user_content_manager(t->view));
            t->ads_on = t->annoy_on = t->custom_on = t->lite_on = FALSE;
            t->frames_on = t->scripts3_on = t->noscripts_on = FALSE;
        }
        if (invert_all() != (t->dark_on != DARK_NONE))
            install_content(t, t->images, t->frames_script_on,
                            invert_all() ? DARK_AUTO : DARK_NONE, t->gpc_on);
        set_view_background(t->view, cfg_bool("dark", FALSE));
        return;
    }

    WebKitSettings *s = webkit_web_view_get_settings(t->view);
    t->light = site_light(host);
#if WEBKIT_CHECK_VERSION(2, 42, 0)
    /* A service worker left by an earlier visit can answer for the site with a
     * page that lacks the content the light view is built from. */
    if (t->light != GPOINTER_TO_INT(g_object_get_data(G_OBJECT(s), "no-workers"))) {
        set_feature(s, "ServiceWorkers", !t->light && !mem_opt("no-background-workers"));
        g_object_set_data(G_OBJECT(s), "no-workers", GINT_TO_POINTER(t->light));
    }
#endif
    gboolean js = site_get(host, "javascript", cfg_bool("javascript", TRUE));
    if (webkit_settings_get_enable_javascript_markup(s) != js)
        webkit_settings_set_enable_javascript_markup(s, js);
    char *def_ua = cfg_str("user-agent", "");
    gboolean vintage = g_str_equal(host, "frogfind.com") || g_str_has_suffix(host, ".frogfind.com");
    const char *ua = vintage ? VINTAGE_UA
                   : site_get(host, "mobile", cfg_bool("mobile", TRUE)) && !t->light ? MOBILE_UA : def_ua;
    const char *old = g_object_get_data(G_OBJECT(s), "ua");     /* s: popups share it */
    if (g_strcmp0(old ? old : "", ua) != 0) {
        webkit_settings_set_user_agent(s, *ua ? ua : NULL);
        g_object_set_data_full(G_OBJECT(s), "ua", g_strdup(ua), g_free);
    }
    g_free(def_ua);

    gboolean ads = B.ads.ready && B.ads.filters->len &&
                   cfg_bool("block-ads", TRUE) && site_get(host, "adblock", TRUE);
    gboolean annoy = B.annoy.ready && B.annoy.filters->len &&
                     cfg_bool("hide-annoyances", FALSE) && site_get(host, "annoyances", TRUE);
    gboolean custom = B.custom.ready && B.custom.filters->len && site_get(host, "adblock", TRUE);
    gboolean slow = slow_for(host);
    gboolean lite = B.lite_filter &&
                    (t->light || site_get(host, "lite", cfg_bool("lite", FALSE) || slow));
    gboolean embeds = site_get(host, "embeds", !(mem_opt("click-frames") || slow));
    gboolean frames = B.frames_filter && !t->frames_shown && (t->light || !embeds);
    gboolean scripts3 = B.scripts3_filter && mem_opt("block-third-party-scripts") &&
                        site_get(host, "third-party-scripts", TRUE);
    /* The light view blocks downloaded scripts instead of switching page
     * scripting off, which would remove the <script> data it reads. */
    gboolean noscripts = t->light && B.noscripts_filter;
    WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(t->view);
    if (ads != t->ads_on || annoy != t->annoy_on || lite != t->lite_on ||
        frames != t->frames_on || scripts3 != t->scripts3_on || noscripts != t->noscripts_on ||
        custom != t->custom_on) {
        webkit_user_content_manager_remove_all_filters(m);
        if (ads) add_filters(m, &B.ads);
        if (annoy) add_filters(m, &B.annoy);
        if (custom) add_filters(m, &B.custom);
        t->custom_on = custom;
        if (lite) webkit_user_content_manager_add_filter(m, B.lite_filter);
        if (frames) webkit_user_content_manager_add_filter(m, B.frames_filter);
        if (scripts3) webkit_user_content_manager_add_filter(m, B.scripts3_filter);
        if (noscripts) webkit_user_content_manager_add_filter(m, B.noscripts_filter);
        t->noscripts_on = noscripts;
        t->ads_on = ads;
        t->annoy_on = annoy;
        t->lite_on = lite;
        t->frames_on = frames;
        t->scripts3_on = scripts3;
    }

    /* Scripts take effect on the next document. */
    t->yt_want = ads && is_youtube(host) && !t->light;
    t->prefetch_want = FALSE;
#if WEBKIT_CHECK_VERSION(2, 42, 0)
    /* The engine's link prefetch is an experimental feature, off until asked for. */
    t->prefetch_want = cfg_bool("prefetch-hover", FALSE) && !t->priv && !t->light && !slow && page_cache_on();
    if (t->prefetch_want != t->prefetch_on) set_feature(s, "LinkPrefetch", t->prefetch_want);
#endif
    int images = site_images(host);
    if (t->light && images == IMG_SHOW && B.extdir) images = IMG_LARGE;
    /* The light view has its own dark colours. Inverting the original page first
     * and then replacing it also left WebKit not repainting. */
    gboolean placeholders = frames && !t->light;
    int dark = !site_get(host, "dark", invert_all()) ? DARK_NONE
             : t->light ? DARK_SHEET : DARK_AUTO;
    gboolean gpc = site_get(host, "gpc", cfg_bool("gpc", TRUE));
    if (images != t->images || placeholders != t->frames_script_on || dark != t->dark_on ||
        gpc != t->gpc_on || cfg_bool("autoscroll", TRUE) != t->scroll_on || t->yt_want != t->yt_on ||
        t->prefetch_want != t->prefetch_on)
        install_content(t, images, placeholders, dark, gpc);
    set_view_background(t->view, dark_for(host));
    g_free(host);
}

/* The one place Sparrow starts a load, so the address asked for is known. */
static void load_in_view(Tab *t) {
    g_free(t->asked);
    t->asked = g_strdup(t->uri);
    g_free(t->pending);
    t->pending = g_strdup(t->uri);
    static gboolean once;
    if (!once) { once = TRUE; tmark("first page asked for"); }
    webkit_web_view_load_uri(t->view, t->uri);
    /* The engine writes addresses its own way ("https://Site.example" becomes
     * "https://site.example/"), and on_decide compares with what it will say. */
    const char *now = webkit_web_view_get_uri(t->view);
    if (now && *now) {
        g_free(t->asked);
        t->asked = g_strdup(now);
    }
}

static void tab_go(Tab *t, const char *uri) {
    char *copy = g_strdup(uri);
    g_free(t->uri);
    t->uri = copy;
    if (!t->view) {
        tab_load(t);
    } else if (B.filters_ready) {
        apply_site(t, t->uri);
        load_in_view(t);
    }
}

/* ---------- dangerous sites ----------
 * Phishing and malware host lists, and host entries of the user's own lists,
 * are checked before a page is loaded. The content blocker is not used for
 * this: it would only show a blank error. */

/* Only a 64-bit hash of each name is kept, sorted: a quarter of the memory of the names.
 * A listed name is always found; one that is not listed matches by chance once in 10^14. */
typedef struct { guint64 *host; guint n; const char *why; } HostList;

static GPtrArray *host_lists;

static guint64 host_hash(const char *name, size_t n) {
    guint64 h = G_GUINT64_CONSTANT(14695981039346656037);           /* FNV-1a */
    while (n--) h = (h ^ (guchar)*name++) * G_GUINT64_CONSTANT(1099511628211);
    return h;
}

static int host_cmp(const void *a, const void *b) {
    guint64 x = *(const guint64 *)a, y = *(const guint64 *)b;
    return (x > y) - (x < y);
}

static void host_list_free(gpointer p) {
    HostList *l = p;
    g_free(l->host);
    g_free(l);
}

/* One file of host names, one on each line. */
static void add_host_list(const char *path, const char *why) {
    char *text = NULL;
    if (!g_file_get_contents(path, &text, NULL, NULL)) return;
    HostList *l = g_new0(HostList, 1);
    guint lines = 1;
    for (char *c = text; *c; c++) lines += *c == '\n';
    l->host = g_new(guint64, lines);
    for (const char *c = text; *c;) {
        size_t n = strcspn(c, "\n");
        if (n) l->host[l->n++] = host_hash(c, n);
        c += n + (c[n] == '\n');
    }
    g_free(text);
    qsort(l->host, l->n, sizeof *l->host, host_cmp);
    l->why = why;
    g_ptr_array_add(host_lists, l);
}

static char *security_dir(void) { return g_build_filename(B.datadir, "security", NULL); }
static char *custom_dir(void) { return g_build_filename(B.datadir, "custom", NULL); }

static gboolean list_enabled(const char *id) {
    return g_key_file_get_boolean(B.lists, id, "enabled", NULL);
}

static void load_host_lists(void) {
    if (host_lists) g_ptr_array_unref(host_lists);
    host_lists = g_ptr_array_new_with_free_func(host_list_free);
    char *sec = security_dir(), *cust = custom_dir();
    if (cfg_bool("block-dangerous", TRUE)) {
        char *p = g_build_filename(sec, "phishing.hosts", NULL);
        add_host_list(p, "It is on a list of phishing sites, which imitate banks and other "
                         "services to steal passwords.");
        g_free(p);
        p = g_build_filename(sec, "malware.hosts", NULL);
        add_host_list(p, "It is on a list of sites that distribute harmful software.");
        g_free(p);
    }
    char **ids = g_key_file_get_groups(B.lists, NULL);
    for (int i = 0; ids[i]; i++) {
        if (!list_enabled(ids[i])) continue;
        char *name = g_strdup_printf("custom-%s.hosts", ids[i]);
        char *p = g_build_filename(cust, name, NULL);
        add_host_list(p, "It is on one of your own block lists.");
        g_free(p);
        g_free(name);
    }
    g_strfreev(ids);
    g_free(sec);
    g_free(cust);
}

/* Why this address should not be opened, or NULL. */
static const char *danger(const char *uri) {
    if (!is_web(uri) || !host_lists) return NULL;
    char *host = host_of(uri);
    const char *why = NULL;
    if (host) {
        size_t n = strlen(host);
        while (n && host[n - 1] == '.') host[--n] = 0;     /* "bank.example." is the same */
    }
    if (host && !g_hash_table_contains(B.allowed, host)) {
        /* the name itself, then the names it sits under, down to the registered one */
        const char *base = soup_tld_get_base_domain(host, NULL);
        size_t all = strlen(host);      /* no real name is longer than 253: a page's joke, and slow */
        for (const char *name = all > 255 ? host + all - 255 : host; !why && name;) {
            guint64 key = host_hash(name, strlen(name));
            for (guint i = 0; !why && i < host_lists->len; i++) {
                HostList *l = host_lists->pdata[i];
                if (bsearch(&key, l->host, l->n, sizeof *l->host, host_cmp)) why = l->why;
            }
            const char *dot = strchr(name, '.');
            /* For endings the registry list does not know, stop at two labels. */
            gboolean go_up = base ? strlen(name) > strlen(base) && dot
                                  : dot && strchr(dot + 1, '.');
            name = go_up ? dot + 1 : NULL;
        }
    }
    g_free(host);
    return why;
}

typedef struct { GtkWidget *page; char *uri; const char *why; } Warning;

static gboolean show_warning(gpointer d) {
    Warning *w = d;
    Tab *t = B.win ? g_object_get_data(G_OBJECT(w->page), "tab") : NULL;
    if (t && g_list_find(B.tabs, t) && t->view) {
        WebKitBackForwardListItem *item = webkit_back_forward_list_get_current_item(
            webkit_web_view_get_back_forward_list(t->view));
        const char *here = item ? webkit_back_forward_list_item_get_uri(item) : NULL;
        if (here && g_strcmp0(here, w->uri) != 0 && !danger(here)) {
            g_free(t->warn_from);
            t->warn_from = g_strdup(here);
        }
        g_free(t->warn_url);
        g_free(t->warn_key);
        t->warn_url = g_strdup(w->uri);
        /* Unguessable, so no web page can wave itself through. */
        t->warn_key = g_uuid_string_random();
        char *host = host_of(w->uri);
        char *html = g_markup_printf_escaped(
            "<!doctype html><meta charset=utf-8><title>Warning: dangerous site</title>"
            "<style>body{font:17px/1.5 sans-serif;background:#7a1010;color:#fff;max-width:34em;"
            "margin:4em auto;padding:0 1em}a{display:inline-block;margin:1em 1em 0 0;padding:.6em 1em;"
            "border:2px solid #fff;color:#fff;text-decoration:none}a.safe{background:#fff;color:#7a1010}"
            "</style><h1>&#9888; Sparrow did not open this page</h1><p><b>%s</b></p><p>%s</p>"
            "<p>Nothing was sent to the site.</p><a class=safe href='sparrow-warn:back'>Go back</a>"
            "<a href='sparrow-warn:%s'>Open it anyway (this session)</a>",
            host ? host : w->uri, w->why, t->warn_key);
        /* An address of its own: without one the page belongs to whoever opened the window,
         * who could read the key above and press the button. Not the site's address either,
         * or icon.js asks the site for its icon. */
        webkit_web_view_load_alternate_html(t->view, html, w->uri, "sparrow-warn:page");
        g_free(html);
        g_free(host);
    }
    g_object_unref(w->page);
    g_free(w->uri);
    g_free(w);
    return G_SOURCE_REMOVE;
}

/* The two buttons of the warning page. */
static void warning_answer(Tab *t, const char *answer) {
    if (!t->warn_url || g_strcmp0(t->uri, t->warn_url) != 0) return;     /* not from that page */
    if (g_str_equal(answer, "back")) {
        char *to = g_strdup(t->warn_from ? t->warn_from : "sparrow:home");
        tab_go(t, to);
        g_free(to);
    } else if (g_strcmp0(answer, t->warn_key) == 0) {
        char *host = host_of(t->warn_url);
        if (host) {
            size_t n = strlen(host);
            while (n && host[n - 1] == '.') host[--n] = 0;
            g_hash_table_add(B.allowed, host);
        }
        g_clear_pointer(&t->warn_key, g_free);          /* used once */
        tab_go(t, t->warn_url);
    }
}

/* ---------- unloading background tabs ---------- */

/* A page is needed until the last sheet has been printed: without it the rest is missing,
 * and nothing says so. The operation goes away when it is done or cancelled. */
static void dispose_view(WebKitWebView *view, gboolean shared);

static int prints;          /* running now */

static void print_over(gpointer view) {
    GObject *v = view;
    prints--;
    int left = GPOINTER_TO_INT(g_object_get_data(v, "printing")) - 1;
    g_object_set_data(v, "printing", GINT_TO_POINTER(left));
    if (!left && g_object_get_data(v, "closed") && B.win) dispose_view(view, TRUE);
    g_object_unref(v);
}

static void find_notebook(GtkWidget *w, gpointer found) {
    if (GTK_IS_NOTEBOOK(w)) *(GtkWidget **)found = w;
    else if (GTK_IS_CONTAINER(w)) gtk_container_foreach(GTK_CONTAINER(w), find_notebook, found);
}

/* GTK's print window crashes when something on its other pages is changed while no printer is
 * chosen (typing letters that no printer's name has takes the choice back). "Print" is grey
 * just then, so those pages go grey with it.
 * And several pages on a side, done by the engine, always end the page's process when there is
 * more than one sheet (seen in WebKitGTK 2.54.3): not offered, unless the printer itself does it. */
static gboolean mend_print_window(gpointer d) {
    GList *all = gtk_window_list_toplevels();
    g_list_foreach(all, (GFunc)(void *)g_object_ref, NULL);     /* the change below ends some: menus of its lists */
    for (GList *l = all; l; l = l->next) {
        if (!g_str_equal(G_OBJECT_TYPE_NAME(l->data), "GtkPrintUnixDialog")) continue;
        GtkWidget *print = gtk_dialog_get_widget_for_response(l->data, GTK_RESPONSE_OK), *book = NULL;
        find_notebook(l->data, &book);
        guint can = 0;                          /* 1 << 8: GTK_PRINT_CAPABILITY_NUMBER_UP */
        g_object_get(l->data, "manual-capabilities", &can, NULL);
        g_object_set(l->data, "manual-capabilities", can & ~(3u << 8), NULL);
        for (int i = 1; print && book && i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(book)); i++)
            g_object_bind_property(print, "sensitive", gtk_notebook_get_nth_page(GTK_NOTEBOOK(book), i),
                                   "sensitive", G_BINDING_SYNC_CREATE);
    }
    g_list_free_full(all, g_object_unref);
    return G_SOURCE_REMOVE;
}

static gboolean on_print(WebKitWebView *v, WebKitPrintOperation *op, gpointer d) {
    /* The window for it blocks everything else. A page gets one, and another after the user
     * has done something in it: a page that asks again and again would leave no way out. */
    Tab *t = tab_of_view(v);
    if (t && (t->printed || t != current_tab())) {
        status(t->printed ? "Stopped this page from asking to print again. Click in the page first if "
                            "you want to print." : "A page in another tab wanted to print.", 8);
        return TRUE;
    }
    if (t) t->printed = TRUE;
    int n = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(v), "printing"));
    g_idle_add(mend_print_window, NULL);        /* once it is there, in its own loop */
    g_object_set_data(G_OBJECT(v), "printing", GINT_TO_POINTER(n + 1));
    prints++;
    g_object_set_data_full(G_OBJECT(op), "view", g_object_ref(v), print_over);
    return FALSE;
}

/* Unloading a tab loses what is in it, so these are left alone. */
static gboolean tab_protected(Tab *t) {
    if (!t->view || t == current_tab()) return TRUE;
    if (t->keep || t->dirty || t->opener || t->children || t->downloading) return TRUE;
    if (webkit_web_view_is_loading(t->view) || webkit_web_view_is_playing_audio(t->view) ||
        g_object_get_data(G_OBJECT(t->view), "printing"))
        return TRUE;
    if (t->posted) return TRUE;
    /* A reload would drop sessionStorage, which can log you out of a bank. */
    char *now = site_of(t->uri), *h = host_of(t->uri);
    gboolean login = t->login_site && g_strcmp0(now, t->login_site) == 0;
    gboolean pinned = site_get(h, "keep", FALSE);
    g_free(now);
    g_free(h);
    return login || pinned;
}

/* Closing a view does not stop a page stuck in an endless loop: its process
 * would go on using the processor with nothing to show for it. So the page is
 * asked one thing first, and its process is ended if no answer comes. */
typedef struct { WebKitWebView *view; guint timer; } Dispose;

static gboolean dispose_stuck(gpointer d) {
    Dispose *x = d;
    x->timer = 0;
    webkit_web_view_terminate_web_process(x->view);     /* completes the question */
    return G_SOURCE_REMOVE;
}

static void dispose_answered(GObject *o, GAsyncResult *r, gpointer d) {
    Dispose *x = d;
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    if (v) g_object_unref(v);
    if (x->timer) g_source_remove(x->timer);
    gtk_widget_destroy(GTK_WIDGET(x->view));
    g_object_unref(x->view);
    g_free(x);
}

/* The view's own signals must be disconnected already. shared: other views use
 * the same process, which then must not be ended. */
static void dispose_view(WebKitWebView *view, gboolean shared) {
    GtkWidget *w = GTK_WIDGET(view), *parent = gtk_widget_get_parent(w);
    if (g_object_get_data(G_OBJECT(view), "printing")) {
        g_object_set_data(G_OBJECT(view), "closed", GINT_TO_POINTER(1));
        if (parent) gtk_container_remove(GTK_CONTAINER(parent), w);
        return;                         /* print_over() goes on from here */
    }
    if (shared || !parent) {
        gtk_widget_destroy(w);
        return;
    }
    Dispose *x = g_new0(Dispose, 1);
    x->view = g_object_ref(view);
    gtk_container_remove(GTK_CONTAINER(parent), w);
    x->timer = g_timeout_add_seconds(3, dispose_stuck, x);
    webkit_web_view_evaluate_javascript(view, "1", -1, WORLD, NULL, NULL, dispose_answered, x);
}

static void tab_unload(Tab *t) {
    if (!t->view) return;
    pause_end(t, SIGKILL);
    WebKitWebView *view = t->view;
    g_signal_handlers_disconnect_by_data(webkit_web_view_get_user_content_manager(view), t);
    g_signal_handlers_disconnect_by_data(view, t);
    t->view = NULL;
    t->ads_on = t->annoy_on = t->lite_on = t->frames_on = t->scripts3_on = FALSE;
    t->custom_on = FALSE;
    t->noscripts_on = t->frames_script_on = FALSE;
    t->dark_on = DARK_NONE;
    t->images = IMG_SHOW;
    dispose_view(view, FALSE);          /* only tabs without popups are unloaded */
    tab_icon(t);
    char *s = g_strdup_printf("%s (unloaded)", t->title ? t->title : t->uri);
    gtk_widget_set_tooltip_text(t->label, s);
    g_free(s);
}

/* A copy at tab size: sites supply icons up to 256 pixels or more. */
static cairo_surface_t *small_icon(cairo_surface_t *src) {
    if (!src || cairo_surface_get_type(src) != CAIRO_SURFACE_TYPE_IMAGE) return NULL;
    int w = cairo_image_surface_get_width(src), h = cairo_image_surface_get_height(src);
    if (w < 1 || h < 1) return NULL;
    int scale = gtk_widget_get_scale_factor(B.win), size = 16 * scale;
    cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *c = cairo_create(out);
    cairo_scale(c, (double)size / w, (double)size / h);
    cairo_set_source_surface(c, src, 0, 0);
    cairo_paint(c);
    cairo_destroy(c);
    cairo_surface_set_device_scale(out, scale, scale);
    return out;
}

static void set_favicon(Tab *t, cairo_surface_t *src) {
    g_clear_pointer(&t->favicon, cairo_surface_destroy);
    g_clear_pointer(&t->icon_url, g_free);
    t->favicon = small_icon(src);
    tab_icon(t);
}

static Tab *tab_of_view(WebKitWebView *v);
static gboolean favicons_wanted(void) { return cfg_bool("favicons", TRUE); }

#include "site-icon.h"

/* The icons of tabs that are not loaded, such as restored ones, are Sparrow's own small
 * copies. */
static char *tab_icon_file(Tab *t) {
    char *sum = g_compute_checksum_for_string(G_CHECKSUM_SHA256, t->uri, -1);
    char *name = g_strdup_printf("%.32s.png", sum);
    char *path = g_build_filename(B.cachedir, "tab-icons", name, NULL);
    g_free(name);
    g_free(sum);
    return path;
}

static void lookup_favicon(Tab *t) {
    if (!favicons_wanted() || t->priv) return;
    char *path = tab_icon_file(t);
    if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        cairo_surface_t *s = cairo_image_surface_create_from_png(path);
        if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) set_favicon(t, s);
        cairo_surface_destroy(s);
    }
    g_free(path);
}

/* When Sparrow closes: for the tabs the next start will show. */
static void save_tab_icons(void) {
    char *dir = g_build_filename(B.cachedir, "tab-icons", NULL);
    delete_tree(dir);
    if (favicons_wanted() && cfg_bool("restore-session", TRUE) && g_mkdir_with_parents(dir, 0700) == 0)
        for (GList *l = B.tabs; l; l = l->next) {
            Tab *t = l->data;
            if (!t->favicon || !t->uri || t->priv || t->ahead) continue;
            char *path = tab_icon_file(t);
            if (cairo_surface_write_to_png(t->favicon, path) != CAIRO_STATUS_SUCCESS) g_unlink(path);
            g_free(path);
        }
    g_free(dir);
}

static void tab_icon(Tab *t) {
    const char *name = "text-x-generic-symbolic";
    if (!t->view) name = "weather-clear-night-symbolic";                /* asleep */
    else if (webkit_web_view_is_loading(t->view)) name = "content-loading-symbolic";
    else if (webkit_web_view_is_playing_audio(t->view)) name = "audio-volume-high-symbolic";
    else if (t->keep) name = "view-pin-symbolic";

    if (t->priv && g_str_equal(name, "text-x-generic-symbolic")) name = "changes-prevent-symbolic";
    gboolean plain = !t->view || g_str_equal(name, "text-x-generic-symbolic");
    if (t->favicon && plain) {
        gtk_image_set_from_surface(GTK_IMAGE(t->icon), t->favicon);
        gtk_widget_set_opacity(t->icon, t->view ? 1 : 0.45);     /* faded: asleep */
    } else {
        gtk_image_set_from_icon_name(GTK_IMAGE(t->icon), name, GTK_ICON_SIZE_MENU);
        gtk_widget_set_opacity(t->icon, 1);
    }
}

static Tab *oldest_unloadable(void) {
    Tab *best = NULL;
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (!tab_protected(t) && (!best || t->used < best->used)) best = t;
    }
    return best;
}

static void enforce_limit(void) {
    for (;;) {
        int live = 0;
        for (GList *l = B.tabs; l; l = l->next) live += ((Tab *)l->data)->view != NULL;
        Tab *victim = live > B.max_live ? oldest_unloadable() : NULL;
        if (!victim) break;
        tab_unload(victim);
    }
}

static gboolean memory_watch(gpointer d) {
    if (!B.win) return G_SOURCE_REMOVE;
    long avail = meminfo_mb("MemAvailable:"), total = total_ram_mb();
    if (avail >= 0 && avail < MAX(60, total / 10)) {
        spare_drop();                       /* the cheapest thing to give back */
        Tab *t = oldest_unloadable();
        if (t) {
            tab_unload(t);
            status("Low memory: unloaded a background tab.", 4);
        }
    }
    enforce_limit();    /* tabs that were busy loading earlier may be idle now */
    pause_watch();
    return G_SOURCE_CONTINUE;
}

/* ---------- web view signals ---------- */

/* The tab's name on its label: the page's title, or its site until there is one. */
static void show_name(Tab *t) {
    char *host = is_web(t->uri) ? host_of(t->uri) : NULL;
    gtk_label_set_text(GTK_LABEL(t->label), t->title ? t->title : host ? host : t->uri);
    gtk_widget_set_tooltip_text(t->label, t->title ? t->title : t->uri);
    g_free(host);
}

/* The tab's name, from its page's title. */
static void take_title(Tab *t) {
    const char *title = webkit_web_view_get_title(t->view);
    char *plain = plain_text(title ? title : "");
    g_free(t->title);
    t->title = *plain ? plain : NULL;
    if (!*plain) g_free(plain);
    show_name(t);
}

/* For what a page can change as often as it likes (its title, its address): at once, but
 * at most four times a second. */
static guint ui_pending;
static gint64 ui_shown;

static gboolean update_ui_now(gpointer d) {
    ui_pending = 0;
    ui_shown = g_get_monotonic_time();
    if (B.win) update_ui();
    return G_SOURCE_REMOVE;
}

static void update_ui_soon(void) {
    if (ui_pending) return;
    if (g_get_monotonic_time() - ui_shown > 250000) update_ui_now(NULL);
    else ui_pending = g_timeout_add(250, update_ui_now, NULL);
}

static void on_title(WebKitWebView *v, GParamSpec *p, Tab *t) {
    const char *title = webkit_web_view_get_title(v);
    if (!title || !*title) return;
    take_title(t);
    if (!webkit_web_view_is_loading(v) && g_get_monotonic_time() - t->icon_time > 10 * G_USEC_PER_SEC) want_icon(t);
    if (t == current_tab()) update_ui_soon();
}

static guint session_timer;

static gboolean session_save_now(gpointer d) {
    session_timer = 0;
    save_session();
    return G_SOURCE_REMOVE;
}

static void on_uri(WebKitWebView *v, GParamSpec *p, Tab *t) {
    const char *u = webkit_web_view_get_uri(v);
    if (!u || !*u) return;
    char *before = host_of(t->uri), *after = host_of(u);
    if (t->favicon && g_strcmp0(before, after) != 0) set_favicon(t, NULL);
    g_free(before);
    g_free(after);
    char *copy = g_strdup(u);
    g_free(t->uri);
    t->uri = copy;
    /* many sites change their address without loading a page; kept back a little, as some
     * do it all the time */
    if (!session_timer) session_timer = g_timeout_add_seconds(3, session_save_now, NULL);
    if (t == current_tab()) update_ui_soon();
}

static Tab *tab_of_view(WebKitWebView *v);

static const char dark_js[] =
#include "dark.js.h"
;

static void light_done(GObject *o, GAsyncResult *r, gpointer d) {
    GError *e = NULL;
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, &e);
    if (!v) {
        g_printerr("sparrow: simple view: %s\n", e->message);
        g_error_free(e);
        return;
    }
    char *kind = jsc_value_to_string(v);
    if (g_str_equal(kind, "none")) {
        status("No article found here. Showing the page without its scripts.", 6);
        Tab *t = tab_of_view(WEBKIT_WEB_VIEW(o));
        if (t && t->dark_on == DARK_SHEET)
            webkit_web_view_evaluate_javascript(WEBKIT_WEB_VIEW(o), dark_js, -1, WORLD,
                                                NULL, NULL, NULL, NULL);
    }
    g_free(kind);
    g_object_unref(v);
}

static void run_light(WebKitWebView *v) {
    if (!B.light_js) {
        const char *const files[] = { "Readability.js", "Readability-readerable.js", "light.js" };
        GString *all = g_string_new(NULL);
        for (int i = 0; i < 3; i++) {
            char *p = g_build_filename(B.lightdir, files[i], NULL), *src = NULL;
            if (g_file_get_contents(p, &src, NULL, NULL)) g_string_append_printf(all, "%s\n;\n", src);
            g_free(src);
            g_free(p);
        }
        B.light_js = g_string_free(all, FALSE);
    }
    /* The simple view takes its colours from the system's preference unless this
     * site was set differently. */
    Tab *t = tab_of_view(v);
    char *host = t ? host_of(t->uri) : NULL;
    gboolean dark = dark_for(host);
    const char *want = dark == cfg_bool("dark", FALSE) ? "self.swDark=undefined"
                     : dark ? "self.swDark=true" : "self.swDark=false";
    g_free(host);
    webkit_web_view_evaluate_javascript(v, want, -1, WORLD, NULL, NULL, NULL, NULL);
    webkit_web_view_evaluate_javascript(v, B.light_js, -1, WORLD, NULL, NULL, light_done, NULL);
}

static guint shield_pending;

static gboolean redraw_shield(gpointer d) {
    shield_pending = 0;
    Tab *t = current_tab();
    if (t) update_shield(t);
    return G_SOURCE_REMOVE;
}

static gboolean on_page_message(WebKitWebView *v, WebKitUserMessage *m, Tab *t) {
    if (g_strcmp0(webkit_user_message_get_name(m), "blocked") != 0) return FALSE;
    t->blocked++;
    B.blocked_total++;
    if (t == current_tab() && !shield_pending) shield_pending = g_timeout_add(200, redraw_shield, NULL);
    return TRUE;
}

static void on_load(WebKitWebView *v, WebKitLoadEvent ev, Tab *t) {
    if (ev == WEBKIT_LOAD_STARTED) {
        hide_hover();
        t->bytes = t->unsized = 0;
        t->frames_shown = FALSE;
        t->blocked = 0;
    }
    if (ev == WEBKIT_LOAD_FINISHED && t->light && !t->opener) run_light(v);
    /* While a load starts the engine still names the previous page, so its
     * site's settings must not be applied then (a page after a light-view page
     * stayed in light view). The address being navigated to was noted when the
     * click was decided; scripts and filters have to be in place before the
     * page's first request. */
    if (ev == WEBKIT_LOAD_STARTED) {
        const char *to = t->pending ? t->pending : webkit_web_view_get_uri(v);
        apply_site(t, to);
    }
    if (ev == WEBKIT_LOAD_COMMITTED || ev == WEBKIT_LOAD_REDIRECTED) {
        apply_site(t, webkit_web_view_get_uri(v));
        if (ev == WEBKIT_LOAD_COMMITTED) g_clear_pointer(&t->pending, g_free);
    }
    if (ev == WEBKIT_LOAD_FINISHED) {
        child_loaded(v);
        want_icon(t);
    }
    {
        static int seen;            /* the first page's steps */
        if (ev == WEBKIT_LOAD_COMMITTED && !(seen & 1)) { seen |= 1; tmark("first page committed"); }
        if (ev == WEBKIT_LOAD_FINISHED && !(seen & 2)) { seen |= 2; tmark("first page finished"); }
    }
    if (ev == WEBKIT_LOAD_COMMITTED) {
        g_clear_pointer(&t->asked, g_free);
        g_object_set_data(G_OBJECT(v), "closing", NULL);
        t->dirty = FALSE;
        t->let_run = FALSE;
        t->dialogs = 0;         /* no_downloads stays: a page can load itself again and again */
        /* A new document: a page without a title must not keep the last one's. */
        take_title(t);
        save_session();
        offer_lighter(t);
    }
    tab_icon(t);
    if (t == current_tab()) update_ui();
}

static void on_changed(GObject *o, GParamSpec *p, Tab *t) {
    tab_icon(t);
    if (t == current_tab()) update_ui();
}

/* Counts what is downloaded, per page and in all. */
/* The engine no longer reports data as it arrives, so a resource is counted when it is
 * done, by the length the server stated. Without one its size is only known by having the
 * whole of it sent to this process: a style sheet of 200 MB took 800 MB that way. So those
 * are only noted ("or more"), except while measuring. */
static void count_bytes(gpointer view, guint64 n) {
    B.bytes_total += n;
    Tab *t = tab_of_view(view);
    if (t) t->bytes += n;
}

static void resource_data(GObject *o, GAsyncResult *r, gpointer view) {
    gsize n = 0;
    guchar *data = webkit_web_resource_get_data_finish(WEBKIT_WEB_RESOURCE(o), r, &n, NULL);
    g_free(data);
    if (B.win) count_bytes(view, n);
    g_object_unref(view);
}

static void on_resource_done(WebKitWebResource *r, gpointer view) {
    WebKitURIResponse *res = webkit_web_resource_get_response(r);
    guint64 n = res ? webkit_uri_response_get_content_length(res) : 0;
    const char *type = res ? webkit_uri_response_get_mime_type(res) : NULL;
    if (n) {
        count_bytes(view, n);
    } else if (res && !g_getenv("SPARROW_BENCH_URL")) {
        Tab *t = tab_of_view(view);
        if (t) t->unsized++;
        B.unsized++;
    } else if (res && !(type && (g_str_has_prefix(type, "video/") || g_str_has_prefix(type, "audio/"))))
        webkit_web_resource_get_data(r, NULL, resource_data, g_object_ref(view));
}

static char *received(guint64 bytes, guint unsized) {
    char *size = g_format_size(bytes);
    if (!unsized) return size;
    char *more = bytes ? g_strdup_printf("%s or more", size) : g_strdup("Not known");
    g_free(size);
    return more;
}

static void on_resource_started(WebKitWebView *v, WebKitWebResource *r, WebKitURIRequest *req,
                                Tab *t) {
    g_signal_connect_object(r, "finished", G_CALLBACK(on_resource_done), v, 0);
}

static gboolean hover_shown;        /* the status line shows a link, not a message */

static void hide_hover(void) {
    if (hover_shown && B.status) gtk_widget_hide(B.status);
    hover_shown = FALSE;
}

static void on_hover(WebKitWebView *v, WebKitHitTestResult *hit, guint mods, Tab *t) {
    if (webkit_hit_test_result_context_is_link(hit)) {
        status(webkit_hit_test_result_get_link_uri(hit), 0);
        hover_shown = TRUE;
    } else {
        hide_hover();
    }
}

typedef struct { GtkWidget *page; WebKitPolicyDecision *decision; WebKitWebView *view; } Ask;

static void open_outside(const char *uri) {
    /* GTK reports success even when nothing is registered, so look first. */
    char *scheme = g_uri_parse_scheme(uri);
    GAppInfo *app = scheme ? g_app_info_get_default_for_uri_scheme(scheme) : NULL;
    if (!app || !gtk_show_uri_on_window(GTK_WINDOW(B.win), uri, GDK_CURRENT_TIME, NULL))
        status("No program on this computer is set up to open this kind of link.", 8);
    g_clear_object(&app);
    g_free(scheme);
}

static void resend_answer(GtkDialog *dialog, int response, Ask *k) {
    if (response == GTK_RESPONSE_ACCEPT) webkit_policy_decision_use(k->decision);
    else webkit_policy_decision_ignore(k->decision);
    gtk_widget_destroy(GTK_WIDGET(dialog));
    g_object_unref(k->decision);
    g_object_unref(k->view);
    g_object_unref(k->page);
    g_free(k);
}

/* Reloading the result of a form sends it again: a second order or payment. */
static void ask_resend(Tab *t, WebKitPolicyDecision *d) {
    GtkWidget *q = gtk_message_dialog_new(GTK_WINDOW(B.win),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_WARNING,
        GTK_BUTTONS_NONE, "Send the form again?");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(q), "Showing this page again "
        "repeats what you sent. If that was an order or a payment, it may happen twice.");
    gtk_dialog_add_buttons(GTK_DIALOG(q), "_Cancel", GTK_RESPONSE_CANCEL,
                           "_Send again", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(q), GTK_RESPONSE_CANCEL);
    Ask *k = g_new0(Ask, 1);
    k->page = g_object_ref(t->page);
    k->decision = g_object_ref(d);
    k->view = g_object_ref(t->view);
    g_signal_connect(q, "response", G_CALLBACK(resend_answer), k);
    gtk_widget_show(q);
}

#include "lighter.h"

static gboolean on_decide(WebKitWebView *v, WebKitPolicyDecision *d,
                          WebKitPolicyDecisionType type, Tab *t) {
    if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
        WebKitResponsePolicyDecision *r = WEBKIT_RESPONSE_POLICY_DECISION(d);
        WebKitURIResponse *res = webkit_response_policy_decision_get_response(r);
        SoupMessageHeaders *h = webkit_uri_response_get_http_headers(res);
        const char *cd = h ? soup_message_headers_get_one(h, "Content-Disposition") : NULL;
        if (!webkit_response_policy_decision_is_mime_type_supported(r) ||
            (cd && g_ascii_strncasecmp(cd, "attachment", 10) == 0)) {
            if (!webkit_response_policy_decision_is_main_frame_main_resource(r)) {
                webkit_policy_decision_ignore(d);
                status("Blocked a download started by a frame inside the page.", 8);
            } else {
                /* the page stays: the next load is not to be taken for this address */
                g_clear_pointer(&t->pending, g_free);
                webkit_policy_decision_download(d);     /* asks before saving */
            }
            return TRUE;
        }
        /* A script, a refresh or a form can lead here without on_decide() knowing that it
         * was the page itself and not a frame. This is the last moment before the page's
         * own scripts run: at "committed" they already have. */
        guint code = webkit_uri_response_get_status_code(res);
        if (code != 204 && code != 205 &&
            webkit_response_policy_decision_is_main_frame_main_resource(r)) {
            t->posted = g_strcmp0(webkit_uri_request_get_http_method(
                webkit_response_policy_decision_get_request(r)), "POST") == 0;
            apply_site(t, webkit_uri_response_get_uri(res));
        }
        return FALSE;
    }

    WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(
        WEBKIT_NAVIGATION_POLICY_DECISION(d));
    WebKitURIRequest *req = webkit_navigation_action_get_request(a);
    const char *uri = webkit_uri_request_get_uri(req);

    if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) return FALSE;

    if (g_str_equal(uri, "sparrow:bookmarks")) {
        webkit_policy_decision_ignore(d);
        const char *from = webkit_web_view_get_uri(v);
        /* from Sparrow's own pages or the address bar, never from a web page */
        if (!from || !is_web(from) || g_strcmp0(t->asked, uri) == 0) show_bookmarks();
        return TRUE;
    }

    if (g_str_has_prefix(uri, "sparrow-bench:")) {
        webkit_policy_decision_ignore(d);
        /* only from Sparrow's own results page */
        if (g_strcmp0(webkit_web_view_get_uri(v), "sparrow:benchmark") == 0)
            bench_apply(uri + strlen("sparrow-bench:"));
        return TRUE;
    }

    if (g_str_has_prefix(uri, "sparrow-error:")) {
        webkit_policy_decision_ignore(d);
        return error_link(t, uri + strlen("sparrow-error:"));
    }

    if (g_str_has_prefix(uri, "sparrow-warn:")) {
        webkit_policy_decision_ignore(d);
        warning_answer(t, uri + strlen("sparrow-warn:"));
        return TRUE;
    }

    const char *why = danger(uri);
    if (why) {
        webkit_policy_decision_ignore(d);
        /* A clicked link, a typed address or a redirect gets the warning page.
         * Anything else may be a frame inside a page, which is left alone. */
        WebKitNavigationType kind = webkit_navigation_action_get_navigation_type(a);
        if (kind != WEBKIT_NAVIGATION_TYPE_OTHER || webkit_navigation_action_is_redirect(a) ||
            g_strcmp0(t->asked, uri) == 0 ||
            !webkit_back_forward_list_get_current_item(
                webkit_web_view_get_back_forward_list(v))) {   /* no page, so no frames */
            Warning *w = g_new0(Warning, 1);
            w->page = g_object_ref(t->page);
            w->uri = g_strdup(uri);
            w->why = why;
            g_idle_add(show_warning, w);
        } else {
            char *host = host_of(uri);
            char *msg = g_strdup_printf("Blocked a dangerous address: %s", host);
            status(msg, 10);
            g_free(msg);
            g_free(host);
        }
        return TRUE;
    }

    if (g_str_has_prefix(uri, "mailto:") || g_str_has_prefix(uri, "tel:")) {
        /* one program for one click, however many links a script presses during it */
        if (webkit_navigation_action_is_user_gesture(a) && !t->went_outside) {
            t->went_outside = TRUE;
            open_outside(uri);
        }
        webkit_policy_decision_ignore(d);
        return TRUE;
    }

    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
        WebKitNavigationType how = webkit_navigation_action_get_navigation_type(a);
        if (how == WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED ||
            ((how == WEBKIT_NAVIGATION_TYPE_RELOAD || how == WEBKIT_NAVIGATION_TYPE_BACK_FORWARD) &&
             g_strcmp0(webkit_uri_request_get_http_method(req), "POST") == 0)) {
            ask_resend(t, d);
            return TRUE;
        }
        /* The light view reads the desktop site's data. */
        if (g_str_has_prefix(uri, "https://m.youtube.com/") && site_light("m.youtube.com") &&
            g_strcmp0(webkit_uri_request_get_http_method(req), "GET") == 0) {
            char *to = g_strconcat("https://www.youtube.com/",
                                   uri + strlen("https://m.youtube.com/"), NULL);
            webkit_policy_decision_ignore(d);
            tab_go(t, to);
            g_free(to);
            return TRUE;
        }
        /* "Always open the light version": go there before loading anything. */
        if (g_strcmp0(webkit_uri_request_get_http_method(req), "GET") == 0 &&
            (webkit_navigation_action_get_navigation_type(a) != WEBKIT_NAVIGATION_TYPE_OTHER ||
             webkit_navigation_action_is_redirect(a) || g_strcmp0(t->asked, uri) == 0)) {
            char *light = lighter_redirect(uri, t->uri);
            if (light) {
                webkit_policy_decision_ignore(d);
                tab_go(t, light);
                g_free(light);
                status("Opened the light version of this site. Settings, Page content changes that.", 8);
                return TRUE;
            }
        }
        /* Put the site's rules in place before the first request, when this is
         * clearly the page itself and not a frame in it. */
        WebKitNavigationType kind = webkit_navigation_action_get_navigation_type(a);
        /* (A redirect may be a frame's; the page's own is dealt with at "redirected".) */
        if (is_web(uri) && (kind != WEBKIT_NAVIGATION_TYPE_OTHER ||
            g_strcmp0(t->asked, uri) == 0)) {
            /* Only where it matters: a link inside a frame would otherwise
             * give the whole tab the frame's settings. */
            char *h = host_of(uri);
            if (site_light(h) != t->light) apply_site(t, uri);
            g_free(h);
            g_free(t->pending);
            t->pending = g_strdup(uri);
        }
    }

    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
        webkit_navigation_action_get_navigation_type(a) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED) {
        guint button = webkit_navigation_action_get_mouse_button(a);
        guint mods = webkit_navigation_action_get_modifiers(a);
        if (button == 2 || (button == 1 && (mods & GDK_CONTROL_MASK))) {
            char *to = link_for(uri, t->uri);
            tab_new_from(t, to, FALSE);
            g_free(to);
            webkit_policy_decision_ignore(d);
            return TRUE;
        }
    }

    return FALSE;
}

static void on_view_ready(WebKitWebView *v, Tab *t) {
    gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book),
                                  gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page));
}

/* window.close(): only for popups, or when Sparrow asked the page to close. A web
 * page must not be able to close the user's own tabs, or with the last one the
 * browser. */
static void on_close_request(WebKitWebView *v, Tab *t) {
    gboolean asked = g_object_get_data(G_OBJECT(v), "closing") != NULL;
    if (t->popup || asked) {
        if (!asked && B.tabs && !B.tabs->next) tab_new("sparrow:home", TRUE);
        tab_close(t, FALSE);
    } else status("The page tried to close its tab. Close it yourself with Ctrl+W.", 6);
}

static void note_dialog_closed(GObject *view) {
    gint64 now = g_get_monotonic_time();
    g_object_set_data_full(view, "dialog-closed", g_memdup2(&now, sizeof now), g_free);
}

static void on_dialog_gone(GtkWidget *w, GObject *view) {
    g_object_set_data(view, "dialog-open", NULL);
    note_dialog_closed(view);
}

/* The engine puts its dialog inside the view and reports no "closed". */
static void watch_child(GtkWidget *w, gpointer view) {
    if (!strstr(G_OBJECT_TYPE_NAME(w), "ScriptDialog") || g_object_get_data(G_OBJECT(w), "watched"))
        return;
    g_object_set_data(G_OBJECT(w), "watched", view);
    g_object_set_data(G_OBJECT(view), "dialog-open", GINT_TO_POINTER(1));
    g_signal_connect_object(w, "destroy", G_CALLBACK(on_dialog_gone), view, 0);
}

static gboolean watch_dialog(gpointer view) {
    gtk_container_forall(GTK_CONTAINER(view), watch_child, view);
    g_object_unref(view);
    return G_SOURCE_REMOVE;
}

/* A page that shows dialog after dialog is not allowed to keep going. */
static gboolean on_script_dialog(WebKitWebView *v, WebKitScriptDialog *d, Tab *t) {
    if (webkit_script_dialog_get_dialog_type(d) == WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM) {
        g_idle_add_full(G_PRIORITY_HIGH_IDLE, watch_dialog, g_object_ref(v), NULL);
        return FALSE;
    }
    /* The engine's message window freezes for a message of many thousand lines. */
    const char *says = webkit_script_dialog_get_message(d);
    int lines = 0;
    for (const char *c = says; c && *c && lines <= 300; c++) lines += *c == '\n';
    if (says && (lines > 300 || strlen(says) > 30000)) {
        status("This page wanted to show a message that is far too long. It was hidden.", 8);
        return TRUE;
    }
    /* Count only dialogs that follow on the heels of the previous one. A web
     * application asking now and then, however often, is not limited. */
    gint64 *closed = g_object_get_data(G_OBJECT(v), "dialog-closed");
    if (closed && g_get_monotonic_time() - *closed > G_USEC_PER_SEC) t->dialogs = 0;
    /* If no dialog was ever seen to close (another engine version may name it
     * differently), do not limit at all rather than swallow a bank's question. */
    if (++t->dialogs <= 3 || !g_object_get_data(G_OBJECT(v), "dialog-closed")) {
        g_idle_add_full(G_PRIORITY_HIGH_IDLE, watch_dialog, g_object_ref(v), NULL);
        return FALSE;
    }
    note_dialog_closed(G_OBJECT(v));
    status("This page keeps showing messages; further ones are hidden.", 8);
    return TRUE;                /* dismissed: "cancel" for questions */
}

/* The user doing something in the page, or going to another: it may ask to download, print
 * and open windows again. */
static void user_acts(Tab *t) {
    t->no_downloads = t->printed = t->went_outside = FALSE;
    t->opened = 0;
}

static void user_goes(Tab *t, const char *uri) {
    user_acts(t);
    pause_end(t, SIGCONT);      /* or it could not leave the page */
    tab_go(t, uri);
}

/* Scrolling is being at the computer too, but is not an answer to a download question. */
static gboolean on_scroll_input(GtkWidget *w, GdkEvent *e, Tab *t) {
    note_input();
    return FALSE;
}

static gboolean on_page_input(GtkWidget *w, GdkEvent *e, Tab *t) {
    note_input();
    user_acts(t);
    return FALSE;
}

static gboolean on_page_touch(GtkWidget *w, GdkEvent *e, Tab *t) {
    note_input();
    if (e->type != GDK_TOUCH_UPDATE) user_acts(t);
    return FALSE;
}

static void on_responsive(WebKitWebView *v, GParamSpec *p, Tab *t) {
    if (paused(t)) return;
    if (!webkit_web_view_get_is_web_process_responsive(v)) {
        /* A page waiting for an answer to its own question is not stuck. */
        if (!g_object_get_data(G_OBJECT(v), "dialog-open"))
            status("This page is not responding. Wait, or close its tab with Ctrl+W.", 0);
    } else if (B.status)
        gtk_widget_hide(B.status);
}

static void on_terminated(WebKitWebView *v, WebKitWebProcessTerminationReason why, Tab *t) {
    child_failed("failed=the page process stopped (out of memory?)");
    pause_end(t, 0);
    g_printerr("sparrow: a page process stopped (%s)\n", why == WEBKIT_WEB_PROCESS_CRASHED ? "crashed"
               : why == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "memory limit" : "ended");
    gboolean heavy = t->too_heavy || why == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT;
    if (why == WEBKIT_WEB_PROCESS_CRASHED && !heavy) {
        const char *off = gpu_page_crashed();
        if (off) status(off, 20);
    }
    char *html = g_markup_printf_escaped(
        "<meta name=sparrow-page><style>@media(prefers-color-scheme:dark){:root{color-scheme:dark}"
        "body{background:#1b1d1f;color:#d6d3cd}a{color:#8ab4f8}}</style>"
        "<h3>This page stopped</h3><p>%s</p><p><a href=\"%s\">Load it again</a></p>",
        heavy ? "It needed more memory than this computer has left. Many pages need much less with "
                "the scripts of other sites blocked: Settings, Page content."
              : "The page process ended unexpectedly. The computer may have run out of "
                "memory.",
        t->uri);
    t->too_heavy = FALSE;
    webkit_web_view_load_alternate_html(v, html, t->uri, NULL);
    g_free(html);
}

static gboolean on_permission(WebKitWebView *v, WebKitPermissionRequest *r, Tab *t) {
    webkit_permission_request_deny(r);
    status("Denied a permission request from this page.", 4);
    return TRUE;
}

static void on_input_message(WebKitUserContentManager *m, WebKitJavascriptResult *r, Tab *t) {
    /* A window a page opened shares m with that page's tab: the one shown was typed into. */
    Tab *shown = current_tab();
    if (t != shown && shown && shown->view &&
        webkit_web_view_get_user_content_manager(shown->view) == m) return;
    JSCValue *val = webkit_javascript_result_get_js_value(r);
    char *kind = jsc_value_to_string(val);
    t->dirty = TRUE;
    if (g_strcmp0(kind, "password") == 0) {
        g_free(t->login_site);
        t->login_site = site_of(t->uri);
    }
    g_free(kind);
}


static void on_play_message(WebKitUserContentManager *m, WebKitJavascriptResult *r, Tab *t) {
    char *url = jsc_value_to_string(webkit_javascript_result_get_js_value(r));
    if (g_str_has_prefix(url, "https://www.youtube.com/watch?v=")) ask_play(url);
    g_free(url);
}

/* The user asked to see a page's embedded frames: allow them until it is left. */
/* images.js: whether the right click just made was on a held-back picture. It arrives
 * before the menu is asked for. */
static void on_held_message(WebKitUserContentManager *m, WebKitJavascriptResult *r, Tab *t) {
    t->held_here = jsc_value_to_boolean(webkit_javascript_result_get_js_value(r));
}

static void on_frames_message(WebKitUserContentManager *m, WebKitJavascriptResult *r, Tab *t) {
    t->frames_shown = TRUE;
    t->frames_on = FALSE;       /* so the next page gets the filter back */
    webkit_user_content_manager_remove_filter(m, B.frames_filter);
}

static GtkWidget *on_create(WebKitWebView *v, WebKitNavigationAction *a, Tab *t);

static gboolean on_view_button(GtkWidget *w, GdkEventButton *e, Tab *t) {
    if (e->button != 8 && e->button != 9) return FALSE;
    if (e->button == 8) webkit_web_view_go_back(WEBKIT_WEB_VIEW(w));
    else webkit_web_view_go_forward(WEBKIT_WEB_VIEW(w));
    return TRUE;
}

static void connect_view(Tab *t) {
    g_signal_connect(t->view, "button-press-event", G_CALLBACK(on_view_button), t);
    g_signal_connect(t->view, "notify::title", G_CALLBACK(on_title), t);
    g_signal_connect(t->view, "user-message-received", G_CALLBACK(on_page_message), t);
    g_signal_connect(t->view, "notify::uri", G_CALLBACK(on_uri), t);
    g_signal_connect(t->view, "notify::estimated-load-progress", G_CALLBACK(on_changed), t);
    g_signal_connect(t->view, "notify::is-playing-audio", G_CALLBACK(on_changed), t);
    g_signal_connect(t->view, "load-changed", G_CALLBACK(on_load), t);
    g_signal_connect(t->view, "mouse-target-changed", G_CALLBACK(on_hover), t);
    g_signal_connect(t->view, "decide-policy", G_CALLBACK(on_decide), t);
    WebKitFindController *fc = webkit_web_view_get_find_controller(t->view);
    g_signal_connect(fc, "counted-matches", G_CALLBACK(on_counted), t);
    g_signal_connect(fc, "failed-to-find-text", G_CALLBACK(on_not_found), t);
    g_signal_connect(t->view, "resource-load-started", G_CALLBACK(on_resource_started), t);
    g_signal_connect(t->view, "load-failed", G_CALLBACK(on_load_failed), t);
    g_signal_connect(t->view, "load-failed-with-tls-errors", G_CALLBACK(on_load_failed_tls), t);
    g_signal_connect(t->view, "context-menu", G_CALLBACK(on_context_menu), t);
    g_signal_connect(t->view, "create", G_CALLBACK(on_create), t);
    g_signal_connect(t->view, "close", G_CALLBACK(on_close_request), t);
    g_signal_connect(t->view, "script-dialog", G_CALLBACK(on_script_dialog), t);
    g_signal_connect(t->view, "button-press-event", G_CALLBACK(on_page_input), t);
    g_signal_connect(t->view, "key-press-event", G_CALLBACK(on_page_input), t);
    g_signal_connect(t->view, "touch-event", G_CALLBACK(on_page_touch), t);
    g_signal_connect(t->view, "scroll-event", G_CALLBACK(on_scroll_input), t);
    g_signal_connect(t->view, "notify::is-web-process-responsive", G_CALLBACK(on_responsive), t);
    g_signal_connect(t->view, "web-process-terminated", G_CALLBACK(on_terminated), t);
    g_signal_connect(t->view, "permission-request", G_CALLBACK(on_permission), t);
    g_signal_connect(t->view, "print", G_CALLBACK(on_print), t);
    gtk_box_pack_start(GTK_BOX(t->page), GTK_WIDGET(t->view), TRUE, TRUE, 0);
    gtk_widget_show(GTK_WIDGET(t->view));
    tab_icon(t);
}

static gboolean mem_opt(const char *key);

static WebKitSettings *make_settings(void) {
    WebKitSettings *s = webkit_settings_new();
    if (B.tuning) {
        g_object_set(s,
            "enable-webgl", B.gpu,
            "enable-webaudio", FALSE,
            "enable-media-stream", FALSE,
            "enable-smooth-scrolling", FALSE,
            "enable-page-cache", FALSE,
            "hardware-acceleration-policy", B.gpu ? WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS
                                                  : WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER,
            NULL);
    }
    webkit_settings_set_default_font_size(s, 16);
    /* For experiments: "enable-foo=false,enable-bar=true" sets engine switches. */
    const char *extra = g_getenv("SPARROW_TEST_SETTINGS");
    char **pairs = extra ? g_strsplit(extra, ",", -1) : NULL;
    for (int i = 0; pairs && pairs[i]; i++) {
        char *eq = strchr(pairs[i], '=');
        if (!eq) continue;
        *eq = 0;
        GParamSpec *ps = g_object_class_find_property(G_OBJECT_GET_CLASS(s), pairs[i]);
        if (ps && G_PARAM_SPEC_VALUE_TYPE(ps) == G_TYPE_BOOLEAN)
            g_object_set(s, pairs[i], g_str_equal(eq + 1, "true"), NULL);
    }
    g_strfreev(pairs);
    return s;
}

static const char frames_js[] =
    "(()=>{const seen=new WeakSet();"
    "const other=f=>{try{const u=new URL(f.getAttribute('src'),document.baseURI);"
    "return /^https?:/.test(u.protocol)&&u.host!==location.host?u:null}catch(e){return null}};"
    "const cover=f=>{if(seen.has(f))return;const u=f.hasAttribute('src')&&other(f);if(!u)return;"
    "const w=+f.getAttribute('width'),h=+f.getAttribute('height');if((w&&w<20)||(h&&h<20))return;"
    "seen.add(f);const b=document.createElement('button');b.type='button';"
    "b.textContent='Load embedded content from '+u.hostname;"
    "b.style.cssText='display:block;margin:4px 0;padding:12px;font:14px sans-serif;cursor:pointer';"
    "const was=f.style.display;f.style.display='none';f.before(b);"
    "b.addEventListener('click',e=>{if(!e.isTrusted)return;e.preventDefault();"
    "webkit.messageHandlers.frames.postMessage(1);"
    "setTimeout(()=>{f.style.display=was;f.src=f.getAttribute('src');b.remove()},400)})};"
    "const all=()=>document.querySelectorAll('iframe').forEach(cover);"
    "addEventListener('DOMContentLoaded',()=>{all();new MutationObserver(all)"
    ".observe(document,{subtree:true,childList:true,attributes:true,attributeFilter:['src']})})})()";

static WebKitUserScript *world_script(const char *source) {
    return webkit_user_script_new_for_world(source, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, WORLD, NULL, NULL);
}

static const char images_js[] =
#include "images.js.h"
;

static const char prefetch_js[] =
#include "prefetch.js.h"
;
static const char youtube_js[] =
#include "youtube.js.h"
;
static const char autoscroll_js[] =
#include "autoscroll.js.h"
;

static void make_scripts(void) {
    /* Notes that the user typed into a page, so its tab is not unloaded. */
    B.input_script = world_script(
        "(()=>{let s=new Set();addEventListener('input',e=>{if(!e.isTrusted)return;"
        "let k=e.target&&e.target.type==='password'?'password':'text';"
        "if(!s.has(k)){s.add(k);webkit.messageHandlers.dirty.postMessage(k)}},true)})()");
    for (int i = IMG_LARGE; i < IMG_MODES; i++) {
        char *src = g_strdup_printf("var swImages='%s';\n%s", image_modes[i], images_js);
        B.image_script[i] = world_script(src);
        g_free(src);
    }
    B.frames_script = webkit_user_script_new_for_world(frames_js,
        WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
        WORLD, NULL, NULL);
    /* Global Privacy Control, as scripts see it. This one runs in the page's own world,
     * where the site's code looks. */
    B.gpc_script = webkit_user_script_new(
        "try{Object.defineProperty(Navigator.prototype,'globalPrivacyControl',"
        "{get:function(){return true},configurable:true,enumerable:true})}catch(e){}",
        WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
        NULL, NULL);
    B.autoscroll_script = world_script(autoscroll_js);
    B.prefetch_script = world_script(prefetch_js);
    /* In the page's own world: it has to change the data the player reads. */
    B.youtube_script = webkit_user_script_new(youtube_js, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
    B.youtube_css = webkit_user_style_sheet_new(
        "#masthead-ad,#player-ads,.ytp-ad-module,.ytp-ad-overlay-container,.video-ads,"
        "ytd-ad-slot-renderer,ytd-in-feed-ad-layout-renderer,ytd-banner-promo-renderer,"
        "ytd-promoted-sparkles-web-renderer,ytd-display-ad-renderer,ytd-companion-slot-renderer,"
        "ytd-player-legacy-desktop-watch-ads-renderer,ytd-statement-banner-renderer,"
        "ytm-promoted-sparkles-web-renderer,ytm-companion-ad-renderer,ad-slot-renderer,"
        "ytm-ad-slot-renderer,.ytp-ad-image-overlay,.ytp-ce-element-show.ytp-ad{display:none!important}",
        WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
    B.dark_script = webkit_user_script_new_for_world(dark_js,
        WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
        WORLD, NULL, NULL);
    /* Invert the page, then invert pictures and embedded content back. */
    B.dark_css = webkit_user_style_sheet_new(
        "html[data-sw-dark]{filter:invert(1) hue-rotate(180deg)!important;"
        "background-color:#e8e6e3!important}"
        /* Pictures and video are flipped back. Vector graphics (logos, wordmarks,
         * diagrams) are left inverted, or black ones would vanish. */
        "html[data-sw-dark] :is(img:not([src$=\".svg\"]):not([src*=\".svg?\"])"
        ":not([src*=\".svg#\"]),video,canvas,iframe,embed,object,[style*=\"url(\"])"
        "{filter:invert(1) hue-rotate(180deg)!important}"
        /* PNG copies of vector diagrams are often transparent */
        "html[data-sw-dark] img[src*=\".svg.png\"]{background-color:#fff}",
        WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
    /* Blurred backdrops are very slow without a GPU. */
    if (B.tuning && !B.gpu)
        B.backdrop_css = webkit_user_style_sheet_new(
            "*{backdrop-filter:none!important;-webkit-backdrop-filter:none!important}",
            WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER, NULL, NULL);
}

/* A view with its own content manager and settings but no tab yet: the tab connects its
 * handlers when it takes the view (the spare page process, below, is made this way). */
static WebKitWebView *new_view_bare(WebKitWebContext *ctx) {
    WebKitUserContentManager *m = webkit_user_content_manager_new();
    webkit_user_content_manager_register_script_message_handler_in_world(m, "dirty", WORLD);
    webkit_user_content_manager_register_script_message_handler_in_world(m, "play", WORLD);
    webkit_user_content_manager_register_script_message_handler_in_world(m, "frames", WORLD);
    webkit_user_content_manager_register_script_message_handler_in_world(m, "held", WORLD);
    WebKitSettings *s = make_settings();
    WebKitWebsitePolicies *pol = webkit_website_policies_new_with_policies(
        "autoplay", WEBKIT_AUTOPLAY_DENY, NULL);
    WebKitWebView *v = g_object_new(WEBKIT_TYPE_WEB_VIEW,
        "web-context", ctx, "user-content-manager", m,
        "settings", s, "website-policies", pol, NULL);
    g_object_unref(m);
    g_object_unref(s);
    g_object_unref(pol);
    return v;
}

static WebKitWebView *spare_take(void);

static void make_view(Tab *t) {
    WebKitWebView *spare = t->priv ? NULL : spare_take();     /* its page process is already running */
    t->view = spare ? spare : new_view_bare(t->priv ? private_context() : B.ctx);
    WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(t->view);
    g_signal_connect(m, "script-message-received::dirty", G_CALLBACK(on_input_message), t);
    g_signal_connect(m, "script-message-received::play", G_CALLBACK(on_play_message), t);
    g_signal_connect(m, "script-message-received::frames", G_CALLBACK(on_frames_message), t);
    g_signal_connect(m, "script-message-received::held", G_CALLBACK(on_held_message), t);
    install_content(t, IMG_SHOW, FALSE, invert_all() ? DARK_AUTO : DARK_NONE, cfg_bool("gpc", TRUE));
    set_view_background(t->view, cfg_bool("dark", FALSE));
    connect_view(t);
    if (spare) g_object_unref(spare);                         /* the tab's box holds it now */
}

static void tab_load(Tab *t) {
    if (!t->view) make_view(t);
    t->used = g_get_monotonic_time();
    /* Until the blocker is ready nothing is fetched; see filters_done(). */
    if (B.filters_ready) {
        apply_site(t, t->uri);
        load_in_view(t);
    }
    gtk_widget_set_tooltip_text(t->label, t->title ? t->title : t->uri);
}

/* ---------- tabs ---------- */

static void on_tab_x(GtkButton *b, Tab *t) { tab_close(t, TRUE); }

/* Middle click on a tab closes it, right click opens its menu. */
static gboolean on_tab_click(GtkWidget *w, GdkEventButton *e, Tab *t) {
    if (e->button == 3 && e->type == GDK_BUTTON_PRESS) {
        show_tab_menu(t, e, NULL);
        return TRUE;
    }
    if (e->button != 2) return FALSE;
    tab_close(t, TRUE);
    return TRUE;
}

/* The more tabs there are, the narrower each one gets, so more stay in view. */
static void retune_tabs(void) {
    guint n = g_list_length(B.tabs);
    int chars = n <= 5 ? 12 : n <= 9 ? 9 : n <= 14 ? 7 : 5;
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        gtk_label_set_width_chars(GTK_LABEL(t->label), chars);
        gtk_label_set_max_width_chars(GTK_LABEL(t->label), chars + 4);
    }
}

static gboolean making_private;      /* the tab being made is a private one */

static Tab *tab_alloc(const char *uri) {
    Tab *t = g_new0(Tab, 1);
    t->priv = making_private;
    t->uri = g_strdup(uri);
    t->used = g_get_monotonic_time();
    t->page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_object_set_data(G_OBJECT(t->page), "tab", t);

    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    t->icon = icon_image("weather-clear-night-symbolic");
    t->label = gtk_label_new(NULL);
    show_name(t);
    gtk_label_set_ellipsize(GTK_LABEL(t->label), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(t->label), 12);
    gtk_label_set_max_width_chars(GTK_LABEL(t->label), 16);
    GtkWidget *x = icon_button("window-close-symbolic");
    gtk_button_set_relief(GTK_BUTTON(x), GTK_RELIEF_NONE);
    g_signal_connect(x, "clicked", G_CALLBACK(on_tab_x), t);
    gtk_box_pack_start(GTK_BOX(head), t->icon, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(head), t->label, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(head), x, FALSE, FALSE, 0);
    GtkWidget *clickable = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(clickable), FALSE);
    gtk_container_add(GTK_CONTAINER(clickable), head);
    g_signal_connect(clickable, "button-press-event", G_CALLBACK(on_tab_click), t);
    gtk_widget_show_all(clickable);

    B.tabs = g_list_append(B.tabs, t);
    gtk_widget_show(t->page);
    gtk_notebook_append_page(GTK_NOTEBOOK(B.book), t->page, clickable);
    gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(B.book), t->page, TRUE);
    gtk_container_child_set(GTK_CONTAINER(B.book), t->page, "tab-expand", FALSE,
                            "tab-fill", FALSE, NULL);       /* many tabs stay narrow */
    retune_tabs();
    return t;
}

static Tab *tab_new_private(const char *uri, gboolean focus) {
    making_private = TRUE;
    Tab *t = tab_new(uri, focus);
    making_private = FALSE;
    return t;
}

/* A tab opened from another one is private if that one is. */
static Tab *tab_new_from(Tab *from, const char *uri, gboolean focus) {
    return from && from->priv ? tab_new_private(uri, focus) : tab_new(uri, focus);
}

static Tab *tab_new(const char *uri, gboolean focus) {
    if (!focus) g_signal_handlers_block_by_func(B.book, on_switch, NULL);
    Tab *t = tab_alloc(uri);
    if (!focus) g_signal_handlers_unblock_by_func(B.book, on_switch, NULL);
    if (focus) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book),
                                      gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page));
        if (!t->view) tab_load(t);
        if (g_str_equal(uri, "sparrow:home")) gtk_widget_grab_focus(B.url);
    }
    /* A background tab is not fetched until it is first shown. */
    save_session();
    return t;
}

/* A page opened a window (bank statements, payment and login popups). */
static GtkWidget *on_create(WebKitWebView *v, WebKitNavigationAction *a, Tab *opener) {
    /* A clicked link needs no connection back to this page, so it becomes an
     * independent tab that can be unloaded later. Script and form popups stay
     * linked to their opener. */
    WebKitURIRequest *req = webkit_navigation_action_get_request(a);
    const char *uri = webkit_uri_request_get_uri(req);
    /* A real sign-in or payment needs one window, not a dozen. Scripts press links too. */
    gint64 now = g_get_monotonic_time();
    if (now - opener->opened_at > 2 * G_USEC_PER_SEC) opener->opened = 0;
    opener->opened_at = now;
    if (++opener->opened > 3) {
        status("Stopped a page from opening more windows.", 6);
        return NULL;
    }
    if (webkit_navigation_action_get_navigation_type(a) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED &&
        (g_str_has_prefix(uri, "https:") || g_str_has_prefix(uri, "http:"))) {
        char *to = link_for(uri, opener->uri);
        tab_new_from(opener, to, TRUE);
        g_free(to);
        return NULL;
    }
    making_private = opener->priv;
    Tab *t = tab_alloc("about:blank");
    making_private = FALSE;
    t->popup = TRUE;
    t->opener = opener;
    opener->children++;
    /* "related-view" alone gives the engine's own settings, with WebGL on and no driver for it */
    t->view = WEBKIT_WEB_VIEW(webkit_web_view_new_with_related_view(v));
    connect_view(t);
    g_signal_connect(webkit_web_view_get_user_content_manager(t->view),
                     "script-message-received::dirty", G_CALLBACK(on_input_message), t);
    g_signal_connect(t->view, "ready-to-show", G_CALLBACK(on_view_ready), t);
    return GTK_WIDGET(t->view);
}


static void reopen_tab(void) {
    char *uri = g_queue_pop_head(&closed_tabs);
    if (uri) tab_new(uri, TRUE);
    g_free(uri);
}

static Tab *site_tab;       /* the tab the site settings window was opened for */

static void tab_destroy(Tab *t) {
    drop_waiting_question(t->page);
    pause_end(t, SIGKILL);
    g_free(t->ltarget);
    gboolean shares_process = t->popup || t->opener || t->children;
    gboolean was_private = t->priv;
    if (t->uri && is_web(t->uri) && !t->priv && !t->ahead) {       /* private tabs leave no trace */
        g_queue_push_head(&closed_tabs, g_strdup(t->uri));
        if (g_queue_get_length(&closed_tabs) > 10) g_free(g_queue_pop_tail(&closed_tabs));
    }
    if (t->opener) t->opener->children--;
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *o = l->data;
        if (o->opener != t) continue;
        o->opener = NULL;           /* on its own now, with the rules and scripts of t in place */
        o->ads_on = t->ads_on; o->annoy_on = t->annoy_on; o->custom_on = t->custom_on;
        o->lite_on = t->lite_on; o->frames_on = t->frames_on; o->scripts3_on = t->scripts3_on;
        o->noscripts_on = t->noscripts_on; o->frames_script_on = t->frames_script_on;
        o->images = t->images; o->dark_on = t->dark_on; o->gpc_on = t->gpc_on;
        o->yt_on = t->yt_on; o->prefetch_on = t->prefetch_on; o->scroll_on = t->scroll_on;
    }
    B.tabs = g_list_remove(B.tabs, t);
    if (site_tab == t) site_tab = NULL;
    retune_tabs();
    if (t->view) {
        WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(t->view);
        g_signal_handlers_disconnect_by_data(m, t);
        g_signal_handlers_disconnect_by_data(t->view, t);
        if (B.tabs) dispose_view(t->view, shares_process);   /* else we are quitting */
        t->view = NULL;
    }
    GtkWidget *page = g_object_ref(t->page);
    gtk_widget_destroy(page);
    g_object_set_data(G_OBJECT(page), "tab", NULL);     /* late answers may still hold the page */
    g_object_unref(page);
    g_free(t->uri);
    g_free(t->title);
    g_clear_pointer(&t->favicon, cairo_surface_destroy);
    g_free(t->icon_url);
    g_free(t->login_site);
    g_free(t->warn_url);
    g_free(t->warn_key);
    g_free(t->warn_from);
    g_free(t->err_url);
    g_free(t->err_key);
    g_free(t->asked);
    g_free(t->pending);
    g_free(t);
    if (was_private) {              /* the last private tab takes its cookies and cache along */
        gboolean any = FALSE;
        for (GList *l = B.tabs; l; l = l->next) any |= ((Tab *)l->data)->priv;
        if (!any) g_clear_object(&B.pctx);
    }
    if (!B.tabs) {
        save_session();
        gtk_widget_destroy(B.win);
    } else {
        save_session();
        update_ui();
    }
}

static gboolean last_page_asked;     /* the last tab's page had its say; see leave_check() */

static void tab_close(Tab *t, gboolean ask_page) {
    /* Let a page with typed input ask "leave this page?", unless it is frozen and
     * could never answer. */
    if (ask_page && t->dirty) pause_end(t, SIGCONT);
    if (ask_page && t->view && t->dirty &&
        webkit_web_view_get_is_web_process_responsive(t->view)) {
        g_object_set_data(G_OBJECT(t->view), "closing", GINT_TO_POINTER(1));
        show_tab(t);                /* so the question is seen with its page */
        webkit_web_view_try_close(t->view);
        return;
    }
    if ((B.downloads || prints) && B.tabs && !B.tabs->next) {   /* the last tab: this quits, so ask first */
        last_page_asked = TRUE;         /* (its text still counts if the user then stays) */
        gtk_window_close(GTK_WINDOW(B.win));
        return;
    }
    tab_destroy(t);
}

static gboolean after_switch(gpointer d) {
    if (B.win) {
        Tab *t = current_tab();     /* the keys work on the page now, not on the address bar */
        if (t && t->view && is_web(t->uri) && gtk_widget_has_focus(B.url) &&
            !gtk_editable_get_selection_bounds(GTK_EDITABLE(B.url), NULL, NULL))
            gtk_widget_grab_focus(GTK_WIDGET(t->view));
        else if (!C.on && t && t->view && g_strcmp0(t->uri, "sparrow:home") == 0 && gtk_widget_get_visible(B.url))
            gtk_widget_grab_focus(B.url);       /* as when it was opened: type and go (on a phone the keyboard would jump up) */
        enforce_limit();
        update_ui();
        save_session();
        hide_hover();
        show_waiting_question();
        switcher_refill_idle(NULL);                 /* the list marks the tab shown */
        if (gtk_widget_get_visible(B.findbar)) find_run();   /* the bar follows the tab */
    }
    return G_SOURCE_REMOVE;
}

static void on_switch(GtkNotebook *nb, GtkWidget *page, guint n, gpointer d) {
    Tab *t = g_object_get_data(G_OBJECT(page), "tab");
    if (!t || !B.win) return;           /* pages also "switch" during teardown */
    t->used = g_get_monotonic_time();
    url_show(t);                /* an address half typed in the other tab does not come along */
    if (!t->view) tab_load(t);
    /* current_tab() still names the old page during this signal. */
    g_idle_add(after_switch, NULL);
}

static void save_session(void) {
    if (!B.win || gtk_widget_in_destruction(B.win)) return;
    GString *s = g_string_new(NULL);
    int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(B.book));
    int current = gtk_notebook_get_current_page(GTK_NOTEBOOK(B.book)), saved = 0, shown = 0;
    for (int i = 0; i < n; i++) {
        GtkWidget *w = gtk_notebook_get_nth_page(GTK_NOTEBOOK(B.book), i);
        Tab *t = g_object_get_data(G_OBJECT(w), "tab");
        if (!t || !t->uri || t->priv || t->ahead) { /* private tabs are not saved */
            if (i == current) shown = MAX(saved - 1, 0);
            continue;
        }
        if (i == current) shown = saved;
        g_string_append_printf(s, "%s\n", t->uri);
        saved++;
    }
    char *p = g_build_filename(B.datadir, "session", NULL);
    char *all = g_strdup_printf("%d\n%s", shown, s->str);
    static char *last;          /* a page load asks two or three times; each write waits for the disk */
    if (g_strcmp0(all, last) == 0) {
        g_free(all);
    } else if (g_file_set_contents_full(p, all, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL)) {
        g_free(last);
        last = all;
    } else {
        g_free(all);
    }
    g_free(p);
    g_string_free(s, TRUE);
}

/* A page can need more memory than there is, and take the browser with it. Then loading it
 * again at every start would leave no way in. A note says that a start is under way; it goes
 * when Sparrow has run for two minutes or ends by itself. TRUE if the last start left it. */
static char *start_note_file(void) { return g_build_filename(B.cachedir, "starting", NULL); }

static gboolean start_note_remove(gpointer d) {
    char *note = start_note_file(), *text = NULL;
    if (g_file_get_contents(note, &text, NULL, NULL) && atoi(text) == (int)getpid()) g_unlink(note);
    g_free(text);
    g_free(note);
    return G_SOURCE_REMOVE;
}

static GString *start_says;

/* What a start has to tell the user, all of it: the status line shows one text at a time. */
static void start_message(const char *text) {
    if (!start_says) start_says = g_string_new(NULL);
    g_string_append_printf(start_says, "%s%s", start_says->len ? "\n" : "", text);
}

static gboolean start_note_leave(void) {
    if (g_getenv("SPARROW_BENCH_URL")) return FALSE;
    char *note = start_note_file(), *text = NULL;
    int last = g_file_get_contents(note, &text, NULL, NULL) ? atoi(text) : 0;
    gboolean cut_short = last > 0 && last != (int)getpid() && kill(last, 0) != 0 && errno == ESRCH;
    g_free(text);
    text = g_strdup_printf("%d\n", (int)getpid());
    g_file_set_contents(note, text, -1, NULL);
    g_free(text);
    g_free(note);
    g_timeout_add_seconds(120, start_note_remove, NULL);
    return cut_short;
}

static gboolean restore_session(gboolean load) {
    char *p = g_build_filename(B.datadir, "session", NULL), *s = NULL;
    gboolean any = FALSE, wanted = cfg_bool("restore-session", TRUE);
    GError *e = NULL;
    gboolean got = wanted && g_file_get_contents(p, &s, NULL, &e);
    if (e && !g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
        char *aside = g_strconcat(p, ".damaged", NULL);     /* this session's would replace it */
        if (g_rename(p, aside) == 0)
            start_message("The list of your open tabs could not be read. It was kept as "
                          "\"session.damaged\".");
        g_free(aside);
    }
    g_clear_error(&e);
    if (got) {
        char **l = g_strsplit(s, "\n", -1);
        int cur = l[0] ? atoi(l[0]) : 0, n = 0;
        /* Block switch handling while filling, so only one tab is loaded. */
        g_signal_handlers_block_by_func(B.book, on_switch, NULL);
        /* A damaged file must not stop the browser: text that is not an address
         * (invalid UTF-8 crashes the engine's icon database) is skipped. */
        for (int i = 1; l[0] && l[i]; i++)
            if (g_utf8_validate(l[i], -1, NULL) && allowed_scheme(l[i])) {
                lookup_favicon(tab_alloc(l[i]));
                n++;
            }
        if (load) g_signal_handlers_unblock_by_func(B.book, on_switch, NULL);
        if (n) gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book), CLAMP(cur, 0, n - 1));
        /* started with a link: that is what gets loaded, not the tab shown last */
        if (!load) g_signal_handlers_unblock_by_func(B.book, on_switch, NULL);
        if (n) {
            Tab *t = current_tab();
            if (load && t && !t->view) tab_load(t);
            any = TRUE;
        }
        g_strfreev(l);
        g_free(s);
    }
    g_free(p);
    return any;
}

/* ---------- downloads ---------- */

/* Files that can run programs when opened. */
static gboolean runs_programs(const char *name) {
    static const char *const ext[] = { ".desktop", ".sh", ".run", ".bin", ".deb", ".appimage",
        ".py", ".pl", ".rb", ".jar", ".exe", ".bat", ".msi", ".service", ".rpm", ".apk",
        ".flatpak", ".flatpakref", ".flatpakrepo", ".snap", ".jnlp", ".com", ".cmd", ".scr",
        ".pif", ".lnk", ".vbs", ".ps1", ".bash", ".zsh", ".ksh", ".csh", ".fish", ".pyw",
        ".pyz", ".elf", NULL };
    char *low = g_ascii_strdown(name, -1);
    gboolean found = FALSE;
    for (int i = 0; ext[i]; i++) found |= g_str_has_suffix(low, ext[i]);
    g_free(low);
    return found;
}

/* The name a site gives a file, without a folder or characters that disguise it. */
static char *file_name(const char *suggested) {
    char *base = g_path_get_basename(suggested && *suggested ? suggested : "download");
    char *plain = plain_text(base);
    g_free(base);
    if (!*plain) {
        g_free(plain);
        return g_strdup("download");
    }
    if (strlen(plain) > 200) {          /* shorter, but keep the extension */
        const char *dot = strrchr(plain, '.');
        char *ext = g_strdup(dot && strlen(dot) < 12 ? dot : ""), *stem = cut_text(plain, 180);
        g_free(plain);
        plain = g_strconcat(stem, ext, NULL);
        g_free(stem);
        g_free(ext);
    }
    return plain;
}

static void save_download(WebKitDownload *dl, const char *suggested) {
    const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    char *fallback = g_build_filename(g_get_home_dir(), "Downloads", NULL);
    if (!dir || g_str_equal(dir, g_get_home_dir())) dir = fallback;
    g_mkdir_with_parents(dir, 0700);

    char *name = file_name(suggested);
    if (name[0] == '.' || name[0] == '/') name[0] = '_';
    char *path = g_build_filename(dir, name, NULL);
    /* a link pointing nowhere also counts: never write through one */
    for (int i = 1; g_file_test(path, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK); i++) {
        char *n2 = g_strdup_printf("%d-%s", i, name);
        g_free(path);
        path = g_build_filename(dir, n2, NULL);
        g_free(n2);
    }
    char *uri = g_filename_to_uri(path, NULL, NULL);
    webkit_download_set_destination(dl, uri);
    dm_add(dl, path, name);
    char *msg = g_strdup_printf("Downloading to %s", path);
    status(msg, 5);
    g_free(msg);
    g_free(uri);
    g_free(path);
    g_free(name);
    g_free(fallback);
}

static Tab *tab_of_view(WebKitWebView *v) {
    for (GList *l = B.tabs; v && l; l = l->next)
        if (((Tab *)l->data)->view == v) return l->data;
    return NULL;
}

/* A tab that was only opened to start a download is closed once it is saved.
 * Closing it any earlier would cancel the transfer. */
static gboolean close_empty_tab(gpointer t) {
    if (B.win && g_list_find(B.tabs, t) && g_list_length(B.tabs) > 1) {
        Tab *tab = t;
        if (tab->view && !tab->downloading && !webkit_back_forward_list_get_current_item(
                webkit_web_view_get_back_forward_list(tab->view)))
            tab_destroy(tab);
    }
    return G_SOURCE_REMOVE;
}

/* The engine's network process, or 0 if there is not exactly one. */
static int network_pid(void) {
    GDir *d = g_dir_open("/proc", 0, NULL);
    const char *n;
    int found = 0, many = 0;
    while (d && (n = g_dir_read_name(d))) {
        if (!g_ascii_isdigit(*n)) continue;
        char *path = g_strdup_printf("/proc/%s/stat", n), *s = NULL;
        g_file_get_contents(path, &s, NULL, NULL);
        const char *end = s ? strrchr(s, ')') : NULL;
        int parent = 0;
        if (end && strstr(s, "(WebKitNetwork") && sscanf(end + 1, " %*c %d", &parent) == 1 &&
            parent == getpid()) {
            found = atoi(n);
            many++;
        }
        g_free(s);
        g_free(path);
    }
    if (d) g_dir_close(d);
    return many == 1 ? found : 0;
}

/* When the network process dies, the engine reports no end for its downloads, and
 * cancelling one crashes inside the engine (seen with 2.54). */
static gboolean download_lost(WebKitDownload *dl) {
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(dl), "network"));
    return pid && kill(pid, 0) && errno == ESRCH;
}

static gboolean download_watch(gpointer p) {
    WebKitDownload *dl = p;
    if (g_object_get_data(G_OBJECT(dl), "over")) return G_SOURCE_REMOVE;
    if (!download_lost(dl)) return G_SOURCE_CONTINUE;
    GError *e = g_error_new_literal(WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_NETWORK,
                                    "the engine's network process stopped");
    g_signal_emit_by_name(dl, "failed", e);
    g_signal_emit_by_name(dl, "finished");
    g_error_free(e);
    return G_SOURCE_REMOVE;
}

static void download_cancel(WebKitDownload *dl) {
    if (!download_lost(dl) && !g_object_get_data(G_OBJECT(dl), "over")) webkit_download_cancel(dl);
}

typedef struct { WebKitDownload *dl; GtkWidget *page, *question; char *name; } Wanted;
static GList *unanswered;

/* A question from a tab in the background waits until that tab is looked at. */
static void show_waiting_question(void) {
    Tab *t = current_tab();
    for (GList *l = unanswered; t && l; l = l->next) {
        Wanted *w = l->data;
        if (w->page == t->page && !gtk_widget_get_visible(w->question)) gtk_widget_show(w->question);
    }
}

static void drop_waiting_question(GtkWidget *page) {
    for (GList *l = unanswered; l; l = l->next) {
        Wanted *w = l->data;
        if (w->page != page || gtk_widget_get_visible(w->question)) continue;
        gtk_dialog_response(GTK_DIALOG(w->question), GTK_RESPONSE_CANCEL);
        return;                         /* a tab asks one question at a time */
    }
}

static void download_answer(GtkDialog *dialog, int response, Wanted *w) {
    Tab *t = w->page ? g_object_get_data(G_OBJECT(w->page), "tab") : NULL;
    if (t && !g_list_find(B.tabs, t)) t = NULL;
    if (t) t->asking = FALSE;
    unanswered = g_list_remove(unanswered, w);
    if (response != GTK_RESPONSE_ACCEPT) {
        if (t) t->no_downloads = TRUE;
        download_cancel(w->dl);
    } else if (download_lost(w->dl) || g_object_get_data(G_OBJECT(w->dl), "over")) {
        status("The connection ended before the download could start. Try it again.", 8);
    } else {
        save_download(w->dl, w->name);
    }
    if (dialog) gtk_widget_destroy(GTK_WIDGET(dialog));
    g_object_unref(w->dl);
    g_clear_object(&w->page);
    g_free(w->name);
    g_free(w);
}

/* Every download comes through here, however the page started it (a link, a
 * redirect, a script clicking its own link), and nothing is written until the
 * user agrees. */
static gboolean on_destination(WebKitDownload *dl, const char *suggested, gpointer d) {
    Tab *t = tab_of_view(webkit_download_get_web_view(dl));
    if (!B.win || !gtk_widget_get_visible(B.win) || (t && (t->asking || t->no_downloads))) {
        webkit_download_cancel(dl);
        if (B.win) status("Blocked another download from this page.", 6);
        return TRUE;
    }
    /* Page loads are checked in on_decide; "save link" does not pass there. */
    WebKitURIResponse *res = webkit_download_get_response(dl);
    const char *asked = webkit_uri_request_get_uri(webkit_download_get_request(dl));
    const char *got = res ? webkit_uri_response_get_uri(res) : NULL;
    if ((asked && danger(asked)) || (got && danger(got))) {
        webkit_download_cancel(dl);
        status("Blocked a download from a site listed as dangerous.", 10);
        return TRUE;
    }
    char *name = file_name(suggested);
    /* where it comes from, which need not be the site on show */
    char *host = got && is_web(got) ? host_of(got) : t ? host_of(t->uri) : NULL;
    gboolean risky = runs_programs(name);
    char *safe = g_strdup(name);
    if (g_utf8_strlen(name, -1) > 100) {        /* both ends: the last letters say what it is */
        char *start = g_utf8_substring(name, 0, 70);
        const char *end = g_utf8_offset_to_pointer(name, g_utf8_strlen(name, -1) - 20);
        g_free(safe);
        safe = g_strdup_printf("%s ... %s\n(a long name, shortened here)", start, end);
        g_free(start);
    }

    GtkWidget *q = gtk_message_dialog_new(GTK_WINDOW(B.win),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        risky ? GTK_MESSAGE_WARNING : GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
        "Download this file?");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(q), "%s\nfrom %s%s", safe,
        host ? host : "this page", risky ? "\n\nThis kind of file can run programs on your "
        "computer. Only keep it if you trust the site and expected it." : "");
    gtk_dialog_add_buttons(GTK_DIALOG(q), "_Cancel", GTK_RESPONSE_CANCEL,
                           "_Download", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(q), risky ? GTK_RESPONSE_CANCEL
                                                         : GTK_RESPONSE_ACCEPT);
    Wanted *w = g_new0(Wanted, 1);
    w->dl = g_object_ref(dl);
    w->page = t ? g_object_ref(t->page) : NULL;
    w->name = g_strdup(name);
    w->question = q;
    unanswered = g_list_prepend(unanswered, w);
    if (t) t->asking = TRUE;
    g_signal_connect(q, "response", G_CALLBACK(download_answer), w);
    if (!t || t == current_tab()) gtk_widget_show(q);
    else status("A page in another tab wants to download a file. Go to that tab to answer.", 15);
    g_free(safe);
    g_free(host);
    g_free(name);
    return TRUE;                /* the destination follows with the answer */
}

static void on_dl_failed(WebKitDownload *dl, GError *e, gpointer d) {
    g_object_set_data(G_OBJECT(dl), "failed", GINT_TO_POINTER(1));
    dm_failed(dl, e);
    if (g_error_matches(e, WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER)) return;
    char *msg = g_strdup_printf("Download failed: %s", e->message);
    status(msg, 8);
    g_free(msg);
}

/* The engine also says "finished" when the server hangs up before the promised end. */
static gboolean cut_short(WebKitDownload *dl) {
    WebKitURIResponse *res = webkit_download_get_response(dl);
    SoupMessageHeaders *h = res ? webkit_uri_response_get_http_headers(res) : NULL;
    if (!h || soup_message_headers_get_encoding(h) != SOUP_ENCODING_CONTENT_LENGTH ||
        soup_message_headers_get_one(h, "Content-Encoding")) return FALSE;
    return webkit_download_get_received_data_length(dl) <
           (guint64)soup_message_headers_get_content_length(h);
}

static void on_dl_finished(WebKitDownload *dl, gpointer d) {
    B.downloads--;
    if (!g_object_get_data(G_OBJECT(dl), "failed") && cut_short(dl)) {
        GError *e = g_error_new_literal(WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_NETWORK,
                                        "the connection ended before the whole file arrived");
        on_dl_failed(dl, e, NULL);
        g_error_free(e);
    }
    dm_finished(dl);
    Tab *t = tab_of_view(webkit_download_get_web_view(dl));
    if (t && t->downloading) {
        t->downloading--;
        g_idle_add(close_empty_tab, t);
    }
    if (B.win && !g_object_get_data(G_OBJECT(dl), "failed")) {
        const char *dest = webkit_download_get_destination(dl);
        char *path = dest && g_str_has_prefix(dest, "file:") ? g_filename_from_uri(dest, NULL, NULL)
                                                              : g_strdup(dest);
        char *name = path ? g_path_get_basename(path) : NULL, *dir = path ? g_path_get_dirname(path) : NULL;
        char *home = g_strconcat(g_get_home_dir(), "/", NULL);
        char *shown = dir && g_str_has_prefix(dir, home) ? g_strconcat("~/", dir + strlen(home), NULL)
                                                         : g_strdup(dir);
        char *safe = name ? g_utf8_make_valid(name, -1) : NULL;
        char *msg = safe ? g_strdup_printf("Saved %s in %s", safe, shown) : g_strdup("Download finished.");
        status(msg, 10);
        g_free(msg); g_free(safe); g_free(shown); g_free(home); g_free(dir); g_free(name); g_free(path);
    }
    if (B.win && !B.downloads && !gtk_widget_get_visible(B.win)) gtk_widget_destroy(B.win);
    g_object_set_data(G_OBJECT(dl), "over", GINT_TO_POINTER(1));
    g_application_release(G_APPLICATION(B.app));
}

static void on_download(WebKitWebContext *c, WebKitDownload *dl, gpointer d) {
    B.downloads++;
    Tab *t = tab_of_view(webkit_download_get_web_view(dl));
    if (t) t->downloading++;
    g_application_hold(G_APPLICATION(B.app));   /* finish even if the window closes */
    g_signal_connect(dl, "decide-destination", G_CALLBACK(on_destination), NULL);
    g_signal_connect(dl, "failed", G_CALLBACK(on_dl_failed), NULL);
    g_signal_connect(dl, "finished", G_CALLBACK(on_dl_finished), NULL);
    g_object_set_data(G_OBJECT(dl), "network", GINT_TO_POINTER(network_pid()));
    g_object_set_data(G_OBJECT(dl), "private", GINT_TO_POINTER(c != B.ctx));
    g_timeout_add_seconds_full(G_PRIORITY_DEFAULT, 2, download_watch, g_object_ref(dl), g_object_unref);
}

/* ---------- ad filter loading ----------
 * Compiling the rules takes a few hundred MB for some seconds, so it is done
 * once by a short-lived child process and the result is cached on disk. */

static int cmpstr(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }

static GPtrArray *filter_files(const char *dir, const char *prefix) {
    GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
    GDir *d = g_dir_open(dir, 0, NULL);
    char *start = g_strconcat(prefix, "-", NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d)))
        if (g_str_has_prefix(n, start) && g_str_has_suffix(n, ".json"))
            g_ptr_array_add(a, g_strdup(n));
    if (d) g_dir_close(d);
    g_free(start);
    g_ptr_array_sort(a, cmpstr);
    return a;
}

/* Identifier that changes whenever the rule file does. */
static char *filter_id(const char *dir, const char *name) {
    char *p = g_build_filename(dir, name, NULL);
    GStatBuf st = {0};
    g_stat(p, &st);
    g_free(p);
    return g_strdup_printf("%s-%ld-%ld", name, (long)st.st_size, (long)st.st_mtime);
}

typedef struct { GMainLoop *loop; gboolean ok; char **have; gboolean damaged; } Compile;

static void compiled_before(GObject *o, GAsyncResult *r, gpointer d) {
    Compile *c = d;
    c->have = webkit_user_content_filter_store_fetch_identifiers_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r);
    g_main_loop_quit(c->loop);
}

static void compiled(GObject *o, GAsyncResult *r, gpointer d) {
    Compile *c = d;
    GError *e = NULL;
    WebKitUserContentFilter *f = webkit_user_content_filter_store_save_from_file_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r, &e);
    if (f) webkit_user_content_filter_unref(f);
    else {
        g_printerr("sparrow: filter: %s\n", e->message);
        c->damaged |= g_error_matches(e, WEBKIT_USER_CONTENT_FILTER_ERROR,
                                      WEBKIT_USER_CONTENT_FILTER_ERROR_INVALID_SOURCE);
        g_error_free(e);
        c->ok = FALSE;
    }
    g_main_loop_quit(c->loop);
}

/* Compiles every count-th rule file, starting at index: several of these run side
 * by side on a computer with cores and memory to spare. A part that is there already is
 * kept: on a slow computer this takes minutes, and Sparrow may be closed meanwhile. (The
 * engine puts a file in place only when it is complete.) Returns the exit code: 2 if a rule
 * file is damaged, 1 for other faults (no memory, no room on the disk). */
static int compile_filters(const char *filterdir, const char *storedir, const char *prefix,
                           guint index, guint count) {
    WebKitUserContentFilterStore *store = webkit_user_content_filter_store_new(storedir);
    GPtrArray *files = filter_files(filterdir, prefix);
    Compile c = { g_main_loop_new(NULL, FALSE), TRUE, NULL, FALSE };
    webkit_user_content_filter_store_fetch_identifiers(store, NULL, compiled_before, &c);
    g_main_loop_run(c.loop);
    guint mine = 0, finished = 0;
    for (guint i = 0; i < files->len; i++) mine += i % count == index;
    for (guint i = 0; i < files->len; i++) {
        if (i % count != index) continue;
        char *id = filter_id(filterdir, files->pdata[i]);
        char *p = g_build_filename(filterdir, files->pdata[i], NULL);
        GFile *gf = g_file_new_for_path(p);
        if (!c.have || !g_strv_contains((const char *const *)c.have, id)) {
            webkit_user_content_filter_store_save_from_file(store, id, gf, NULL, compiled, &c);
            g_main_loop_run(c.loop);
        }
        printf("PROGRESS %u %u\n", ++finished, mine);
        fflush(stdout);
        g_object_unref(gf);
        g_free(p);
        g_free(id);
    }
    return c.damaged ? 2 : c.ok ? 0 : 1;
}

static void reload_current(void);
/* Where compiled rules are kept. A measured browser uses its parent's. */
static char *filter_store_dir(void) {
    return g_getenv("SPARROW_FILTER_STORE") ? g_strdup(g_getenv("SPARROW_FILTER_STORE"))
                                            : g_build_filename(B.cachedir, "filters", NULL);
}

static void start_filters(FilterSet *set);
static void fetch_set(FilterSet *set);
static gboolean set_in_use(FilterSet *set);

static const char *set_name(FilterSet *set) {
    return set == &B.ads ? "ad and tracker rules"
         : set == &B.annoy ? "cookie notice and popup rules" : "your block lists";
}

static const char *set_dir(FilterSet *set) {
    static char *dir;
    if (set != &B.custom) return B.filterdir;
    if (!dir) dir = custom_dir();
    return dir;
}

/* The rule files of a set that should be in use. */
static GPtrArray *wanted_files(FilterSet *set) {
    GPtrArray *a = filter_files(set_dir(set), set->prefix);
    for (guint i = a->len; set == &B.custom && i > 0; i--) {
        char **part = g_strsplit(a->pdata[i - 1], "-", 3);    /* custom-ID-N.json */
        if (!part[1] || !list_enabled(part[1])) g_ptr_array_remove_index(a, i - 1);
        g_strfreev(part);
    }
    return a;
}

static gboolean have_custom(void) {
    GPtrArray *a = wanted_files(&B.custom);
    gboolean any = a->len > 0;
    g_ptr_array_unref(a);
    return any;
}

/* Before the first page can load this covers the window; later it is a strip
 * at the top and browsing carries on. */
static void progress_show(const char *what, double fraction) {
    if (!B.win || (B.quiet_update && B.filters_ready)) return;     /* background work stays out of sight */
    gboolean blocking = !B.filters_ready;
    gtk_label_set_text(GTK_LABEL(blocking ? B.notice_what : B.banner_what), what);
    GtkProgressBar *bar = GTK_PROGRESS_BAR(blocking ? B.notice_bar : B.banner_bar);
    if (fraction < 0) gtk_progress_bar_pulse(bar);
    else gtk_progress_bar_set_fraction(bar, fraction);
    gtk_widget_show(blocking ? B.notice : B.banner);
}

static void progress_hide(void) {
    if (!B.win || B.ads.busy || B.annoy.busy || B.custom.busy || B.updating || setup_active()) return;
    gtk_widget_hide(B.notice);
    gtk_widget_hide(B.banner);
    B.quiet_update = FALSE;         /* the background update, if any, is over */
}

/* The small rule sets (scripts and frames of other sites, fonts and media, all scripts)
 * are prepared at start-up too. The first page must not load before they are ready, or it
 * would slip through them: a warm cache of the big lists made that likely. */
static int small_pending;
static gboolean ready_waiting;

static void filters_done(void) {
    if (B.filters_ready) return;
    if (small_pending > 0) { ready_waiting = TRUE; return; }
    B.filters_ready = TRUE;
    tmark("block lists loaded");
    progress_hide();
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (t->view && !t->opener) tab_load(t);
    }
    update_ui();
}

/* Put newly loaded rules into every open page. */
static void reinstall_filters(void) {
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (!t->view || t->opener) continue;
        webkit_user_content_manager_remove_all_filters(
            webkit_web_view_get_user_content_manager(t->view));
        t->ads_on = t->annoy_on = t->lite_on = t->custom_on = FALSE;
        t->frames_on = t->scripts3_on = t->noscripts_on = FALSE;
        apply_site(t, t->uri);
    }
}

static void remove_dir(const char *path);
static char *find_filters(const char *self);

/* Rule files that were fetched and do not compile were cut short, by a power cut for example.
 * The ones that came with Sparrow take their place until new ones are fetched, which is due at
 * the next quiet moment. FALSE if those are in use already. */
static gboolean lists_fall_back(void) {
    char *fetched = g_build_filename(B.datadir, "filters", NULL);
    gboolean mine = g_str_equal(B.filterdir, fetched);
    if (mine) {
        g_printerr("sparrow: the fetched block lists are damaged; using the included ones\n");
        remove_dir(fetched);
        state_set_time("lists-updated", 0);
        g_free(B.filterdir);
        B.filterdir = find_filters(B.self);
        load_clean_rules();
        push_clean();
        status("The block lists were damaged. The ones that came with Sparrow are in use until "
               "new ones are downloaded.", 20);
    }
    g_free(fetched);
    return mine;
}

/* Part of the ad blocking is missing: the shield must not say that all is well. */
static gboolean ads_incomplete(void) {
    return B.ads.ready && B.ads.filters->len < MAX(B.ads.wanted, 1);
}

static void set_finished(FilterSet *set) {
    if (set->damaged && set != &B.custom && lists_fall_back()) {
        g_clear_pointer(&set->incoming, g_ptr_array_unref);
        set->busy = set->damaged = set->mended = FALSE;
        fetch_set(set);
        FilterSet *other = set == &B.ads ? &B.annoy : &B.ads;
        if (other->started) fetch_set(other);
        return;
    }
    GPtrArray *old = set->filters;
    set->filters = set->incoming;
    set->incoming = NULL;
    g_ptr_array_unref(old);
    gboolean first_time = !set->ready;
    set->ready = TRUE;
    set->busy = FALSE;
    if (set->starved && set->filters->len < set->wanted) {
        status("Too little memory to prepare the block lists, so ads may show. Close other programs "
               "and start Sparrow again.", 60);
    } else if (!set->filters->len && set != &B.custom && set_in_use(set)) {
        char *msg = g_strdup_printf("Could not load the %s.", set_name(set));
        status(msg, 10);
        g_free(msg);
    } else if (set->filters->len < set->wanted) {
        char *msg = g_strdup_printf("Part of the %s could not be loaded, so not everything is "
                                    "blocked.", set_name(set));
        status(msg, 20);
        g_free(msg);
    }
    set->starved = FALSE;
    if (!B.filters_ready) {
        /* First pages are held back until every wanted set is loaded. The sets
         * are prepared one after the other to keep peak memory down. */
        if (set == &B.ads && (cfg_bool("hide-annoyances", FALSE) || setup_active()))
            start_filters(&B.annoy);
        else if (set != &B.custom && have_custom())
            start_filters(&B.custom);
        else if (setup_active())
            setup_video();
        else
            filters_done();
    } else if (B.win) {
        progress_hide();
        reinstall_filters();
        /* Reload only for rules just switched on, and never over typed input:
         * an update arriving in the background must not disturb the page. */
        Tab *t = current_tab();
        if (first_time && set_in_use(set) && t && !t->dirty) reload_current();
    }
    if (set->again) {
        set->again = FALSE;
        fetch_set(set);
    }
}

static void bad_removed(GObject *o, GAsyncResult *r, gpointer d) {
    FilterSet *set = d;
    webkit_user_content_filter_store_remove_finish(WEBKIT_USER_CONTENT_FILTER_STORE(o), r, NULL);
    if (--set->pending) return;
    g_clear_pointer(&set->bad, g_ptr_array_unref);
    g_clear_pointer(&set->incoming, g_ptr_array_unref);
    set->busy = FALSE;
    fetch_set(set);                         /* finds them missing, and compiles them */
}

/* A compiled file that does not load was damaged, for example cut short when the power went.
 * It is made anew, or its part of the blocking would stay off without a word. (The engine
 * itself deals with files of its other versions.) */
static void set_loaded(FilterSet *set) {
    if (!set->bad || set->mended) {
        if (!set->bad) set->mended = FALSE;
        g_clear_pointer(&set->bad, g_ptr_array_unref);
        set_finished(set);
        return;
    }
    set->mended = TRUE;
    set->pending = set->bad->len;
    for (guint i = 0; i < set->bad->len; i++)
        webkit_user_content_filter_store_remove(B.store, set->bad->pdata[i], NULL, bad_removed, set);
}

typedef struct { FilterSet *set; char *id; } Loading;

static void filter_loaded(GObject *o, GAsyncResult *r, gpointer d) {
    Loading *l = d;
    FilterSet *set = l->set;
    WebKitUserContentFilter *f = webkit_user_content_filter_store_load_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r, NULL);
    if (f) {
        g_ptr_array_add(set->incoming, f);
        g_free(l->id);
    } else {
        if (!set->bad) set->bad = g_ptr_array_new_with_free_func(g_free);
        g_ptr_array_add(set->bad, l->id);
    }
    g_free(l);
    if (--set->pending == 0) set_loaded(set);
}

/* The cookie notice rules are compiled at set-up and at every update, so that
 * switching them on later is instant; they are only kept loaded while used. */
static gboolean set_in_use(FilterSet *set) {
    return set != &B.annoy || cfg_bool("hide-annoyances", FALSE);
}

static void load_filters(FilterSet *set) {
    GPtrArray *files = wanted_files(set);
    set->incoming = g_ptr_array_new_with_free_func(
        (GDestroyNotify)webkit_user_content_filter_unref);
    if (!set_in_use(set)) {
        set->wanted = 0;
        g_ptr_array_unref(files);
        set_finished(set);
        return;
    }
    set->pending = set->wanted = files->len;
    for (guint i = 0; i < files->len; i++) {
        Loading *l = g_new0(Loading, 1);
        l->set = set;
        l->id = filter_id(set_dir(set), files->pdata[i]);
        webkit_user_content_filter_store_load(B.store, l->id, NULL, filter_loaded, l);
    }
    if (!files->len) set_finished(set);
    g_ptr_array_unref(files);
}

/* One or more compiler processes for a set of rules, and how far each has got. */
typedef struct { FilterSet *set; int running; guint done[8], total[8]; } Helper;
typedef struct { Helper *h; int index; GSubprocess *proc; GDataInputStream *out; } HelperJob;

static void helper_exited(GObject *o, GAsyncResult *r, gpointer d) {
    HelperJob *j = d;
    Helper *h = j->h;
    if (!g_subprocess_wait_check_finish(j->proc, r, NULL)) {
        if (g_subprocess_get_if_exited(j->proc) && g_subprocess_get_exit_status(j->proc) == 2)
            h->set->damaged = TRUE;
        else if (g_subprocess_get_if_signaled(j->proc))
            h->set->starved = TRUE;
        else
            status("Could not prepare the content filters.", 10);
    }
    g_object_unref(j->out);
    g_object_unref(j->proc);
    g_free(j);
    if (--h->running > 0) return;           /* the others are still working */
    FilterSet *set = h->set;
    g_free(h);
    load_filters(set);
}

static void helper_line(GObject *o, GAsyncResult *r, gpointer d) {
    HelperJob *j = d;
    Helper *h = j->h;
    char *line = g_data_input_stream_read_line_finish_utf8(j->out, r, NULL, NULL);
    if (!line) {
        g_subprocess_wait_check_async(j->proc, NULL, helper_exited, j);
        return;
    }
    unsigned done, total;
    if (sscanf(line, "PROGRESS %u %u", &done, &total) == 2 && total) {
        h->done[j->index] = done;
        h->total[j->index] = total;
        guint all_done = 0, all = 0;
        for (int i = 0; i < 8; i++) { all_done += h->done[i]; all += h->total[i]; }
        char *what = g_strdup_printf("%sreparing %s: part %u of %u",
            setup_active() ? "Step 2 of 3: p" : "P", set_name(h->set), all_done, all);
        progress_show(what, (double)all_done / all);
        g_free(what);
    }
    g_free(line);
    g_data_input_stream_read_line_async(j->out, G_PRIORITY_DEFAULT, NULL, helper_line, j);
}

/* How many compilers to run at once. Each takes a few hundred MB for a few
 * seconds, so the extra ones need cores and free memory, and can be switched off. */
static int compile_jobs(guint files) {
    if (!cfg_bool("parallel-compile", FALSE)) return 1;
    long free_mb = meminfo_mb("MemAvailable:");
    int jobs = MIN(MIN((int)g_get_num_processors(), 4), (int)files);
    while (jobs > 1 && free_mb < jobs * 900L) jobs--;
    return MAX(jobs, 1);
}

static void filter_removed(GObject *o, GAsyncResult *r, gpointer d) {
    webkit_user_content_filter_store_remove_finish(WEBKIT_USER_CONTENT_FILTER_STORE(o), r, NULL);
}

static void fetched_ids(GObject *o, GAsyncResult *r, gpointer d) {
    FilterSet *set = d;
    char **have = webkit_user_content_filter_store_fetch_identifiers_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r);
    GPtrArray *files = wanted_files(set);
    GHashTable *want = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    char *start = g_strconcat(set->prefix, "-", NULL);
    gboolean missing = FALSE;
    for (guint i = 0; i < files->len; i++) {
        char *id = filter_id(set_dir(set), files->pdata[i]);
        if (!have || !g_strv_contains((const char *const *)have, id)) missing = TRUE;
        g_hash_table_add(want, id);
    }
    for (int i = 0; have && have[i]; i++)      /* drop outdated compiled rules */
        if (g_str_has_prefix(have[i], start) && !g_hash_table_contains(want, have[i]))
            webkit_user_content_filter_store_remove(B.store, have[i], NULL, filter_removed, NULL);

    Helper *h = NULL;
    if (missing) {
        char *storedir = filter_store_dir();   /* the compilers must write where we read */
        int jobs = compile_jobs(files->len);
        h = g_new0(Helper, 1);
        h->set = set;
        for (int i = 0; i < jobs; i++) {
            char *index = g_strdup_printf("%d", i), *count = g_strdup_printf("%d", jobs);
            GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL, B.self,
                "--compile-filters", set_dir(set), storedir, set->prefix, index, count, NULL);
            g_free(index);
            g_free(count);
            if (!p) continue;
            HelperJob *j = g_new0(HelperJob, 1);
            j->h = h;
            j->index = i;
            j->proc = p;
            j->out = g_data_input_stream_new(g_subprocess_get_stdout_pipe(p));
            h->running++;
            g_data_input_stream_read_line_async(j->out, G_PRIORITY_DEFAULT, NULL, helper_line, j);
        }
        g_free(storedir);
        if (h->running) {
            char *what = g_strdup_printf("Preparing %s...", set_name(set));
            progress_show(what, 0);
            g_free(what);
        } else {
            g_clear_pointer(&h, g_free);
        }
    }
    if (!h) load_filters(set);
    g_free(start);
    g_hash_table_unref(want);
    g_ptr_array_unref(files);
    g_strfreev(have);
}

static void fetch_set(FilterSet *set) {
    if (set->busy) {                /* its lists changed while it was being built: once more after */
        set->again = TRUE;
        return;
    }
    set->busy = TRUE;
    webkit_user_content_filter_store_fetch_identifiers(B.store, NULL, fetched_ids, set);
}

/* Compiles if needed, then loads. Safe to call again. */
static void start_filters(FilterSet *set) {
    if (set->started) return;
    set->started = TRUE;
    fetch_set(set);
}

/* ---------- updating the block lists ---------- */

static char *find_converter(void) {
    if (g_getenv("SPARROW_CONVERTER")) return g_strdup(g_getenv("SPARROW_CONVERTER"));   /* testing */
    char *dir = g_path_get_dirname(B.self);
    char *p = g_build_filename(dir, "tools", "make-filters.py", NULL);
    if (!g_file_test(p, G_FILE_TEST_EXISTS)) {
        g_free(p);
        p = g_build_filename(dir, "..", "share", "sparrow", "make-filters.py", NULL);
    }
    g_free(dir);
    return p;
}

static void remove_dir(const char *path) {
    GDir *d = g_dir_open(path, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        char *f = g_build_filename(path, n, NULL);
        g_unlink(f);
        g_free(f);
    }
    if (d) g_dir_close(d);
    g_rmdir(path);
}

static gboolean pulse(gpointer d) {
    if (B.updating) progress_show("Downloading new block lists...", -1);
    return B.updating;
}

/* Downloads and converts the lists into "filters.new". NULL if not possible. */
static GSubprocess *start_converter(void) {
    char *python = g_find_program_in_path("python3");
    char *script = find_converter();
    char *out = g_build_filename(B.datadir, "filters.new", NULL);
    char *sec = security_dir();
    remove_dir(out);            /* leftovers of an interrupted attempt */
    GSubprocess *p = NULL;
    if (python && g_file_test(script, G_FILE_TEST_EXISTS))
        p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL,
                             python, "-I", script, "-o", out, "--security", sec, NULL);
    g_free(sec);
    g_free(out);
    g_free(script);
    g_free(python);
    return p;
}

/* Takes the new lists into use, or throws them away. */
static gboolean adopt_lists(gboolean ok) {
    char *fresh = g_build_filename(B.datadir, "filters.new", NULL);
    char *live = g_build_filename(B.datadir, "filters", NULL);
    char *old = g_build_filename(B.datadir, "filters.old", NULL);
    if (ok) {                           /* never trust an exit code alone */
        GPtrArray *made = filter_files(fresh, "ads");
        ok = made->len > 0;
        g_ptr_array_unref(made);
    }
    if (ok) {
        /* the address cleaning rules come from a server of their own: without new ones, the
         * last ones stay, not the older ones that came with Sparrow */
        char *rules = g_build_filename(fresh, "clean.rules", NULL);
        char *last = g_build_filename(live, "clean.rules", NULL);
        if (!g_file_test(rules, G_FILE_TEST_EXISTS)) {
            GFile *from = g_file_new_for_path(last), *to = g_file_new_for_path(rules);
            g_file_copy(from, to, G_FILE_COPY_NONE, NULL, NULL, NULL, NULL);
            g_object_unref(from);
            g_object_unref(to);
        }
        g_free(rules);
        g_free(last);
        /* at every moment one of the two is there (see find_filters()) */
        remove_dir(old);
        g_rename(live, old);
        ok = g_rename(fresh, live) == 0;
        if (ok) remove_dir(old);
        else g_rename(old, live);
    }
    g_free(old);
    load_host_lists();          /* these are fetched even if the rest failed */
    if (ok) {
        g_free(B.filterdir);
        B.filterdir = g_strdup(live);
        purge_cache();              /* what was cached under the old rules */
        load_clean_rules();         /* for pages opened from now on */
        save_state("lists");
        state_set_time("lists-updated", g_get_real_time() / G_USEC_PER_SEC);
    } else {
        remove_dir(fresh);
    }
    g_free(fresh);
    g_free(live);
    return ok;
}

static gboolean security_missing(void);

static void update_exited(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    B.updating = FALSE;
    if (adopt_lists(ok)) {
        fetch_set(&B.ads);
        if (B.annoy.started) fetch_set(&B.annoy);
        else start_filters(&B.annoy);
        if (cfg_bool("block-dangerous", TRUE) && security_missing())
            status("Block lists downloaded, but the lists of dangerous sites could not be; "
                   "Sparrow will try again within the hour.", 12);
        status(B.quiet_update ? "Block lists updated in the background." : "Block lists downloaded.", 6);
    } else {
        status(B.quiet_update ? "Could not update the block lists in the background; it will try "
                                "again later. The old lists are still in use."
                              : "Updating the block lists failed. The old lists are still in use.", 10);
    }
    progress_hide();
}

static void update_lists(void) {
    if (B.updating || B.ads.busy || B.annoy.busy) return;
    GSubprocess *p = start_converter();
    if (p) {
        B.updating = TRUE;
        pulse(NULL);
        g_timeout_add(500, pulse, NULL);
        g_subprocess_wait_check_async(p, NULL, update_exited, NULL);
    } else {
        status("Updating needs python3 and the Sparrow list converter.", 8);
    }
}

/* ---------- keeping the security lists fresh ---------- */

static gboolean security_refreshing;

static gboolean security_missing(void) {
    char *dir = security_dir();
    gboolean missing = FALSE;
    const char *names[] = { "phishing.hosts", "malware.hosts" };
    for (int i = 0; i < 2; i++) {
        char *f = g_build_filename(dir, names[i], NULL);
        missing |= !g_file_test(f, G_FILE_TEST_EXISTS);
        g_free(f);
    }
    g_free(dir);
    return missing;
}

static void security_updated(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    security_refreshing = FALSE;
    load_host_lists();
    if (!ok && B.win)
        status(security_missing()
                   ? "Could not download the lists of dangerous sites yet; Sparrow will try again soon."
                   : "Could not refresh the lists of dangerous sites; the older copy is in use.", 10);
}

/* They are small and go stale within days. */
static void refresh_security(void) {
    if (!cfg_bool("block-dangerous", TRUE)) return;
    char *dir = security_dir();
    char *file = g_build_filename(dir, "phishing.hosts", NULL);
    GStatBuf st;
    char *other = g_build_filename(dir, "malware.hosts", NULL);
    GStatBuf st2;
    gint64 limit = (cfg_bool("low-bandwidth", FALSE) ? 7 : 1) * 24 * 3600;
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    gboolean fresh = g_stat(file, &st) == 0 && g_stat(other, &st2) == 0 &&
                     now - MIN(st.st_mtime, st2.st_mtime) < limit &&
                     MAX(st.st_mtime, st2.st_mtime) <= now + 86400;     /* the clock was wrong then */
    g_free(other);
    if (security_refreshing) fresh = TRUE;
    char *python = g_find_program_in_path("python3"), *script = find_converter();
    if (!fresh && python && g_file_test(script, G_FILE_TEST_EXISTS)) {
        GSubprocess *p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL,
            python, "-I", script, "--security", dir, "--security-only", NULL);
        if (p) {
            security_refreshing = TRUE;
            g_subprocess_wait_check_async(p, NULL, security_updated, NULL);
        }
    }
    g_free(python);
    g_free(script);
    g_free(file);
    g_free(dir);
}

/* ---------- the user's own block lists ---------- */

static void save_lists(void) {
    char *p = g_build_filename(B.confdir, "custom-lists.ini", NULL);
    g_key_file_save_to_file(B.lists, p, NULL);
    g_free(p);
}

/* Puts the current choice of lists into effect. */
static void apply_custom_lists(void) {
    purge_cache();
    save_lists();
    load_host_lists();
    B.custom.started = TRUE;
    fetch_set(&B.custom);
}

static GSubprocess *start_list_conversion(const char *id) {
    char *source = g_key_file_get_string(B.lists, id, "source", NULL);
    char *python = g_find_program_in_path("python3"), *script = find_converter();
    char *dir = custom_dir();
    GSubprocess *p = NULL;
    if (source && python && g_file_test(script, G_FILE_TEST_EXISTS))
        p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
            NULL, python, "-I", script, "-o", dir, "--custom", id, source, NULL);
    g_free(source);
    g_free(python);
    g_free(script);
    g_free(dir);
    return p;
}

static void remove_list(const char *id) {
    char *dir = custom_dir();
    GDir *d = g_dir_open(dir, 0, NULL);
    char *dash = g_strdup_printf("custom-%s-", id), *dot = g_strdup_printf("custom-%s.", id);
    const char *n;
    while (d && (n = g_dir_read_name(d)))
        if (g_str_has_prefix(n, dash) || g_str_has_prefix(n, dot)) {
            char *f = g_build_filename(dir, n, NULL);
            g_unlink(f);
            g_free(f);
        }
    if (d) g_dir_close(d);
    g_key_file_remove_group(B.lists, id, NULL);
    g_free(dash);
    g_free(dot);
    g_free(dir);
}

static int list_rules(const char *id) {
    char *dir = custom_dir(), *name = g_strdup_printf("custom-%s.count", id);
    char *p = g_build_filename(dir, name, NULL), *s = NULL;
    int n = g_file_get_contents(p, &s, NULL, NULL) ? atoi(s) : 0;
    g_free(s);
    g_free(p);
    g_free(name);
    g_free(dir);
    return n;
}

/* Installs the latest yt-dlp into Sparrow's data folder. */
static GSubprocess *start_ytdlp_installer(void) {
    char *dir = g_path_get_dirname(B.self);
    char *script = g_build_filename(dir, "tools", "get-ytdlp.py", NULL);
    if (!g_file_test(script, G_FILE_TEST_EXISTS)) {
        g_free(script);
        script = g_build_filename(dir, "..", "share", "sparrow", "get-ytdlp.py", NULL);
    }
    char *python = g_find_program_in_path("python3");
    char *dest = g_build_filename(B.datadir, "yt-dlp", NULL);
    GSubprocess *p = NULL;
    if (python && g_file_test(script, G_FILE_TEST_EXISTS))
        p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL,
                             python, "-I", script, dest, NULL);
    g_free(dest);
    g_free(python);
    g_free(script);
    g_free(dir);
    return p;
}

static gboolean have_own_ytdlp(void) {
    char *p = g_build_filename(B.datadir, "yt-dlp", NULL);
    gboolean ok = g_file_test(p, G_FILE_TEST_IS_EXECUTABLE);
    g_free(p);
    return ok;
}

static gboolean have_program(const char *name) {
    char *p = g_find_program_in_path(name);
    g_free(p);
    return p != NULL;
}

static gboolean setup_active(void);
static gboolean have_state(const char *key);
#include "deps.h"

/* ---------- first launch ----------
 * Before the first page: fetch current block lists, compile them, install the
 * video helper. Every network step can be skipped and has a time limit; the
 * bundled lists are the fallback. What failed is retried quietly later. */

enum { SETUP_OFF, SETUP_LISTS, SETUP_COMPILE, SETUP_VIDEO, SETUP_MPV, SETUP_BENCH };

static struct {
    int step;
    GSubprocess *proc;
    guint limit, pulse;
    gint64 compile_began;
} setup;

static gboolean setup_active(void) { return setup.step != SETUP_OFF; }

static void stop_setup_helper(void) {
    if (setup.proc) g_subprocess_force_exit(setup.proc);
}

static GKeyFile *state_file(char **path) {
    *path = g_build_filename(B.datadir, "setup.ini", NULL);
    GKeyFile *k = g_key_file_new();
    g_key_file_load_from_file(k, *path, G_KEY_FILE_NONE, NULL);
    return k;
}

static gboolean have_state(const char *key) {
    char *p;
    GKeyFile *k = state_file(&p);
    gboolean v = g_key_file_get_boolean(k, "setup", key, NULL);
    g_key_file_free(k);
    g_free(p);
    return v;
}

static void save_state(const char *key) {
    char *p;
    GKeyFile *k = state_file(&p);
    g_key_file_set_boolean(k, "setup", key, TRUE);
    g_key_file_save_to_file(k, p, NULL);
    g_key_file_free(k);
    g_free(p);
}

static void setup_step(int step, const char *what) {
    setup.step = step;
    gtk_label_set_text(GTK_LABEL(B.notice_what), what);
    gtk_widget_set_visible(B.setup_skip, step != SETUP_COMPILE);
    gtk_widget_set_visible(B.setup_mpv, step == SETUP_MPV);
    gtk_widget_set_visible(B.notice_bar, step != SETUP_MPV && step != SETUP_BENCH);
    gtk_widget_set_visible(B.setup_bench, step == SETUP_BENCH);
    gtk_button_set_label(GTK_BUTTON(B.setup_skip),
        step == SETUP_LISTS ? "Skip: use the included lists"
        : step == SETUP_BENCH ? "No, start browsing" : "Continue without video");
}

static gboolean setup_pulse(gpointer d) {
    if (setup.proc) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(B.notice_bar));
    return G_SOURCE_CONTINUE;
}

static gboolean setup_too_slow(gpointer d) {
    setup.limit = 0;
    if (setup.proc) g_subprocess_force_exit(setup.proc);
    return G_SOURCE_REMOVE;
}

static void setup_run(GSubprocess *p, GAsyncReadyCallback done) {
    const char *t = g_getenv("SPARROW_SETUP_TIMEOUT");     /* seconds; for testing */
    setup.proc = p;
    setup.limit = g_timeout_add_seconds(t ? atoi(t) : 120, setup_too_slow, NULL);
    g_subprocess_wait_check_async(p, NULL, done, NULL);
}

static gboolean setup_helper_ended(GObject *o, GAsyncResult *r) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    if (setup.limit) g_source_remove(setup.limit);
    setup.limit = 0;
    g_clear_object(&setup.proc);
    return ok;
}

static void setup_finish(void) {
    if (!setup_active()) return;
    gtk_widget_hide(B.setup_bench);
    setup.step = SETUP_OFF;
    if (setup.pulse) g_source_remove(setup.pulse);
    setup.pulse = 0;
    mpv_done = NULL;
    save_state("ran");
    if (!B.win) return;
    g_timeout_add_seconds(1, deps_check, NULL);     /* it waited for the first launch to end */
    gtk_widget_set_sensitive(B.toolbar, TRUE);
    gtk_widget_set_sensitive(B.book, TRUE);
    if (C.bottom) gtk_widget_set_sensitive(C.bottom, TRUE);
    gtk_widget_hide(B.setup_skip);
    gtk_widget_hide(B.setup_mpv);
    filters_done();
}

static int estimate_total(gboolean synth, gboolean thorough);
static void show_benchmark_window(void);

/* Optional, and skipped where nobody is there to answer (tests). */
static void setup_offer_test(void) {
    if (g_getenv("SPARROW_NO_TEST_OFFER")) {
        setup_finish();
        return;
    }
    int minutes = estimate_total(FALSE, FALSE);
    char *s = g_strdup_printf("Optional: optimize Sparrow for this computer. It can load common "
        "sites ahead so they open faster, and test which settings suit this machine (about %d "
        "minute%s). Nothing is changed by itself. You can do it later from Settings, This "
        "computer.", minutes, minutes == 1 ? "" : "s");
    setup_step(SETUP_BENCH, s);
    g_free(s);
}

static void show_optimize_window(void);

static void on_setup_bench(GtkButton *b, gpointer d) {
    setup_finish();
    show_optimize_window();
}

static void setup_ask_mpv(void) {
    if (!B.win || !setup_active()) return;
    if (have_program("mpv")) {
        setup_offer_test();
        return;
    }
    setup_step(SETUP_MPV, "To play videos outside the browser, Sparrow also needs the mpv "
                          "player. Installing it asks for your password.");
}

static void setup_video_done(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = setup_helper_ended(o, r);
    if (!B.win || setup.step != SETUP_VIDEO) return;        /* skipped meanwhile */
    if (!ok) status("The video helper could not be downloaded; it will be retried later.", 10);
    setup_ask_mpv();
}

static void setup_video(void) {
    if (setup.compile_began) {          /* a measure of this computer's speed */
        char *path;
        GKeyFile *k = state_file(&path);
        g_key_file_set_double(k, "setup", "compile-seconds",
                              (g_get_monotonic_time() - setup.compile_began) / 1e6);
        g_key_file_save_to_file(k, path, NULL);
        g_key_file_free(k);
        g_free(path);
        setup.compile_began = 0;
    }
    /* Everything required is done: quitting during the video steps or the
     * optional questions must not repeat it all at the next start. */
    if (setup_active()) save_state("ran");
    GSubprocess *p = have_own_ytdlp() ? NULL : start_ytdlp_installer();
    if (p) {
        setup_step(SETUP_VIDEO, "Step 3 of 3: downloading the video helper (yt-dlp)...");
        setup_run(p, setup_video_done);
    } else {
        setup_step(SETUP_VIDEO, "");
        setup_ask_mpv();
    }
}

static void setup_compile(void) {
    setup.compile_began = g_get_monotonic_time();
    setup_step(SETUP_COMPILE, "Step 2 of 3: preparing the ad blocker...");
    start_filters(&B.ads);      /* continues with setup_video() */
}

static void setup_lists_done(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = setup_helper_ended(o, r);
    if (!B.win || setup.step != SETUP_LISTS) {
        adopt_lists(FALSE);
        return;
    }
    if (!adopt_lists(ok))
        status("Could not download new block lists; using the included ones.", 10);
    setup_compile();
}

static void on_setup_skip(GtkButton *b, gpointer d) {
    int step = setup.step;
    if (setup.proc) g_subprocess_force_exit(setup.proc);
    if (step == SETUP_LISTS) {
        save_state("lists");                /* a choice: do not retry */
        setup_compile();
    } else if (step == SETUP_BENCH) {
        setup_finish();
    } else {
        save_state("video-skipped");
        setup_offer_test();
    }
}

static void on_setup_mpv(GtkButton *b, gpointer d) {
    mpv_done = setup_ask_mpv;
    install_mpv();
}

static void setup_start(void) {
    gtk_widget_set_sensitive(B.toolbar, FALSE);
    gtk_widget_set_sensitive(B.book, FALSE);    /* Tab goes to the buttons, not to the page under them */
    if (C.bottom) gtk_widget_set_sensitive(C.bottom, FALSE);       /* the phone layout's buttons */
    gtk_label_set_markup(GTK_LABEL(B.notice_title),
        "<span size='xx-large' weight='bold'>Setting up Sparrow</span>");
    gtk_label_set_markup(GTK_LABEL(B.notice_text),
        "<span size='large'>This happens once and can take a few minutes on an old computer. "
        "Your pages open when it is done.</span>");
    gtk_widget_show(B.setup_search);
    gtk_widget_show(B.notice);
    setup.pulse = g_timeout_add(400, setup_pulse, NULL);
    GSubprocess *p = start_converter();
    setup_step(SETUP_LISTS, "Step 1 of 3: downloading current block lists...");
    if (p) setup_run(p, setup_lists_done);
    else setup_compile();
}

static void retry_video_quietly(GObject *o, GAsyncResult *r, gpointer d) {
    if (g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL))
        status("The video helper is installed.", 5);
    g_object_unref(o);
}

/* On later launches, finish what could not be done the first time. */
static gboolean setup_retry(gpointer d) {
    if (!B.win) return G_SOURCE_REMOVE;
    if (B.ads.busy || B.annoy.busy) return G_SOURCE_CONTINUE;
    if (!have_state("lists")) update_lists();
    else refresh_security();
    if (!have_own_ytdlp() && !have_state("video-skipped")) {
        GSubprocess *p = start_ytdlp_installer();
        if (p) g_subprocess_wait_check_async(p, NULL, retry_video_quietly, NULL);
    }
    return G_SOURCE_REMOVE;
}

static void small_saved(void) {
    if (--small_pending == 0 && ready_waiting) {
        ready_waiting = FALSE;
        filters_done();
    }
}

static void lite_saved(GObject *o, GAsyncResult *r, gpointer d) {
    B.lite_filter = webkit_user_content_filter_store_save_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r, NULL);
    small_saved();
}

static void simple_saved(GObject *o, GAsyncResult *r, gpointer d) {
    *(WebKitUserContentFilter **)d = webkit_user_content_filter_store_save_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(o), r, NULL);
    small_saved();
}

static void save_rule(const char *id, const char *types, WebKitUserContentFilter **into) {
    char *json = g_strdup_printf("[{\"trigger\":{\"url-filter\":\".*\",\"load-type\":[\"third-party\"],"
        "\"resource-type\":[\"%s\"]},\"action\":{\"type\":\"block\"}}]", types);
    GBytes *b = g_bytes_new_take(json, strlen(json));
    webkit_user_content_filter_store_save(B.store, id, b, NULL, simple_saved, into);
    g_bytes_unref(b);
}

/* A compiler that was killed (memory short, power gone) leaves its unfinished file, named
 * by the engine with six random letters, and nobody else would ever delete it. */
static void remove_unfinished(const char *storedir) {
    GDir *d = g_dir_open(storedir, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        if (!g_str_has_prefix(n, "ContentRuleList-") || strlen(n) != 22 || strchr(n + 16, '-')) continue;
        char *p = g_build_filename(storedir, n, NULL);
        GStatBuf st;
        if (g_lstat(p, &st) == 0 && g_get_real_time() / G_USEC_PER_SEC - st.st_mtime > 24 * 3600)
            g_unlink(p);                /* a newer one may still be in the making */
        g_free(p);
    }
    if (d) g_dir_close(d);
}

static void init_filters(void) {
    /* A measured browser reuses its parent's compiled rules. */
    char *storedir = filter_store_dir();
    remove_unfinished(storedir);
    B.store = webkit_user_content_filter_store_new(storedir);
    g_free(storedir);
    B.ads = (FilterSet){ .prefix = "ads", .filters = g_ptr_array_new() };
    B.annoy = (FilterSet){ .prefix = "annoy", .filters = g_ptr_array_new() };
    B.custom = (FilterSet){ .prefix = "custom", .filters = g_ptr_array_new() };
    load_host_lists();
    small_pending = 4;              /* lite, third-party frames, third-party scripts, all scripts */
    static const char lite[] =
        "[{\"trigger\":{\"url-filter\":\".*\",\"resource-type\":[\"font\",\"media\"]},"
        "\"action\":{\"type\":\"block\"}}]";
    GBytes *b = g_bytes_new_static(lite, sizeof lite - 1);
    webkit_user_content_filter_store_save(B.store, "lite", b, NULL, lite_saved, NULL);
    g_bytes_unref(b);
    /* A third-party "document" is always a frame inside another page. */
    save_rule("third-party-frames", "document", &B.frames_filter);
    save_rule("third-party-scripts", "script", &B.scripts3_filter);
    static const char all_scripts[] =
        "[{\"trigger\":{\"url-filter\":\".*\",\"resource-type\":[\"script\"]},"
        "\"action\":{\"type\":\"block\"}}]";
    GBytes *js = g_bytes_new_static(all_scripts, sizeof all_scripts - 1);
    webkit_user_content_filter_store_save(B.store, "all-scripts", js, NULL, simple_saved,
                                          &B.noscripts_filter);
    g_bytes_unref(js);
}

/* ---------- actions and toolbar ---------- */

enum { SHIELD_NA, SHIELD_OFF, SHIELD_ON };

/* Drawn here so the state is visible with any icon theme. */
static cairo_surface_t *shield_surface(int size, int state) {
    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *c = cairo_create(img);
    cairo_scale(c, size / 16.0, size / 16.0);
    cairo_move_to(c, 8, 1);
    cairo_line_to(c, 14, 3);
    cairo_curve_to(c, 14, 9, 12, 13, 8, 15);
    cairo_curve_to(c, 4, 13, 2, 9, 2, 3);
    cairo_close_path(c);
    cairo_set_line_width(c, 1.5);
    if (state == SHIELD_ON) {
        cairo_set_source_rgb(c, 0.16, 0.55, 0.27);
        cairo_fill(c);
        cairo_set_source_rgb(c, 1, 1, 1);
        cairo_set_line_width(c, 2);
        cairo_move_to(c, 5, 7.8);
        cairo_line_to(c, 7.2, 10);
        cairo_line_to(c, 11.2, 5.5);
        cairo_stroke(c);
    } else if (state == SHIELD_OFF) {
        cairo_set_source_rgb(c, 0.85, 0.40, 0.05);
        cairo_stroke(c);
        cairo_set_line_width(c, 2);
        cairo_move_to(c, 2, 14);
        cairo_line_to(c, 14, 2);
        cairo_stroke(c);
    } else {
        double dash[] = { 2, 1.5 };
        cairo_set_source_rgb(c, 0.55, 0.55, 0.55);
        cairo_set_dash(c, dash, 2, 0);
        cairo_stroke(c);
        cairo_set_dash(c, NULL, 0, 0);
        cairo_move_to(c, 5.5, 8);
        cairo_line_to(c, 10.5, 8);
        cairo_stroke(c);
    }
    cairo_destroy(c);
    return img;
}

/* number >= 0 draws that count in a badge over the corner. */
static void set_shield_badge(GtkWidget *image, int size, int state, int number) {
    cairo_surface_t *s = shield_surface(size, state);
    if (number > 0) {
        cairo_t *c = cairo_create(s);
        char text[8];
        g_snprintf(text, sizeof text, number > 99 ? "99+" : "%d", number);
        cairo_select_font_face(c, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(c, size * 0.46);
        cairo_text_extents_t e;
        cairo_text_extents(c, text, &e);
        double w = MIN(e.x_advance + 3, size), h = size * 0.5;
        cairo_set_source_rgb(c, 0.75, 0.1, 0.1);
        cairo_rectangle(c, size - w, size - h, w, h);
        cairo_fill(c);
        cairo_set_source_rgb(c, 1, 1, 1);
        cairo_move_to(c, size - w + (w - e.x_advance) / 2, size - h * 0.18);
        cairo_show_text(c, text);
        cairo_destroy(c);
    }
    gtk_image_set_from_surface(GTK_IMAGE(image), s);
    cairo_surface_destroy(s);
}

static void set_shield_image(GtkWidget *image, int size, int state) {
    set_shield_badge(image, size, state, 0);
}

/* Blocking only means something for web pages. */
static gboolean is_web(const char *uri) {
    return uri && (g_str_has_prefix(uri, "http:") || g_str_has_prefix(uri, "https:"));
}

static void update_shield(Tab *t) {
    Tab *p = t->opener ? t->opener : t;       /* popups follow their opener */
    int state, number = 0;
    char *tip;
    if (!is_web(t->uri)) {
        state = SHIELD_NA;
        tip = g_strdup("Blocking is not used on this page. Click for settings.");
    } else if (!B.filters_ready) {
        state = SHIELD_NA;
        tip = g_strdup("The block lists are still being prepared.");
    } else if (p->ads_on && ads_incomplete()) {
        state = SHIELD_OFF;
        tip = g_strdup("Part of the block lists could not be loaded, so ads may show. Settings, "
                       "Blocking: update the block lists.");
    } else if (p->ads_on) {
        state = SHIELD_ON;
        number = t->blocked;
        tip = g_strdup_printf("Blocking ads and trackers.\n%d request%s blocked on this page.",
                              t->blocked, t->blocked == 1 ? "" : "s");
    } else {
        state = SHIELD_OFF;
        tip = g_strdup("Ads and trackers are not blocked on this page. Click for options.");
    }
    gtk_widget_set_tooltip_text(gtk_widget_get_ancestor(B.shield_img, GTK_TYPE_BUTTON), tip);
    g_free(tip);
    if (!cfg_bool("shield-count", FALSE)) number = 0;
    if (state != B.shield_state || number != B.shield_number) {
        set_shield_badge(B.shield_img, 20, state, number);
        B.shield_state = state;
        B.shield_number = number;
    }
}

static void update_star(Tab *t) {
    gtk_widget_set_sensitive(B.star, !g_str_has_prefix(t->uri, "sparrow:") &&
                                     !g_str_has_prefix(t->uri, "about:"));
    if (g_strcmp0(B.star_uri, t->uri) == 0) return;   /* avoid rereading the file */
    g_free(B.star_uri);
    B.star_uri = g_strdup(t->uri);
    gboolean on = is_bookmarked(t->uri);
    gtk_button_set_image(GTK_BUTTON(B.star), icon_image(
        on ? "starred-symbolic" : "non-starred-symbolic"));
    gtk_widget_set_tooltip_text(B.star, on ? "Edit or remove this bookmark (Ctrl+D)" : "Bookmark this page (Ctrl+D)");
}

static void on_light(GtkToggleButton *b, gpointer d);

static void update_light_button(Tab *t) {
    char *h = is_web(t->uri) ? host_of(t->uri) : NULL;
    gboolean on = site_light(h);
    gtk_widget_set_sensitive(B.light_button, h && B.lightdir && !t->opener);
    /* By function: Debian 12's GLib (2.74) matches nothing by signal alone, and the
     * button then "clicked itself" for ever, switching the view on and off. */
    g_signal_handlers_block_by_func(B.light_button, on_light, NULL);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(B.light_button), on);
    g_signal_handlers_unblock_by_func(B.light_button, on_light, NULL);
    gtk_widget_set_tooltip_text(B.light_button, on
        ? "Simple view is on for this site. Click for the full pages."
        : "Simple view for this site: no downloaded scripts; articles and YouTube are simplified.");
    g_free(h);
}

/* "https://your-bank.example@thief.example/" must not look like your bank. */
static char *without_userinfo(const char *uri) {
    const char *start = strstr(uri, "://");
    if (!is_web(uri) || !start) return g_strdup(uri);
    start += 3;
    size_t authority = strcspn(start, "/?#");
    const char *at = NULL;
    for (size_t i = 0; i < authority; i++)
        if (start[i] == '@') at = start + i;
    if (!at) return g_strdup(uri);
    return g_strdup_printf("%.*s%s", (int)(start - uri), uri, at + 1);
}

/* The tab's own address in the address bar, in place of anything typed there. The page may change
 * its address just before the user types: what was selected stays selected, so that the first key
 * replaces the address. Added to it, the words of a search would take the address along. */
/* The bar shows the start of a very long address: GTK takes seconds for a megabyte. The rest
 * is kept here for reloading, editing and copying it. */
enum { URL_SHOWN = 4000 };
static char *url_rest;

static char *url_whole(const char *text) {
    return url_rest && g_str_has_suffix(text, "\u2026")
        ? g_strdup_printf("%.*s%s", (int)(strlen(text) - strlen("\u2026")), text, url_rest) : g_strdup(text);
}

static void on_url_copy(GtkEntry *e, gpointer cut) {
    int from, to;
    if (!url_rest || !gtk_editable_get_selection_bounds(GTK_EDITABLE(e), &from, &to) ||
        to < gtk_entry_get_text_length(e)) return;
    char *part = gtk_editable_get_chars(GTK_EDITABLE(e), from, to), *whole = url_whole(part);
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), whole, -1);
    g_signal_stop_emission_by_name(e, cut ? "cut-clipboard" : "copy-clipboard");
    if (cut) gtk_editable_delete_selection(GTK_EDITABLE(e));
    g_free(whole);
    g_free(part);
}

static void url_show(Tab *t) {
    GtkEditable *bar = GTK_EDITABLE(B.url);
    char *shown = without_userinfo(t->uri);
    g_clear_pointer(&url_rest, g_free);
    if (strlen(shown) > URL_SHOWN) {
        char *start = cut_text(shown, URL_SHOWN);
        url_rest = g_strdup(shown + strlen(start));
        g_free(shown);
        shown = g_strconcat(start, "\u2026", NULL);
        g_free(start);
    }
    const char *text = g_str_equal(t->uri, "sparrow:home") ? "" : shown;
    if (!g_str_equal(gtk_entry_get_text(GTK_ENTRY(B.url)), text)) {
        int from = 0, to = 0, at = gtk_editable_get_position(bar);
        gboolean some = gtk_editable_get_selection_bounds(bar, &from, &to);
        gboolean all = to - from == gtk_entry_get_text_length(GTK_ENTRY(B.url));     /* or empty */
        B.updating_url = TRUE;
        gtk_entry_set_text(GTK_ENTRY(B.url), text);
        B.updating_url = FALSE;
        if (gtk_widget_has_focus(B.url)) {
            if (all || some) gtk_editable_select_region(bar, 0, -1);
            else gtk_editable_set_position(bar, at);
        }
    }
    g_free(shown);
    g_object_set_data(G_OBJECT(B.url), "edited", NULL);
}

static void update_ui(void) {
    Tab *t = current_tab();
    if (!t) return;
    WebKitWebView *v = t->view;
    gtk_widget_set_sensitive(B.back, v && webkit_web_view_can_go_back(v));
    gtk_widget_set_sensitive(B.fwd, v && webkit_web_view_can_go_forward(v));
    gboolean loading = v && webkit_web_view_is_loading(v);
    gtk_image_set_from_icon_name(
        GTK_IMAGE(gtk_button_get_image(GTK_BUTTON(B.reload))),
        loading ? "process-stop-symbolic" : "view-refresh-symbolic", GTK_ICON_SIZE_BUTTON);

    /* Never overwrite an address the user is in the middle of typing. */
    gboolean typing = gtk_widget_has_focus(B.url) &&
                      g_object_get_data(G_OBJECT(B.url), "edited");
    if (!typing) url_show(t);
    double p = loading ? webkit_web_view_get_estimated_load_progress(v) : 0;
    gtk_entry_set_progress_fraction(GTK_ENTRY(B.url), p);
    /* a long address that was typed or pasted: show its start, where the site's name is */
    if (!gtk_widget_has_focus(B.url) && gtk_editable_get_position(GTK_EDITABLE(B.url)) != 0)
        gtk_editable_set_position(GTK_EDITABLE(B.url), 0);

    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags err = 0;
    const char *icon = NULL, *tip = NULL;
    if (g_str_has_prefix(t->uri, "https:") && v &&
        webkit_web_view_get_tls_info(v, &cert, &err) && !err) {
        icon = "channel-secure-symbolic";
        tip = "Encrypted connection. Click for this site's settings.";
    } else if (g_str_has_prefix(t->uri, "http:")) {
        icon = "channel-insecure-symbolic";
        tip = "Not encrypted: do not enter passwords. Click for this site's settings.";
    }
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(B.url), GTK_ENTRY_ICON_PRIMARY, icon);
    gtk_entry_set_icon_tooltip_text(GTK_ENTRY(B.url), GTK_ENTRY_ICON_PRIMARY, tip);

    update_shield(t);
    update_star(t);
    update_light_button(t);
    char *named = cut_text(t->title ? t->title
        : is_web(t->uri) || g_str_has_prefix(t->uri, "file:") ? t->uri : "New tab", 200);
    char *title = g_strdup_printf("%s - Sparrow%s", named, t->priv ? " (private)" : "");
    g_free(named);
    GtkStyleContext *url_style = gtk_widget_get_style_context(B.url);
    if (t->priv) gtk_style_context_add_class(url_style, "private");
    else gtk_style_context_remove_class(url_style, "private");
    gtk_window_set_title(GTK_WINDOW(B.win), title);
    g_free(title);
}

static void reload_current(void) {
    Tab *t = current_tab();
    if (!t || !t->view) return;
    user_acts(t);
    pause_end(t, SIGCONT);
    apply_site(t, t->uri);
    webkit_web_view_reload(t->view);
}

static void toggle_site(const char *key, gboolean def) {
    Tab *t = current_tab();
    char *h = t ? host_of(t->uri) : NULL;
    if (!h) return;
    purge_cache();
    site_set(h, key, !site_get(h, key, def));
    reload_current();
    update_ui();
    g_free(h);
}

static void save_config(void) {
    char *p = g_build_filename(B.confdir, "config.ini", NULL);
    if (!g_key_file_save_to_file(B.cfg, p, NULL) && B.win)
        status("Could not save the settings. Is the disk full?", 8);
    g_free(p);
}


static void zoom(double delta) {
    Tab *t = current_tab();
    if (!t || !t->view) return;
    double z = delta ? webkit_web_view_get_zoom_level(t->view) + delta : 1.0;
    z = CLAMP(z, 0.5, 3.0);
    webkit_web_view_set_zoom_level(t->view, z);
    char *msg = g_strdup_printf("Zoom %.0f%%%s", z * 100, delta ? "" : " (reset)");
    status(msg, 2);
    g_free(msg);
}

static void print_page(void) {
    Tab *t = current_tab();
    if (!t || !t->view) return;
    WebKitPrintOperation *op = webkit_print_operation_new(t->view);
    on_print(t->view, op, NULL);
    webkit_print_operation_run_dialog(op, GTK_WINDOW(B.win));
    g_object_unref(op);
}

/* Sparrow's own copy of yt-dlp if installed, else the system one. */
static char *ytdlp_path(void) {
    char *own = g_build_filename(B.datadir, "yt-dlp", NULL);
    if (g_file_test(own, G_FILE_TEST_IS_EXECUTABLE)) return own;
    g_free(own);
    return g_find_program_in_path("yt-dlp");
}

typedef struct { GSubprocess *proc; GDataInputStream *out; char *error; } Player;

static void play_failed(const char *error, const char *advice) {
    if (!B.win) return;
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(B.win), GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "The video could not be played");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d),
        "%s\n\n%s", error ? error : "mpv stopped with an error.",
        advice ? advice : "This usually means yt-dlp is out of date. Use \"Install or update the "
        "video helper\" under Settings, Video.");
    g_signal_connect(d, "response", G_CALLBACK(gtk_widget_destroy), NULL);
    gtk_widget_show_all(d);
}

static void player_exited(GObject *o, GAsyncResult *r, gpointer d) {
    Player *p = d;
    if (players_running > 0) players_running--;
    g_subprocess_wait_finish(p->proc, r, NULL);
    /* 0 is a normal end or the user closing it; 4 is a signal such as Ctrl+C. */
    if (g_subprocess_get_if_exited(p->proc)) {
        int status = g_subprocess_get_exit_status(p->proc);
        if (status == 1 || status == 2 || status == 3) play_failed(p->error, NULL);
    } else {
        play_failed("mpv crashed.", "If it happens again, update your system, or try the "
                    "other choices under Settings, Video.");
    }
    g_object_unref(p->out);
    g_object_unref(p->proc);
    g_free(p->error);
    g_free(p);
}

/* The pipe has to be read to the end, or mpv would stall once it filled. */
static void player_line(GObject *o, GAsyncResult *r, gpointer d) {
    Player *p = d;
    char *line = g_data_input_stream_read_line_finish(p->out, r, NULL, NULL);
    if (!line) {
        g_subprocess_wait_async(p->proc, NULL, player_exited, p);
        return;
    }
    /* Keep the first useful error: yt-dlp's explains the rest. */
    if (strstr(line, "ERROR") && (!p->error || !strstr(p->error, "ERROR"))) {
        g_free(p->error);
        p->error = g_utf8_make_valid(line, -1);
    } else if (!p->error && *line) {
        p->error = g_utf8_make_valid(line, -1);
    }
    g_free(line);
    g_data_input_stream_read_line_async(p->out, G_PRIORITY_DEFAULT, NULL, player_line, p);
}

static GtkWidget *text(const char *markup);

/* height 0: sound only */
static void play_url(const char *url, int height) {
    if (!g_str_has_prefix(url, "http:") && !g_str_has_prefix(url, "https:")) return;
    char *mpv = g_find_program_in_path("mpv"), *ytdlp = ytdlp_path();
    if (!mpv) {
        status("Install mpv to play videos outside the browser.", 6);
        g_free(ytdlp);
        return;
    }
    char *helper = ytdlp ? g_strconcat("--script-opts=ytdl_hook-ytdl_path=", ytdlp, NULL) : NULL;
    /* H.264 first (the cheapest to decode), never AV1 if there is a choice, and
     * if nothing is small enough, whatever the site has. */
    char *format = height ? g_strdup_printf("--ytdl-format="
        "bv*[height<=%d][vcodec^=avc1]+ba/bv*[height<=%d][vcodec!^=av01]+ba/"
        "b[height<=%d]/bv*[height<=%d]+ba/b",
        height, height, height, height) : g_strdup("--ytdl-format=ba/b");
    const char *argv[] = { mpv, "--force-window=immediate", "--msg-level=all=error", format,
        /* mpv's default buffer would crowd out the rest of a small machine */
        "--demuxer-max-bytes=20MiB", "--demuxer-max-back-bytes=5MiB",
        /* mpv leaves the decoders of ARM boards out of its automatic choice */
        cfg_bool("board-video-decoder", FALSE) ? "--hwdec=v4l2m2m-copy" : "--hwdec=auto-safe" };
    const char *all[16] = { 0 };
    int n = 0;
    for (guint i = 0; i < G_N_ELEMENTS(argv); i++) all[n++] = argv[i];
    /* No 3D graphics: the X11 ways. On Wayland (phones) mpv keeps its own choice: its
     * shared-memory output (wlshm) failed before the first frame under both wlroots
     * compositors tried (phoc and cage), and a video that does not play is worse. */
    if (cfg_bool("light-video-output", FALSE) && !on_wayland())
        all[n++] = "--vo=xv,x11";
    if (!height) all[n++] = "--vid=no";
    if (helper) all[n++] = helper;
    all[n++] = "--";            /* nothing after this is taken as an option */
    all[n++] = url;
    GSubprocess *proc = g_subprocess_newv(all,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE, NULL);
    if (proc) {
        players_running++;
        Player *p = g_new0(Player, 1);
        p->proc = proc;
        p->out = g_data_input_stream_new(g_subprocess_get_stdout_pipe(proc));
        g_data_input_stream_read_line_async(p->out, G_PRIORITY_DEFAULT, NULL, player_line, p);
        status("Opening in mpv. This can take a while on a slow computer.", 10);
    } else {
        play_failed("mpv could not be started.", "Installing mpv again with your system's package "
                    "manager may help.");
    }
    g_free(format);
    g_free(helper);
    g_free(ytdlp);
    g_free(mpv);
}

static const int qualities[] = { 0, 240, 360, 480, 720, 1080 };
static const char *const quality_names[] = {
    "Sound only", "240p", "360p", "480p", "720p", "1080p" };

static int quality_index(int height) {
    int best = 0;
    for (guint i = 0; i < G_N_ELEMENTS(qualities); i++)
        if (qualities[i] <= height) best = i;
    return best;
}

/* An estimate of what this computer plays without stuttering. */
static int suggested_quality(void) {
    long ram = total_ram_mb();
    guint cores = g_get_num_processors();
    gboolean graphics = FALSE;
    for (int i = 128; i < 136; i++) {
        char *node = g_strdup_printf("/dev/dri/renderD%d", i);
        graphics |= sys_exists(node);
        g_free(node);
    }
    char *khz = sys_read("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
    long mhz = khz ? atol(khz) / 1000 : 0;                      /* 0: not known */
    g_free(khz);
    int i = 4;                                                  /* 720p */
    if (ram >= 3500 && cores >= 4 && graphics) i = 5;
    if (ram < 1900 || cores <= 2 || !graphics) i = 3;
    if (ram < 950 || cores < 2) i = 2;
#if defined(__x86_64__) || defined(__i386__)
    if (!__builtin_cpu_supports("sse4.1")) i = MIN(i, 2);
    else if (!__builtin_cpu_supports("avx")) i = MIN(i, 3);
    if (mhz > 0 && mhz < 1500 && i > 1) i--;
#else
    /* ARM: a Raspberry Pi 5 (2.4 GHz) is the class of a PC, a Pi 4 (1.5-1.8) and a Pi 3
     * (1.2-1.4) are not; a Zero 2 (1.0) is slower still. An estimate, not measured. */
    i = MIN(i, mhz >= 2200 ? 4 : 3);
    if (mhz > 0 && mhz < 1100 && i > 1) i--;
#endif
    if (cfg_bool("light-video-output", FALSE)) i = MIN(i, 3);   /* no 3D graphics */

    /* No more than the screen can show. */
    GdkDisplay *display = gdk_display_get_default();
    GdkMonitor *monitor = display && B.win && gtk_widget_get_window(B.win)
        ? gdk_display_get_monitor_at_window(display, gtk_widget_get_window(B.win)) : NULL;
    if (monitor) {
        GdkRectangle r;
        gdk_monitor_get_geometry(monitor, &r);
        int lines = r.height * gdk_monitor_get_scale_factor(monitor);
        while (i > 2 && qualities[i] > lines + 100) i--;
    }
    return qualities[i];
}

static struct { GtkWidget *dialog, *combo, *always; char *url; } Quality;

static void quality_answer(GtkDialog *d, int response, gpointer unused) {
    int i = gtk_combo_box_get_active(GTK_COMBO_BOX(Quality.combo));
    gboolean always = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(Quality.always));
    gtk_widget_destroy(GTK_WIDGET(d));      /* clears Quality.dialog */
    if (response == GTK_RESPONSE_ACCEPT && i >= 0) {
        if (always) {
            g_key_file_set_integer(B.cfg, "browser", "video-quality", qualities[i]);
            save_config();
        }
        play_url(Quality.url, qualities[i]);
    }
}

/* Every way of playing a video comes through here. */
static void ask_play(const char *address) {
    if (!is_web(address)) return;
    if (!have_program("mpv")) {
        status("Install mpv to play videos outside the browser.", 6);
        return;
    }
    g_free(Quality.url);
    Quality.url = link_for(address, NULL);
    if (danger(Quality.url)) {          /* mpv would not check */
        status("Not played: that address is on a list of dangerous sites.", 10);
        return;
    }
    if (g_key_file_has_key(B.cfg, "browser", "video-quality", NULL)) {
        int h = g_key_file_get_integer(B.cfg, "browser", "video-quality", NULL);
        play_url(Quality.url, qualities[quality_index(h)]);
        return;
    }
    if (Quality.dialog) {
        gtk_window_present(GTK_WINDOW(Quality.dialog));
        return;
    }
    int suggested = quality_index(suggested_quality());
    GtkWidget *d = gtk_dialog_new_with_buttons("Video quality", GTK_WINDOW(B.win),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Play", GTK_RESPONSE_ACCEPT, NULL);
    Quality.dialog = d;
    g_signal_connect(d, "destroy", G_CALLBACK(gtk_widget_destroyed), &Quality.dialog);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_pack_start(GTK_BOX(box), text("Play in mpv at:"), FALSE, FALSE, 0);
    Quality.combo = gtk_combo_box_text_new();
    for (guint i = 0; i < G_N_ELEMENTS(qualities); i++) {
        char *label = g_strdup_printf("%s%s", quality_names[i],
            (int)i == suggested ? "  (suggested for this computer)" : "");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(Quality.combo), label);
        g_free(label);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(Quality.combo), suggested);
    gtk_box_pack_start(GTK_BOX(box), Quality.combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), text("<small>Choose lower if playback stutters. A video "
        "without that size plays at the closest one below it.</small>"), FALSE, FALSE, 0);
    Quality.always = gtk_check_button_new_with_label("Always use this, don't ask again");
    gtk_box_pack_start(GTK_BOX(box), Quality.always, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), box, TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_ACCEPT);
    g_signal_connect(d, "response", G_CALLBACK(quality_answer), NULL);
    gtk_widget_show_all(d);
    gtk_widget_grab_focus(gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_ACCEPT));
}

static void play_in_mpv(void) {
    Tab *t = current_tab();
    if (t) ask_play(t->uri);
}

static void clear_data(void) {
    GtkWidget *d = gtk_message_dialog_new(front_window(), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_OK_CANCEL,
        "Delete cookies, cache and site data? You will be logged out everywhere.");
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
        WebKitWebsiteDataManager *dm = webkit_web_context_get_website_data_manager(B.ctx);
        webkit_website_data_manager_clear(dm, WEBKIT_WEBSITE_DATA_ALL, 0, NULL, NULL, NULL);
        /* The icons are also a record of the sites visited. */
        for (GList *l = B.tabs; l; l = l->next) set_favicon(l->data, NULL);
        char *icons = g_build_filename(B.cachedir, "tab-icons", NULL);
        delete_tree(icons);
        g_free(icons);
        g_queue_clear_full(&closed_tabs, g_free);
        g_hash_table_remove_all(B.allowed);
        for (GList *l = B.tabs; l; l = l->next)
            g_clear_pointer(&((Tab *)l->data)->login_site, g_free);
        status("Browsing data cleared.", 4);
    }
    gtk_widget_destroy(d);
}

static GtkWidget *find_result;       /* "3 matches", "Not found" */

static void find_say(const char *text, gboolean failed) {
    gtk_label_set_text(GTK_LABEL(find_result), text);
    GtkStyleContext *c = gtk_widget_get_style_context(B.findentry);
    if (failed) gtk_style_context_add_class(c, "error");
    else gtk_style_context_remove_class(c, "error");
}

/* Searches the current tab for what is typed. */
static void find_run(void) {
    Tab *t = current_tab();
    const char *text = gtk_entry_get_text(GTK_ENTRY(B.findentry));
    if (!t || !t->view) return;
    WebKitFindController *fc = webkit_web_view_get_find_controller(t->view);
    if (!*text) {
        webkit_find_controller_search_finish(fc);
        find_say("", FALSE);
        return;
    }
    guint opts = WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND;
    webkit_find_controller_search(fc, text, opts, 1000);
    webkit_find_controller_count_matches(fc, text, opts, 1000);
}

static void on_counted(WebKitFindController *fc, guint n, Tab *t) {
    if (t != current_tab() || !*gtk_entry_get_text(GTK_ENTRY(B.findentry))) return;
    char *m = n >= 1000 ? g_strdup("1000+ matches")
            : g_strdup_printf("%u match%s", n, n == 1 ? "" : "es");
    find_say(n ? m : "Not found", n == 0);
    g_free(m);
}

static void on_not_found(WebKitFindController *fc, Tab *t) {
    if (t == current_tab()) find_say("Not found", TRUE);
}

static void find_show(void) {
    switcher_hide();            /* the phone layout's list of tabs covers the page */
    gtk_widget_show(B.findbar);
    gtk_widget_grab_focus(B.findentry);
    gtk_editable_select_region(GTK_EDITABLE(B.findentry), 0, -1);
    find_run();                 /* in case the text was typed in another tab */
}

static void find_hide(void) {
    Tab *t = current_tab();
    if (t && t->view) {
        webkit_find_controller_search_finish(webkit_web_view_get_find_controller(t->view));
        gtk_widget_grab_focus(GTK_WIDGET(t->view));
    }
    find_say("", FALSE);
    gtk_widget_hide(B.findbar);
}

static void on_find_changed(GtkEditable *e, gpointer d) { find_run(); }

static void find_step(gboolean forward) {
    Tab *t = current_tab();
    if (!t || !t->view || !*gtk_entry_get_text(GTK_ENTRY(B.findentry))) return;
    WebKitFindController *fc = webkit_web_view_get_find_controller(t->view);
    if (forward) webkit_find_controller_search_next(fc);
    else webkit_find_controller_search_previous(fc);
}

static void on_find_next(GtkEntry *e, gpointer d) { find_step(TRUE); }
static void on_find_prev_button(GtkButton *b, gpointer d) { find_step(FALSE); }
static void on_find_next_button(GtkButton *b, gpointer d) { find_step(TRUE); }

/* Shift+Enter goes back. */
static gboolean on_find_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if ((e->keyval == GDK_KEY_Return || e->keyval == GDK_KEY_KP_Enter) &&
        (e->state & GDK_SHIFT_MASK)) {
        find_step(FALSE);
        return TRUE;
    }
    return FALSE;
}

/* The first click into the bar selects the whole address, as in other browsers. */
static gboolean on_url_click(GtkWidget *w, GdkEventButton *e, gpointer d) {
    if (e->button != 1 || e->type != GDK_BUTTON_PRESS || gtk_widget_has_focus(w) ||
        gtk_entry_get_icon_at_pos(GTK_ENTRY(w), (int)e->x, (int)e->y) >= 0)
        return FALSE;
    gtk_widget_grab_focus(w);
    gtk_editable_select_region(GTK_EDITABLE(w), 0, -1);
    return TRUE;
}

/* Ctrl+L and F6: also when the bar has the focus already, what is typed next replaces it. */
static void url_focus(void) {
    gtk_widget_grab_focus(B.url);
    gtk_editable_select_region(GTK_EDITABLE(B.url), 0, -1);
}

static void on_url_edit(GtkEditable *e, gpointer d) {
    if (!B.updating_url) g_object_set_data(G_OBJECT(e), "edited", GINT_TO_POINTER(1));
}

static void on_padlock(GtkEntry *e, GtkEntryIconPosition pos, GdkEvent *ev, gpointer d) {
    if (pos == GTK_ENTRY_ICON_PRIMARY) show_site_dialog();
}

static void on_url_go(GtkEntry *e, gpointer d) {
    Tab *t = current_tab();
    if (!t) return;
    char *text = url_whole(gtk_entry_get_text(e));
    char *typed = resolve_input(text);
    char *u = link_for(typed, NULL);
    g_free(text);
    g_free(typed);
    g_object_set_data(G_OBJECT(e), "edited", NULL);
    if (g_str_has_prefix(u, "mailto:") || g_str_has_prefix(u, "tel:")) {
        open_outside(u);            /* the page stays as it is */
        g_free(u);
        update_ui();
        return;
    }
    user_goes(t, u);            /* refusing a download was about what the page did, not the user */
    if (t->view) gtk_widget_grab_focus(GTK_WIDGET(t->view));
    update_ui();
    g_free(u);
}

static void on_back(GtkButton *b, gpointer d) {
    Tab *t = current_tab();
    if (t) user_acts(t);
    if (t) pause_end(t, SIGCONT);
    if (t && t->view) webkit_web_view_go_back(t->view);
}
static void on_fwd(GtkButton *b, gpointer d) {
    Tab *t = current_tab();
    if (t) user_acts(t);
    if (t) pause_end(t, SIGCONT);
    if (t && t->view) webkit_web_view_go_forward(t->view);
}
static void on_reload(GtkButton *b, gpointer d) {
    Tab *t = current_tab();
    if (!t || !t->view) return;
    if (webkit_web_view_is_loading(t->view)) {
        pause_end(t, SIGCONT);
        webkit_web_view_stop_loading(t->view);
    } else {
        reload_current();
    }
}
static void on_light(GtkToggleButton *b, gpointer d) { toggle_site("light", gtk_toggle_button_get_active(b) ? FALSE : TRUE); }
static void bench_open_tab(const char *uri) { tab_new(uri, TRUE); }

static void on_newtab(GtkButton *b, gpointer d) { tab_new("sparrow:home", TRUE); }
static void on_star(GtkButton *b, gpointer d) { bookmark_current(); }
static void on_home(GtkButton *b, gpointer d) {
    switcher_hide();
    Tab *t = current_tab();
    char *home = home_address();
    if (t) user_goes(t, home);
    update_ui();
    g_free(home);
}

enum { M_HEADER, M_ADS, M_ANNOY_HERE, M_SITE_DIALOG, M_BLOCKING, M_FIND, M_ZIN, M_ZOUT, M_PRINT,
       M_BOOK, M_HOME, M_MPV, M_SITE, M_PERF, M_DOWNLOADS, M_REOPEN, M_PRIVATE, M_SETTINGS, M_QUIT,
       M_START };

/* The pages of the settings window, in the order of its side bar. */
enum { SP_GENERAL, SP_APPEARANCE, SP_CONTENT, SP_BLOCKING, SP_PRIVACY, SP_SPEED, SP_NETWORK,
       SP_VIDEO, SP_DATA, SP_COMPUTER, SP_TROUBLE, SP_N };

/* ---------- settings window ---------- */

static struct {
    gboolean changed;           /* something that a reload would show */
    char *host;                 /* site of the "This site" page */
    GtkWidget *video_state, *video_button;
    GtkWidget *custom_box, *custom_entry, *custom_add, *custom_state;
    gboolean installing;
} S;

static void save_sites(void) {
    char *p = g_build_filename(B.confdir, "sites.ini", NULL);
    g_key_file_save_to_file(B.sites, p, NULL);
    g_free(p);
}

/* Settings that act at once, apart from reloading the page. */
static void apply_globals(void) {
    gboolean dark = cfg_bool("dark", FALSE);
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", dark, NULL);
    spare_sync();
    if (cfg_bool("hide-annoyances", FALSE)) {
        if (!B.annoy.started) start_filters(&B.annoy);
        else if (!B.annoy.filters->len && !B.annoy.busy) fetch_set(&B.annoy);   /* compiled earlier */
    }
    load_host_lists();
    push_clean();
    push_bandwidth();
    char *dir = security_dir();
    if (!g_file_test(dir, G_FILE_TEST_IS_DIR)) refresh_security();
    g_free(dir);
}

/* ---------- finding a setting ----------
 * While the settings window is built, each option, section and button is noted with its
 * words, so the search box can list it and go to it. The notes that follow an option are
 * part of it. The widgets belong to the window: the list is dropped when it closes. */
typedef struct {
    int page;
    char *section, *label, *words;
    char *hay, *hay_label;          /* the same, made easy to search */
    GtkWidget *target;
} Found;

static GPtrArray *found_all;        /* only while the settings window is open */
static gboolean found_building;     /* only its pages are noted, not other windows' parts */
static Found *found_last;
static int found_page;
static char *found_section;

static void found_free(gpointer p) {
    Found *f = p;
    g_free(f->section);
    g_free(f->label);
    g_free(f->words);
    g_free(f->hay);
    g_free(f->hay_label);
    g_free(f);
}

static void index_add(GtkWidget *target, const char *label, const char *words) {
    if (!found_all || !found_building) return;
    Found *f = g_new0(Found, 1);
    f->page = found_page;
    f->section = g_strdup(found_section ? found_section : "");
    f->label = g_strdup(label);
    f->words = g_strdup(words ? words : "");
    f->target = target;
    g_ptr_array_add(found_all, f);
    found_last = f;
}

static void index_more(const char *text) {
    if (!found_all || !found_building || !found_last || !text) return;
    char *w = g_strconcat(found_last->words, " ", text, NULL);
    g_free(found_last->words);
    found_last->words = w;
}

static GtkWidget *note(const char *s) {
    index_more(s);
    GtkWidget *l = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<small>%s</small>", s);
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 58);
    gtk_widget_set_margin_start(l, 28);
    return l;
}

static void add(GtkWidget *box, GtkWidget *w) {
    gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
}

static GtkWidget *heading(const char *s) {
    GtkWidget *l = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<b>%s</b>", s);
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_margin_top(l, 8);
    return l;
}

/* A titled part of a settings page; it can be found by its title and the notes under it. */
static GtkWidget *section(GtkWidget *box, const char *title, const char *words) {
    GtkWidget *h = heading(title);
    gtk_widget_set_margin_top(h, 18);
    gtk_widget_set_margin_bottom(h, 2);
    add(box, h);
    if (found_building) {
        g_free(found_section);
        found_section = g_strdup(title);
    }
    index_add(h, title, words);
    return h;
}

/* An option that depends on the one above it: set in, and greyed out with it. */
static void depends_on(GtkWidget *check, GtkWidget *parent_check) {
    GtkWidget *row = gtk_widget_get_parent(check);
    gtk_widget_set_margin_start(row, 26);
    g_object_bind_property(parent_check, "active", row, "sensitive", G_BINDING_SYNC_CREATE);
}

static void on_global_check(GtkToggleButton *b, gpointer d) {
    const char *group = g_object_get_data(G_OBJECT(b), "group");
    const char *key = g_object_get_data(G_OBJECT(b), "key");
    gboolean was = S.changed;
    g_key_file_set_boolean(B.cfg, group, key, gtk_toggle_button_get_active(b));
    save_config();
    if (!g_object_get_data(G_OBJECT(b), "restart") && g_strcmp0(key, "light-video-output") != 0 &&
        g_strcmp0(key, "board-video-decoder") != 0)         /* these two act on the next video */
        S.changed = TRUE;
    /* these do not change what a page loads: keep the page cache, and the page as it is */
    static const char *const same[] = { "shield-count", "bangs", "suggest-light", "restore-session",
        "clear-cache-on-quit", "cache-refresh", "warm-start", "preload-login", "parallel-compile",
        "spare-process", "light-video-output", "board-video-decoder", "gpu", "gpu-copy", "threads",
        "no-jit", "system-allocator", "pause-heavy-pages", NULL };
    if (g_strv_contains(same, key)) S.changed = was;
    else purge_cache();
    apply_globals();
}

static GtkWidget *global_check(GtkWidget *box, const char *group, const char *key, gboolean def,
                         const char *label, const char *about, gboolean restart) {
    GtkWidget *c = gtk_check_button_new_with_label(label);
    gboolean on = g_key_file_has_key(B.cfg, group, key, NULL)
        ? g_key_file_get_boolean(B.cfg, group, key, NULL) : def;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), on);
    g_object_set_data(G_OBJECT(c), "group", (gpointer)group);
    g_object_set_data(G_OBJECT(c), "key", (gpointer)key);
    g_object_set_data(G_OBJECT(c), "restart", GINT_TO_POINTER(restart));
    g_signal_connect(c, "toggled", G_CALLBACK(on_global_check), NULL);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_top(row, 8);
    add(row, c);
    add(box, row);
    index_add(row, label, key);
    if (about || restart) {
        char *full = g_strconcat(about ? about : "", about ? " " : "",
                                 restart ? "Takes effect after restarting." : "", NULL);
        add(row, note(full));
        g_free(full);
    }
    return c;
}

static void on_site_check(GtkToggleButton *b, gpointer d) {
    /* ticked again after "open the unencrypted version anyway": that choice ends */
    if (g_strcmp0(g_object_get_data(G_OBJECT(b), "key"), "https-only") == 0 && gtk_toggle_button_get_active(b))
        g_hash_table_remove(B.http_ok, S.host);
    site_set(S.host, g_object_get_data(G_OBJECT(b), "key"), gtk_toggle_button_get_active(b));
    purge_cache();
    push_clean();
    push_bandwidth();
    S.changed = TRUE;
}

static void icon_row(GtkWidget *box, const char *icons, GtkWidget *w);

/* enabled is FALSE when the matching setting for all sites is off. */
static void site_check(GtkWidget *box, const char *icons, const char *key, gboolean value,
                       gboolean enabled, const char *label) {
    GtkWidget *c = gtk_check_button_new_with_label(label);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), enabled && value);
    gtk_widget_set_sensitive(c, enabled);
    g_object_set_data(G_OBJECT(c), "key", (gpointer)key);
    g_signal_connect(c, "toggled", G_CALLBACK(on_site_check), NULL);
    icon_row(box, icons, c);
}

/* What the three modes do, in words a person can choose between at a glance. */
static const char *const image_labels[] = {
    "Load all images",
    "Hold back big images (click to load)",
    "Hold back all images (click to load)",
    "Load images only when they are on screen" };
static const char *const image_notes[] = {
    "Every picture loads as the page asks. Uses the most data and memory.",
    "Small pictures, icons and logos load. Big ones (photos, banners) show a grey box of "
    "the same size; click the box to load that picture.",
    "No picture loads until you click its grey box. The lightest and fastest; pages look "
    "bare. CAPTCHAs and QR codes need a click too.",
    "A picture loads by itself as it comes into view (or just before), so nothing is "
    "downloaded for the parts of a page you never scroll to. Pictures may appear a moment "
    "after you reach them." };

static GtkWidget *images_about;

static void set_note(GtkWidget *l, const char *s) {
    char *m = g_markup_printf_escaped("<small>%s</small>", s);
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
}

static void on_site_images(GtkComboBox *c, gpointer d) {
    int i = gtk_combo_box_get_active(c) - 1;           /* 0 is "use the default" */
    const char *h = settings_host(S.host);
    if (i < 0) g_key_file_remove_key(B.sites, h, "image-mode", NULL);
    else g_key_file_set_string(B.sites, h, "image-mode", image_modes[i]);
    save_sites();
    purge_cache();
    push_bandwidth();
    S.changed = TRUE;
}

static void on_default_images(GtkComboBox *c, gpointer d) {
    int i = CLAMP(gtk_combo_box_get_active(c), 0, IMG_MODES - 1);
    if (images_about) set_note(images_about, image_notes[i]);
    g_key_file_set_string(B.cfg, "browser", "images", image_modes[i]);
    purge_cache();
    push_bandwidth();
    save_config();
    S.changed = TRUE;
}

static void on_keep(GtkToggleButton *b, gpointer d) {
    Tab *t = site_tab;
    if (t) {
        t->keep = gtk_toggle_button_get_active(b);
        tab_icon(t);
    }
}

#include "storage.h"

/* ---------- what this site has stored ---------- */

typedef struct { GtkWidget *cache, *data, *cookies, *clear; char *host; char *uri; } StoredView;

static void stored_free(gpointer p) {
    StoredView *v = p;
    g_free(v->host);
    g_free(v->uri);
    g_free(v);
}

/* The window may be gone by the time an answer comes: its box tells. */
static void stored_show(gpointer box) {
    StoredView *v = g_object_get_data(G_OBJECT(box), "stored");
    if (v) {
        guint64 cache, data;
        store_for(v->host, &cache, &data);
        char *c = g_format_size(cache), *d = g_format_size(data);
        char *a = g_strdup_printf("Page cache: %s%s", c, page_cache_on() ? "" :
            " (the page cache is off: Settings, Connection and cache)");
        char *b = g_strdup_printf("Site data (local storage, databases): %s", d);
        gtk_label_set_text(GTK_LABEL(v->cache), a);
        gtk_label_set_text(GTK_LABEL(v->data), b);
        gtk_widget_set_sensitive(v->clear, cache + data > 0);
        g_free(a); g_free(b); g_free(c); g_free(d);
    }
    g_object_unref(box);
}

static void stored_looked(GObject *o, GAsyncResult *r, gpointer view) {
    GList *cookies = webkit_cookie_manager_get_cookies_finish(WEBKIT_COOKIE_MANAGER(o), r, NULL);
    StoredView *v = g_object_get_data(G_OBJECT(view), "stored");
    if (v) {
        char *s = g_strdup_printf("Cookies: %u", g_list_length(cookies));
        gtk_label_set_text(GTK_LABEL(v->cookies), s);
        g_free(s);
    }
    g_list_free_full(cookies, (GDestroyNotify)soup_cookie_free);
    g_object_unref(view);
}

static void stored_cleared(GObject *o, GAsyncResult *r, gpointer view) {
    webkit_website_data_manager_remove_finish(WEBKIT_WEBSITE_DATA_MANAGER(o), r, NULL);
    status("Cleared what this site had stored.", 5);
    store_refresh(stored_show, g_object_ref(view));
    g_object_unref(view);
}

static void on_stored_clear(GtkButton *b, gpointer view) {
    StoredView *v = g_object_get_data(G_OBJECT(view), "stored");
    if (!v || !confirm("Clear what this site has stored?",
        "Its page cache and saved data go; you may be asked to set things up again. Cookies "
        "are not touched (log-ins stay).", "_Clear"))
        return;
    GList *entries = store_entries_of(v->host);
    if (entries)
        webkit_website_data_manager_remove(webkit_web_context_get_website_data_manager(B.ctx),
            STORE_CACHE | STORE_DATA, entries, NULL, stored_cleared, g_object_ref(view));
    g_list_free(entries);
}

/* Its labels are being destroyed: no later answer may touch them. */
static void on_stored_gone(GtkWidget *box, gpointer d) {
    g_object_set_data(G_OBJECT(box), "stored", NULL);
}

static void stored_section(GtkWidget *box, Tab *t) {
    add(box, heading("Stored on this computer by this site"));
    StoredView *v = g_new0(StoredView, 1);
    v->host = g_strdup(S.host);
    v->uri = g_strdup(t->uri);
    v->cache = note("Looking...");
    v->data = note("");
    v->cookies = note("");
    v->clear = gtk_button_new_with_label("Clear cache and saved data of this site");
    gtk_widget_set_halign(v->clear, GTK_ALIGN_START);
    gtk_widget_set_margin_start(v->clear, 28);
    gtk_widget_set_sensitive(v->clear, FALSE);
    g_signal_connect(v->clear, "clicked", G_CALLBACK(on_stored_clear), box);
    add(box, v->cache);
    add(box, v->data);
    add(box, v->cookies);
    add(box, v->clear);
    g_object_set_data_full(G_OBJECT(box), "stored", v, stored_free);
    g_signal_connect(box, "destroy", G_CALLBACK(on_stored_gone), NULL);
    store_refresh(stored_show, g_object_ref(box));
    webkit_cookie_manager_get_cookies(webkit_web_context_get_cookie_manager(B.ctx), t->uri, NULL,
                                      stored_looked, g_object_ref(box));
}

/* ---------- the connection and its certificate ---------- */

/* "CN=example.org,O=Example\\, Inc.,C=US" -> "Example, Inc." for "O": a comma or another sign
 * of the name itself has a backslash before it, or is written as two digits (RFC 4514). */
static char *name_part(const char *dn, const char *key) {
    GString *part = g_string_new(NULL);
    char *found = NULL, *prefix = g_strconcat(key, "=", NULL);
    for (const char *p = dn ? dn : ""; !found; p++) {
        if (*p == '\\' && g_ascii_isxdigit(p[1]) && g_ascii_isxdigit(p[2])) {
            char c = g_ascii_xdigit_value(p[1]) * 16 + g_ascii_xdigit_value(p[2]);
            g_string_append_c(part, c ? c : ' ');
            p += 2;
        } else if (*p == '\\' && p[1]) {
            g_string_append_c(part, *++p);
        } else if (*p && *p != ',') {
            g_string_append_c(part, *p);
        } else {
            if (g_str_has_prefix(part->str, prefix)) found = plain_text(part->str + strlen(prefix));
            g_string_truncate(part, 0);
            if (!*p) break;
        }
    }
    g_string_free(part, TRUE);
    g_free(prefix);
    return found;
}

static char *who(const char *dn) {
    char *cn = name_part(dn, "CN"), *org = name_part(dn, "O");
    char *s = cn && org ? g_strdup_printf("%s (%s)", cn, org)
            : cn ? g_strdup(cn) : org ? g_strdup(org) : g_strdup(dn && *dn ? dn : "not stated");
    g_free(cn);
    g_free(org);
    return s;
}

static void cert_row(GtkWidget *grid, int row, const char *label, const char *value, gboolean mono) {
    GtkWidget *l = gtk_label_new(label), *v = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_valign(l, GTK_ALIGN_START);
    char *m = g_markup_printf_escaped(mono ? "<tt><small>%s</small></tt>" : "%s", value);
    gtk_label_set_markup(GTK_LABEL(v), m);
    g_free(m);
    gtk_label_set_xalign(GTK_LABEL(v), 0);
    gtk_label_set_line_wrap(GTK_LABEL(v), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(v), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(v), 40);
    gtk_label_set_selectable(GTK_LABEL(v), TRUE);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), v, 1, row, 1, 1);
}

static char *fingerprint(GTlsCertificate *cert) {
    GByteArray *der = NULL;
    g_object_get(cert, "certificate", &der, NULL);
    if (!der) return NULL;
    GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA256);
    g_checksum_update(sum, der->data, der->len);
    const char *hex = g_checksum_get_string(sum);
    GString *s = g_string_new(NULL);
    for (int i = 0; hex[i] && hex[i + 1]; i += 2) {
        if (s->len) g_string_append_c(s, ':');
        g_string_append_c(s, g_ascii_toupper(hex[i]));
        g_string_append_c(s, g_ascii_toupper(hex[i + 1]));
    }
    g_checksum_free(sum);
    g_byte_array_unref(der);
    return g_string_free(s, FALSE);
}

/* What the user is told about how the page reached them. */
/* An icon by name, trying each of "a|b|c"; an empty space if the theme has none, so that
 * the rows stay in line. */
static char *icon_of(const char *names) {
    char **try = g_strsplit(names, "|", -1), *found = NULL;
    for (int i = 0; !found && try[i]; i++) {
        found = g_strconcat(try[i], "-symbolic", NULL);
        if (!gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), found)) g_clear_pointer(&found, g_free);
    }
    g_strfreev(try);
    return found;
}

static GtkWidget *row_icon(const char *names) {
    char *name = icon_of(names);
    GtkWidget *img = name ? icon_image(name) : gtk_image_new();
    g_free(name);
    gtk_widget_set_size_request(img, 16, 16);
    gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    return img;
}

static void icon_row(GtkWidget *box, const char *icons, GtkWidget *w) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(row), row_icon(icons), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), w, TRUE, TRUE, 0);
    add(box, row);
}

/* One line about the connection; the certificate is under "Details". */
static void connection_line(GtkWidget *box, Tab *t) {
    if (!t || !t->uri) return;
    gboolean secure = g_str_has_prefix(t->uri, "https:");
    if (!secure && !g_str_has_prefix(t->uri, "http:")) return;
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags problems = 0;
    if (secure && t->view) webkit_web_view_get_tls_info(t->view, &cert, &problems);
    GtkWidget *l = gtk_label_new(
        !secure ? "Not encrypted: others on the network can read what you send, passwords too."
        : !cert ? "No checked secure connection to this site at the moment."
        : problems ? "Encrypted, but the certificate has a problem."
        : "Secure connection (HTTPS).");
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 44);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    icon_row(box, !secure || !cert || problems ? "channel-insecure|dialog-warning" : "channel-secure|security-high", l);
}

static gboolean have_certificate(Tab *t) {
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags problems = 0;
    return t && t->uri && g_str_has_prefix(t->uri, "https:") && t->view &&
           webkit_web_view_get_tls_info(t->view, &cert, &problems) && cert;
}

static void connection_section(GtkWidget *box, Tab *t) {
    if (!have_certificate(t)) return;
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags problems = 0;
    webkit_web_view_get_tls_info(t->view, &cert, &problems);
    add(box, heading("Certificate"));
    add(box, note(problems ? "This computer found a problem with it." :
                             "Checked, and trusted by this computer."));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_widget_set_margin_start(grid, 28);
    int row = 0;
#if GLIB_CHECK_VERSION(2, 70, 0)
    char *subject = g_tls_certificate_get_subject_name(cert);
    char *issuer = g_tls_certificate_get_issuer_name(cert);
    char *to = who(subject), *by = who(issuer);
    cert_row(grid, row++, "Issued to", to, FALSE);
    GPtrArray *names = g_tls_certificate_get_dns_names(cert);
    if (names && names->len) {
        GString *list = g_string_new(NULL);
        for (guint i = 0; i < names->len && i < 6; i++) {
            gsize n;
            const char *name = g_bytes_get_data(names->pdata[i], &n);
            g_string_append_printf(list, "%s%.*s", i ? ", " : "", (int)n, name);
        }
        if (names->len > 6) g_string_append_printf(list, " and %u more", names->len - 6);
        cert_row(grid, row++, "Valid for", list->str, FALSE);
        g_string_free(list, TRUE);
    }
    if (names) g_ptr_array_unref(names);
    cert_row(grid, row++, "Issued by", by, FALSE);
    GDateTime *from_d = g_tls_certificate_get_not_valid_before(cert);
    GDateTime *until_d = g_tls_certificate_get_not_valid_after(cert);
    if (from_d) {
        char *f = g_date_time_format(from_d, "%Y-%m-%d");
        cert_row(grid, row++, "Valid from", f, FALSE);
        g_free(f);
        g_date_time_unref(from_d);
    }
    if (until_d) {
        char *u = g_date_time_format(until_d, "%Y-%m-%d");
        GDateTime *now = g_date_time_new_now_utc();
        gint64 days = (g_date_time_to_unix(until_d) - g_date_time_to_unix(now)) / 86400;
        char *text = days >= 0 ? g_strdup_printf("%s (%ld day%s left)", u, (long)days, days == 1 ? "" : "s")
                               : g_strdup_printf("%s (expired)", u);
        cert_row(grid, row++, "Valid until", text, FALSE);
        g_free(text);
        g_free(u);
        g_date_time_unref(now);
        g_date_time_unref(until_d);
    }
    g_free(subject);
    g_free(issuer);
    g_free(to);
    g_free(by);
#endif
    char *print = fingerprint(cert);
    if (print) {
        cert_row(grid, row++, "SHA-256", print, TRUE);
        g_free(print);
    }
    add(box, grid);
}

static GtkWidget *expander(GtkWidget *box, const char *title) {
    GtkWidget *e = gtk_expander_new(title);
    gtk_widget_set_margin_top(e, 8);
    GtkWidget *inside = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_start(inside, 4);
    gtk_container_add(GTK_CONTAINER(e), inside);
    add(box, e);
    return inside;
}

static GtkWidget *site_page(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    Tab *t = current_tab();
    if (t && S.host) {
        connection_line(box, t);
        GtkWidget *details = expander(box, t->priv ? "Details: certificate"
                                                   : "Details: certificate and stored data");
        connection_section(details, t);
        if (!t->priv) stored_section(details, t);
        if (t->priv)
            add(box, note("Private tab: nothing is stored on this computer. A site setting "
                          "changed here is saved with the site's name, as for any tab."));
    }
    if (!S.host) {
        add(box, heading(t && t->opener ? "This window follows the page that opened it"
                                        : "This page has no site settings"));
        add(box, note(t && t->opener ? "Change them on the tab that opened it."
                      : "They apply to web sites, not to Sparrow's own pages or local files."));
        if (t) {
            GtkWidget *keep = gtk_check_button_new_with_label("Never unload this tab");
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(keep), t->keep);
            g_signal_connect(keep, "toggled", G_CALLBACK(on_keep), NULL);
            add(box, keep);
        }
        return box;
    }
    const char *h = S.host;
    char *title = g_strdup_printf("Only for %s", h);
    add(box, heading(title));
    g_free(title);
    /* The things people reach for when a page misbehaves come first. */
    site_check(box, "action-unavailable|security-medium", "adblock", site_get(h, "adblock", TRUE),
               cfg_bool("block-ads", TRUE), "Block ads and trackers");
    site_check(box, "applications-engineering|system-run", "javascript",
               site_get(h, "javascript", cfg_bool("javascript", TRUE)), TRUE, "Run JavaScript");
    site_check(box, "format-justify-left|accessories-dictionary", "light", site_light(h),
               B.lightdir != NULL, "Simple view");
    site_check(box, "phone|phone-old", "mobile", site_get(h, "mobile", cfg_bool("mobile", TRUE)),
               TRUE, "Ask for the mobile version");
    site_check(box, "video-x-generic|application-x-addon", "embeds",
               site_get(h, "embeds", !(mem_opt("click-frames") || slow_for(h))),
               !site_light(h), "Load embedded content (videos, posts, maps)");
    site_check(box, "weather-clear-night", "dark", site_get(h, "dark", invert_all()), TRUE,
               "Dark mode for this site");
    site_check(box, "window-close|dialog-information", "annoyances", site_get(h, "annoyances", TRUE),
               cfg_bool("hide-annoyances", FALSE), "Hide cookie notices and popups");

    GtkWidget *combo = gtk_combo_box_text_new();
    char *def = g_strdup_printf("Pictures: as other sites (%s)", image_labels[global_images()]);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), def);
    g_free(def);
    for (int i = 0; i < IMG_MODES; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), image_labels[i]);
    char *own = g_key_file_get_string(B.sites, settings_host(h), "image-mode", NULL);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), own ? mode_from(own, -1) + 1 : 0);
    g_free(own);
    gtk_widget_set_sensitive(combo, B.extdir != NULL);
    g_signal_connect(combo, "changed", G_CALLBACK(on_site_images), NULL);
    GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(combo));
    if (cells) g_object_set(cells->data, "ellipsize", PANGO_ELLIPSIZE_END, "max-width-chars", 36, NULL);
    g_list_free(cells);
    icon_row(box, "image-x-generic", combo);

    GtkWidget *more = expander(box, "More: privacy, saving data, this tab");
    site_check(more, "preferences-system-privacy|security-medium", "gpc",
               site_get(h, "gpc", cfg_bool("gpc", TRUE)), cfg_bool("gpc", TRUE),
               "Send the Global Privacy Control signal");
    site_check(more, "edit-clear-all|insert-link", "clean", site_get(h, "clean", TRUE),
               cfg_bool("clean-urls", TRUE) && B.extdir, "Remove tracking from addresses");
    site_check(more, "channel-secure|security-high", "https-only",
               site_get(h, "https-only", TRUE) && !g_hash_table_contains(B.http_ok, h),
               cfg_bool("https-only", TRUE) && !https_exempt_host(h), "Open this site securely (HTTPS-only)");
    site_check(more, "application-x-addon|system-run", "third-party-scripts",
               site_get(h, "third-party-scripts", TRUE), mem_opt("block-third-party-scripts"),
               "Block scripts from other sites");
    site_check(more, "network-cellular-signal-weak", "slow", slow_for(h), TRUE, "Slow-connection mode");
    site_check(more, "preferences-desktop-font|font-x-generic", "lite",
               site_get(h, "lite", cfg_bool("lite", FALSE) || slow_for(h)), TRUE,
               "Block web fonts and video");
    if (t) {
        GtkWidget *keep = gtk_check_button_new_with_label("Never unload this tab");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(keep), t->keep);
        g_signal_connect(keep, "toggled", G_CALLBACK(on_keep), NULL);
        icon_row(more, "view-pin", keep);
    }
    return box;
}

static void own_list_updated(GObject *o, GAsyncResult *r, gpointer d);

/* The user's own lists are fetched again with the others, by hand or by the schedule. */
static void refresh_custom_lists(void) {
    char **ids = g_key_file_get_groups(B.lists, NULL);
    for (int i = 0; ids[i]; i++) {
        GSubprocess *p = start_list_conversion(ids[i]);
        if (p) g_subprocess_wait_check_async(p, NULL, own_list_updated, NULL);
    }
    g_strfreev(ids);
}

static void own_list_updated(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    if (ok) apply_custom_lists();
    else status("One of your block lists could not be updated; the old copy is kept.", 8);
}

static guint lists_wait;

static void lists_wait_end(GtkWidget *b, gpointer d) {      /* the page was closed */
    if (lists_wait) g_source_remove(lists_wait);
    lists_wait = 0;
}

static gboolean lists_updated(gpointer b) {
    if (B.updating || B.ads.busy || B.annoy.busy) return G_SOURCE_CONTINUE;
    lists_wait = 0;
    g_signal_handlers_disconnect_by_func(b, lists_wait_end, NULL);
    gtk_button_set_label(b, "Update block lists now");
    gtk_widget_set_sensitive(b, TRUE);
    return G_SOURCE_REMOVE;
}

/* Grey until the work on the lists is over, with the reason on it. */
static void lists_wait_start(GtkButton *b, const char *why) {
    gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
    gtk_button_set_label(b, why);
    lists_wait_end(NULL, NULL);
    lists_wait = g_timeout_add_seconds(2, lists_updated, b);
    g_signal_connect(b, "destroy", G_CALLBACK(lists_wait_end), NULL);
}

static void on_update_lists(GtkButton *b, gpointer d) {
    update_lists();
    refresh_custom_lists();
    lists_wait_start(b, "Updating; progress is shown in the main window");
}

static char *security_about(void) {
    char *dir = security_dir(), *p = g_build_filename(dir, "phishing.date", NULL), *date = NULL;
    g_file_get_contents(p, &date, NULL, NULL);
    guint hosts = 0;
    for (guint i = 0; host_lists && i < host_lists->len; i++)
        hosts += ((HostList *)host_lists->pdata[i])->n;
    char *r = date ? g_strdup_printf("%u addresses; lists from %s, refreshed daily. From "
                         "malware-filter (PhishTank, OpenPhish, URLhaus). New traps appear every "
                         "hour, so stay careful.", hosts, g_strstrip(date))
                   : g_strdup("The lists have not been downloaded yet.");
    g_free(date);
    g_free(p);
    g_free(dir);
    return r;
}

static void fill_custom_box(void);

static void on_list_toggle(GtkToggleButton *b, gpointer d) {
    const char *id = g_object_get_data(G_OBJECT(b), "id");
    g_key_file_set_boolean(B.lists, id, "enabled", gtk_toggle_button_get_active(b));
    S.changed = TRUE;
    apply_custom_lists();
}

static gboolean refill_later(gpointer d) {
    if (S.custom_box) fill_custom_box();
    return G_SOURCE_REMOVE;
}

static void on_list_remove(GtkButton *b, gpointer d) {
    remove_list(g_object_get_data(G_OBJECT(b), "id"));
    S.changed = TRUE;
    apply_custom_lists();
    g_idle_add(refill_later, NULL);     /* not while the button is being clicked */
}

static void fill_custom_box(void) {
    GList *old = gtk_container_get_children(GTK_CONTAINER(S.custom_box));
    for (GList *l = old; l; l = l->next) gtk_widget_destroy(l->data);
    g_list_free(old);
    char **ids = g_key_file_get_groups(B.lists, NULL);
    for (int i = 0; ids[i]; i++) {
        char *source = g_key_file_get_string(B.lists, ids[i], "source", NULL);
        char *base = g_path_get_basename(source ? source : "list");
        char *label = g_strdup_printf("%s (%d rules)", base, list_rules(ids[i]));
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *check = gtk_check_button_new_with_label(label);
        gtk_widget_set_tooltip_text(check, source);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check), list_enabled(ids[i]));
        g_object_set_data_full(G_OBJECT(check), "id", g_strdup(ids[i]), g_free);
        g_signal_connect(check, "toggled", G_CALLBACK(on_list_toggle), NULL);
        gtk_box_pack_start(GTK_BOX(row), check, TRUE, TRUE, 0);
        GtkWidget *x = gtk_button_new_with_label("Remove");
        g_object_set_data_full(G_OBJECT(x), "id", g_strdup(ids[i]), g_free);
        g_signal_connect(x, "clicked", G_CALLBACK(on_list_remove), NULL);
        add(row, x);
        add(S.custom_box, row);
        g_free(label);
        g_free(base);
        g_free(source);
    }
    g_strfreev(ids);
    gtk_widget_show_all(S.custom_box);
}

static void list_added(GObject *o, GAsyncResult *r, gpointer d) {
    char *id = d, *err = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(o), r, NULL, &err, NULL) &&
                  g_subprocess_get_successful(G_SUBPROCESS(o));
    char **lines = g_strsplit(err ? g_strstrip(err) : "", "\n", -1);
    int n = g_strv_length(lines);
    char *msg = ok ? g_strdup("The list was added.")
                   : g_strdup_printf("Could not add the list: %s", n ? lines[n - 1] : "unknown error");
    if (ok) {
        S.changed = TRUE;
        apply_custom_lists();
    } else {
        remove_list(id);
        save_lists();
    }
    status(msg, 8);
    if (S.custom_box) {                     /* the window is still open */
        fill_custom_box();
        gtk_label_set_text(GTK_LABEL(S.custom_state), msg);
        gtk_widget_set_sensitive(S.custom_add, TRUE);
        if (ok) gtk_entry_set_text(GTK_ENTRY(S.custom_entry), "");
    }
    g_strfreev(lines);
    g_free(msg);
    g_free(err);
    g_free(id);
    g_object_unref(o);
}

static void on_add_list(GtkButton *b, gpointer d) {
    char *source = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(S.custom_entry))));
    if (*source) {
        char *id = g_strdup_printf("%08x", g_random_int());
        g_key_file_set_string(B.lists, id, "source", source);
        g_key_file_set_boolean(B.lists, id, "enabled", TRUE);
        save_lists();
        GSubprocess *p = start_list_conversion(id);
        if (p) {
            gtk_widget_set_sensitive(S.custom_add, FALSE);
            gtk_label_set_text(GTK_LABEL(S.custom_state), "Reading the list...");
            g_subprocess_communicate_utf8_async(p, NULL, NULL, list_added, id);
        } else {
            remove_list(id);
            g_free(id);
        }
    }
    g_free(source);
}

static void on_browse_list(GtkButton *b, gpointer d) {
    GtkWidget *c = gtk_file_chooser_dialog_new("Choose a block list",
        GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(b))), GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, NULL);
    if (gtk_dialog_run(GTK_DIALOG(c)) == GTK_RESPONSE_ACCEPT) {
        char *f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(c));
        gtk_entry_set_text(GTK_ENTRY(S.custom_entry), f);
        g_free(f);
    }
    gtk_widget_destroy(c);
}

#include "doh.h"
#include "updater.h"

static GtkWidget *text_entry(GtkWidget *box, const char *label, const char *key, const char *def);

/* the address below it counts only for "Another provider" */
static void dns_own_address(GtkComboBox *c) {
    GtkWidget *row = g_object_get_data(G_OBJECT(c), "address");
    int i = gtk_combo_box_get_active(c);
    if (row) gtk_widget_set_sensitive(row, i > 0 && !dns_providers[i - 1].url);
}

static void on_dns_provider(GtkComboBox *c, gpointer d) {
    int i = gtk_combo_box_get_active(c);
    dns_own_address(c);
    g_key_file_set_string(B.cfg, "browser", "dns-provider", i <= 0 ? "off" : dns_providers[i - 1].id);
    save_config();
    status("Encrypted DNS changes when Sparrow is restarted.", 8);
}

static void on_tabs_changed(GtkSpinButton *b, gpointer d) {
    int n = gtk_spin_button_get_value_as_int(b);
    g_key_file_set_integer(B.cfg, "browser", "max-live-tabs", n);
    save_config();
    B.max_live = n > 0 ? n : auto_tabs();
    enforce_limit();
}

static void on_page_cache(GtkComboBox *c, gpointer d) {
    int i = CLAMP(gtk_combo_box_get_active(c), 0, 2);
    g_key_file_set_string(B.cfg, "browser", "page-cache", i == 0 ? "off" : i == 2 ? "full" : "small");
    save_config();
    set_cache_model();                  /* takes effect at once */
}

static void video_state(const char *extra) {
    char *path = ytdlp_path(), *mpv = g_find_program_in_path("mpv");
    char *own = g_build_filename(B.datadir, "yt-dlp", NULL);
    char *msg = g_strdup_printf("Player (mpv): %s\nVideo helper (yt-dlp): %s%s%s",
        mpv ? "installed" : "not installed",
        !path ? "not installed" : g_str_equal(path, own) ? "Sparrow's own copy"
                                                         : "the system copy, which may be too old",
        extra ? "\n\n" : "", extra ? extra : "");
    gtk_label_set_text(GTK_LABEL(S.video_state), msg);
    g_free(msg);
    g_free(own);
    g_free(mpv);
    g_free(path);
}

static void helper_installed(GObject *o, GAsyncResult *r, gpointer d) {
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    S.installing = FALSE;
    const char *msg = ok ? "The video helper is installed and up to date."
                         : "Installing the video helper failed. Check the network connection.";
    status(msg, 8);
    if (S.video_state) {                    /* the settings window is still open */
        video_state(msg);
        gtk_widget_set_sensitive(S.video_button, TRUE);
    }
}

static void on_quality(GtkComboBox *c, gpointer d) {
    int i = gtk_combo_box_get_active(c) - 1;            /* 0 is "ask" */
    if (i < 0) g_key_file_remove_key(B.cfg, "browser", "video-quality", NULL);
    else g_key_file_set_integer(B.cfg, "browser", "video-quality", qualities[i]);
    save_config();
}

static void on_install_helper(GtkButton *b, gpointer d) {
    GSubprocess *p = start_ytdlp_installer();
    if (p) {
        S.installing = TRUE;
        gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
        video_state("Downloading...");
        g_subprocess_wait_check_async(p, NULL, helper_installed, NULL);
    } else {
        video_state("Installing needs python3.");
    }
}

static void on_install_mpv(GtkButton *b, gpointer d) {
    mpv_done = NULL;
    install_mpv();
}

static void on_entry(GtkEditable *e, gpointer d) {
    g_key_file_set_string(B.cfg, "browser", d, gtk_entry_get_text(GTK_ENTRY(e)));
    save_config();
}

static GtkWidget *text_entry(GtkWidget *box, const char *label, const char *key, const char *def) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_top(row, 8);
    GtkWidget *l = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    add(row, l);
    GtkWidget *e = gtk_entry_new();
    char *v = cfg_str(key, def);
    gtk_entry_set_text(GTK_ENTRY(e), v);
    g_free(v);
    g_signal_connect(e, "changed", G_CALLBACK(on_entry), (gpointer)key);
    add(row, e);
    add(box, row);
    index_add(row, label, key);
    return row;
}

static void update_placeholder(void) {
    const Engine *e = current_engine();
    char *s = e->url ? g_strdup_printf("Search with %s or enter an address", e->name)
                     : g_strdup("Search or enter an address");
    gtk_entry_set_placeholder_text(GTK_ENTRY(B.url), s);
    g_free(s);
}

static void on_engine(GtkComboBox *c, gpointer d) {
    GtkTreeIter it;
    if (!gtk_combo_box_get_active_iter(c, &it)) return;
    char *id = NULL;
    gtk_tree_model_get(gtk_combo_box_get_model(c), &it, 1, &id, -1);
    g_key_file_set_string(B.cfg, "browser", "search-engine", id);
    save_config();
    const Engine *e = engine_by_id(id);
    g_free(id);
    GtkWidget *about = g_object_get_data(G_OBJECT(c), "about");
    GtkWidget *entry = g_object_get_data(G_OBJECT(c), "entry");
    if (about) gtk_label_set_text(GTK_LABEL(about), e->about);
    if (entry) gtk_widget_set_sensitive(entry, e->url == NULL);
    update_placeholder();
}

/* A drop-down of engines under headings; privacy-focused ones come first. */
static GtkWidget *engine_combo(void) {
    GtkListStore *ls = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_BOOLEAN);
    const Engine *now = current_engine();
    GtkTreeIter it, chosen;
    for (guint i = 0; i < G_N_ELEMENTS(engines); i++) {
        if (engines[i].group)
            gtk_list_store_insert_with_values(ls, &it, -1, 0, engines[i].group, 1, "", 2, FALSE, -1);
        char *label = g_strdup_printf("    %s", engines[i].name);
        gtk_list_store_insert_with_values(ls, &it, -1, 0, label, 1, engines[i].id, 2, TRUE, -1);
        g_free(label);
        if (&engines[i] == now) chosen = it;
    }
    GtkWidget *c = gtk_combo_box_new_with_model(GTK_TREE_MODEL(ls));
    g_object_unref(ls);
    GtkCellRenderer *cell = gtk_cell_renderer_text_new();
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(c), cell, TRUE);
    gtk_cell_layout_set_attributes(GTK_CELL_LAYOUT(c), cell, "text", 0, "sensitive", 2, NULL);
    gtk_combo_box_set_active_iter(GTK_COMBO_BOX(c), &chosen);
    g_signal_connect(c, "changed", G_CALLBACK(on_engine), NULL);
    return c;
}

static void on_clear(GtkButton *b, gpointer d) { clear_data(); }

static void on_light_choice(GtkComboBox *c, gpointer d) {
    set_light_choice(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(c), "rule")),
                     gtk_combo_box_get_active(c));
    S.changed = TRUE;
}

/* The first of the user's shortcuts that cannot work, if any. */
static void bangs_check(GtkWidget *hint) {
    char **own = g_key_file_get_string_list(B.cfg, "browser", "bangs-custom", NULL, NULL), *bad = NULL;
    for (int i = 0; own && own[i] && !bad; i++) {
        char *line = g_strdup(own[i]), *tag = NULL;
        if (!bang_line(line, &tag)) {
            char *start = g_utf8_substring(own[i], 0, MIN(60, g_utf8_strlen(own[i], -1)));
            bad = g_strdup_printf("Does not work yet: \"%s\". It needs a short name, a space, "
                "and an address that starts with http and has %%s in it.", start);
            g_free(start);
        }
        g_free(line);
    }
    gtk_label_set_text(GTK_LABEL(hint), bad ? bad : "");
    gtk_widget_set_visible(hint, bad != NULL);
    g_free(bad);
    g_strfreev(own);
}

static void on_bangs_edited(GtkTextBuffer *buf, gpointer hint) {
    GtkTextIter a, z;
    gtk_text_buffer_get_bounds(buf, &a, &z);
    char *text = gtk_text_buffer_get_text(buf, &a, &z, FALSE);
    char **lines = g_strsplit(text, "\n", -1);
    GPtrArray *keep = g_ptr_array_new();
    for (int i = 0; lines[i]; i++) {
        char *l = g_strstrip(lines[i]);
        if (*l && strlen(l) < 500) g_ptr_array_add(keep, l);
    }
    if (keep->len)
        g_key_file_set_string_list(B.cfg, "browser", "bangs-custom",
                                   (const char *const *)keep->pdata, keep->len);
    else g_key_file_remove_key(B.cfg, "browser", "bangs-custom", NULL);
    save_config();
    bangs_check(hint);
    g_ptr_array_free(keep, TRUE);
    g_strfreev(lines);
    g_free(text);
}

static void on_bangs_list(GtkButton *b, gpointer d) { tab_new("sparrow:bangs", TRUE); }
static void on_about_tab(GtkButton *b, gpointer d) { tab_new("sparrow:about", TRUE); }

static void bangs_section(GtkWidget *box) {
    section(box, "Search shortcuts (!bangs)", "bang bangs keyword");
    global_check(box, "browser", "bangs", TRUE, "Use search shortcuts in the address bar",
        "Type !w linux to search Wikipedia, !yt cats for YouTube, !gh for GitHub, !so for "
        "Stack Overflow, and so on, as in DuckDuckGo. The list is built into Sparrow and "
        "works offline; the words go only to the site you chose.", FALSE);
    GtkWidget *list = gtk_button_new_with_label("Show all shortcuts");
    gtk_widget_set_margin_top(list, 4);
    gtk_widget_set_halign(list, GTK_ALIGN_START);
    g_signal_connect(list, "clicked", G_CALLBACK(on_bangs_list), NULL);
    add(box, list);
    index_add(list, "Show all shortcuts", "bang bangs list");
    add(box, note("Your own, one per line: a short name, a space, then the address with %s "
                  "where the search words go. For example:  !arch https://wiki.archlinux.org/"
                  "index.php?search=%s. Yours win over the built-in ones."));
    GtkWidget *view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_CHAR);
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    char **own = g_key_file_get_string_list(B.cfg, "browser", "bangs-custom", NULL, NULL);
    char *joined = own ? g_strjoinv("\n", own) : g_strdup("");
    gtk_text_buffer_set_text(buf, joined, -1);
    g_free(joined);
    g_strfreev(own);
    GtkWidget *hint = note("");
    gtk_widget_set_no_show_all(hint, TRUE);
    bangs_check(hint);
    g_signal_connect(buf, "changed", G_CALLBACK(on_bangs_edited), hint);
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_widget_set_size_request(frame, -1, 70);
    gtk_container_add(GTK_CONTAINER(frame), view);
    add(box, frame);
    add(box, hint);
}

static void light_section(GtkWidget *box) {
    GString *sites = g_string_new("lite plain text version");
    for (guint i = 0; i < G_N_ELEMENTS(light_rules); i++)
        g_string_append_printf(sites, " %s", light_rules[i].site);
    section(box, "Light versions of busy sites", sites->str);
    g_string_free(sites, TRUE);
    global_check(box, "browser", "suggest-light", TRUE, "Offer a light version when there is one",
        "Some sites publish a plain version that loads in a fraction of the data. When you "
        "open one of these sites Sparrow asks once; below you can answer ahead of time. "
        "The list of sites is on the Light web portal page of the start page.", FALSE);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_widget_set_margin_top(grid, 6);
    for (guint i = 0; i < G_N_ELEMENTS(light_rules); i++) {
        const LightRule *r = &light_rules[i];
        if (r->simple && !B.lightdir) continue;
        GtkWidget *name = gtk_label_new(r->site);
        gtk_label_set_xalign(GTK_LABEL(name), 0);
        GtkWidget *c = gtk_combo_box_text_new();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), "Ask me");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), "Never ask");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), "Always use the light version");
        gtk_combo_box_set_active(GTK_COMBO_BOX(c), light_choice(r->id));
        g_object_set_data(G_OBJECT(c), "rule", GINT_TO_POINTER((int)i));
        g_signal_connect(c, "changed", G_CALLBACK(on_light_choice), NULL);
        gtk_grid_attach(GTK_GRID(grid), name, 0, i, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), c, 1, i, 1, 1);
    }
    add(box, grid);
}

static void settings_closed(Tab *t) {
    /* Reloading loses typed form data, so never do it needlessly or over input. */
    if (S.changed && t && !t->dirty) {
        if (t->view) {              /* an unloaded tab gets the new settings when shown */
            apply_site(t, t->uri);
            webkit_web_view_reload(t->view);
        }
    } else if (S.changed) status("The new settings apply when you next load a page.", 6);
    update_ui();
}

static void keep_wheel_for_page(GtkWidget *w, gpointer d);
static GtkWidget *site_window;          /* the site settings window, while open */

static void site_done(GtkDialog *d, int response, gpointer unused) {
    Tab *t = site_tab;                  /* not always the one shown now */
    site_window = NULL;
    site_tab = NULL;
    gtk_widget_destroy(GTK_WIDGET(d));
    if (B.win) settings_closed(t);
}

/* Not modal: the other windows (performance, downloads) stay usable. Only one of the
 * two settings windows is open at a time, as they share some state. */
static void show_site_dialog(void) {
    if (settings_window) gtk_dialog_response(GTK_DIALOG(settings_window), GTK_RESPONSE_CLOSE);
    Tab *t = current_tab();
    char *host = t && !t->opener && is_web(t->uri) ? host_of(t->uri) : NULL;
    if (site_window && t == site_tab && g_strcmp0(host, S.host) == 0) {
        gtk_window_present(GTK_WINDOW(site_window));
        g_free(host);
        return;
    }
    if (site_window) gtk_dialog_response(GTK_DIALOG(site_window), GTK_RESPONSE_CLOSE);
    g_free(S.host);
    S.host = host;
    site_tab = t;
    S.changed = FALSE;
    GtkWidget *d = gtk_dialog_new_with_buttons("Settings for this site", GTK_WINDOW(B.win),
        GTK_DIALOG_DESTROY_WITH_PARENT, "_Close", GTK_RESPONSE_CLOSE, NULL);
    site_window = d;
    g_signal_connect(d, "response", G_CALLBACK(site_done), NULL);
    g_signal_connect(d, "destroy", G_CALLBACK(gtk_widget_destroyed), &site_window);
    fit_window(GTK_WINDOW(d), 400, 540);
    GtkWidget *box = site_page();
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), box);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), scroll, TRUE, TRUE, 0);
    keep_wheel_for_page(scroll, NULL);
    fit_to_screen(d);
    gtk_widget_show_all(d);
}

static void close_settings_window(void) {
    if (settings_window) gtk_dialog_response(GTK_DIALOG(settings_window), GTK_RESPONSE_CLOSE);
}


#include "benchmark-ui.h"
#include "optimize.h"
#include "speedups.h"
#include "userdata.h"
#include "newer.h"

static void on_bench_button(GtkButton *b, gpointer d) {
    gboolean results = d != NULL;
    close_settings_window();
    if (results) show_results();
    else show_benchmark_window();
}

static void on_optimize_button(GtkButton *b, gpointer d) {
    close_settings_window();
    show_optimize_window();
}

static void on_copy(GtkButton *b, gpointer d) {
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),
                           g_object_get_data(G_OBJECT(b), "text"), -1);
    gtk_button_set_label(b, "Copied");
}

/* Traffic light: colour and symbol, so it does not depend on seeing colour. */
static GtkWidget *light_mark(int light) {
    static const char *const mark[] = { "\xe2\x9c\x93", "!", "\xe2\x9c\x97" };
    static const char *const colour[] = { "#2e8b3a", "#c98a00", "#c0281e" };
    static const char *const word[] = { "Good", "Could be better", "Needs attention" };
    GtkWidget *l = gtk_label_new(NULL);
    char *m = g_strdup_printf("<span background='%s' foreground='white' weight='bold'> %s </span>",
                              colour[light], mark[light]);
    gtk_label_set_markup(GTK_LABEL(l), m);
    gtk_widget_set_tooltip_text(l, word[light]);
    gtk_widget_set_valign(l, GTK_ALIGN_START);
    g_free(m);
    return l;
}

static void close_settings_window(void);

/* ---------- troubleshooting ---------- */

static void close_settings(void) { close_settings_window(); }

/* ---------- typed text at quitting ----------
 * Closing a tab lets its page ask before typed text is lost. Quitting does not go through
 * that: closing the tabs one by one would lose them from the session if the user then stays.
 * So the pages typed into are asked whether they would object, and there is one question. */

static struct {
    gboolean sure;              /* asked already: go on */
    guint round, left, found, timer;
    int restart;                /* what goes on afterwards: a restart, or 0 to quit */
    char *title;
} Leave;

static gboolean confirm(const char *title, const char *detail, const char *yes);
static void restart_sparrow(int how);

static gboolean leave_decide(gpointer d) {
    Leave.timer = 0;
    Leave.round++;                      /* answers still to come are too late */
    Leave.left = 0;
    if (!B.win) return G_SOURCE_REMOVE;
    char *what = Leave.found == 1
        ? g_strdup_printf("What you typed into \"%s\" may not be saved.", Leave.title)
        : g_strdup_printf("What you typed into %u pages, \"%s\" among them, may not be saved.",
                          Leave.found, Leave.title);
    gboolean go = !Leave.found || confirm(Leave.restart ? "Restart Sparrow?" : "Quit Sparrow?", what,
                                          Leave.restart ? "_Restart" : "_Quit");
    g_free(what);
    if (go && B.win) {
        Leave.sure = TRUE;
        if (Leave.restart) restart_sparrow(Leave.restart);
        else gtk_window_close(GTK_WINDOW(B.win));
    }
    return G_SOURCE_REMOVE;
}

static void leave_answer(GObject *o, GAsyncResult *res, gpointer round) {
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), res, NULL);
    gboolean asks = v && jsc_value_is_boolean(v) && jsc_value_to_boolean(v);
    g_clear_object(&v);
    if (GPOINTER_TO_UINT(round) != Leave.round || !Leave.left) return;
    if (asks && !Leave.found++) {
        const char *title = webkit_web_view_get_title(WEBKIT_WEB_VIEW(o));
        g_free(Leave.title);
        char *plain = plain_text(title && *title ? title : "a page");
        Leave.title = g_utf8_strlen(plain, -1) > 60 ? g_utf8_substring(plain, 0, 60) : g_strdup(plain);
        g_free(plain);
    }
    if (--Leave.left == 0) {
        g_source_remove(Leave.timer);
        Leave.timer = g_idle_add(leave_decide, NULL);
    }
}

/* TRUE: wait, the pages are being asked, and quitting goes on from there. */
static gboolean leave_check(int restart) {
    if (Leave.sure || last_page_asked) { Leave.sure = last_page_asked = FALSE; return FALSE; }
    if (Leave.timer) return TRUE;       /* asked twice in a row */
    Leave.left = Leave.found = 0;
    Leave.restart = restart;
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (t->dirty) pause_end(t, SIGCONT);
        if (!t->dirty || !t->view || !webkit_web_view_get_is_web_process_responsive(t->view)) continue;
        Leave.left++;
        webkit_web_view_evaluate_javascript(t->view,
            "(()=>{const e=document.createEvent('BeforeUnloadEvent');e.initEvent('beforeunload',false,true);"
            "window.dispatchEvent(e);return e.defaultPrevented||!!e.returnValue})()",
            -1, WORLD, NULL, NULL, leave_answer, GUINT_TO_POINTER(Leave.round));
    }
    if (Leave.left) Leave.timer = g_timeout_add(2000, leave_decide, NULL);  /* for a stuck page */
    return Leave.left > 0;
}

/* The note that tells the next start what to do: a reset, or putting an import in place. On a
 * full disk the page cache makes room for it. */
static gboolean leave_note(const char *name) {
    char *marker = g_build_filename(B.datadir, name, NULL);
    gboolean ok = g_file_set_contents(marker, "yes\n", -1, NULL);
    if (!ok) {
        char *cache = g_build_filename(B.cachedir, "WebKitCache", NULL);
        delete_tree(cache);
        g_free(cache);
        ok = g_file_set_contents(marker, "yes\n", -1, NULL);
    }
    g_free(marker);
    return ok;
}

static void restart_sparrow(int how) {
    if (how == AFTER_RESTART && leave_check(how)) return;
    if (how == AFTER_RESET && !leave_note("reset-requested")) {
        data_message(front_window(), "Nothing was reset.",
                     "The disk is full or cannot be written to. Make some room and try again.");
        return;
    }
    B.after_quit = how;
    close_settings();
    save_session();
    gtk_widget_destroy(B.win);
}

static gboolean confirm(const char *title, const char *detail, const char *yes) {
    GtkWidget *d = gtk_message_dialog_new(front_window(), GTK_DIALOG_MODAL |
        GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE, "%s", title);
    g_object_ref(d);            /* the window, and this with it, may go while asking */
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", detail);
    gtk_dialog_add_buttons(GTK_DIALOG(d), "_Cancel", GTK_RESPONSE_CANCEL, yes,
                           GTK_RESPONSE_ACCEPT, NULL);
    gboolean ok = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT;
    gtk_widget_destroy(d);
    g_object_unref(d);
    return ok;
}

static void preview_end(GtkButton *b, gpointer d) {
    gtk_widget_hide(B.preview_close);
    gtk_widget_hide(B.setup_search);
    gtk_widget_set_sensitive(B.setup_search, TRUE);
    gtk_widget_hide(B.notice);
}

/* The first-launch screen as it looks, doing nothing. */
static gboolean preview_setup(gpointer d) {
    gtk_label_set_markup(GTK_LABEL(B.notice_title),
        "<span size='xx-large' weight='bold'>Setting up Sparrow</span>");
    gtk_label_set_markup(GTK_LABEL(B.notice_text),
        "<span size='large'>This happens once and can take a few minutes on an old computer. "
        "Your pages open when it is done.</span>");
    gtk_label_set_text(GTK_LABEL(B.notice_what), "Preview only: nothing is being done.");
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(B.notice_bar), 0.4);
    gtk_widget_show(B.notice_bar);
    gtk_widget_show(B.setup_search);
    gtk_widget_set_sensitive(B.setup_search, FALSE);        /* it would really change the setting */
    gtk_widget_show(B.preview_close);
    gtk_widget_show(B.notice);
    return G_SOURCE_REMOVE;
}

enum { TRY_PREVIEW, TRY_SETUP, TRY_VIDEO, TRY_WARNING, TRY_CRASH, TRY_RESTART, TRY_RESET };

static void on_try(GtkButton *b, gpointer d) {
    int what = GPOINTER_TO_INT(d);
    switch (what) {
    case TRY_PREVIEW:
        close_settings();
        g_idle_add(preview_setup, NULL);
        break;
    case TRY_SETUP:
        if (confirm("Run the first-launch setup again?", "Sparrow restarts, downloads the block "
                    "lists again and checks the video parts. Your settings stay.", "_Restart")) {
            char *p = g_build_filename(B.datadir, "setup.ini", NULL);
            g_unlink(p);
            g_free(p);
            restart_sparrow(AFTER_RESTART);
        }
        break;
    case TRY_VIDEO:
        play_failed("[ytdl_hook] ERROR: this is a test message, nothing is wrong.", NULL);
        break;
    case TRY_WARNING: {
        close_settings();
        Tab *t = tab_new("sparrow:home", TRUE);
        Warning *w = g_new0(Warning, 1);
        w->page = g_object_ref(t->page);
        w->uri = g_strdup("https://phishing.example.invalid/");
        w->why = "This is a test of the warning page. No such site exists.";
        g_timeout_add(600, show_warning, w);
        break;
    }
    case TRY_CRASH: {
        close_settings();
        Tab *t = tab_new("sparrow:home", TRUE);
        if (t->view) webkit_web_view_terminate_web_process(t->view);
        break;
    }
    case TRY_RESTART:
        if (!B.downloads || confirm("Restart and stop the download?",
                                    "A download is still running. It will have to start again.", "_Restart"))
            restart_sparrow(AFTER_RESTART);
        break;
    case TRY_RESET: {
        char *detail = g_strdup_printf("This deletes, for good:\n\n"
            "\xe2\x80\xa2 logins, cookies and site data\n\xe2\x80\xa2 bookmarks and open tabs\n"
            "\xe2\x80\xa2 all settings and your block list choices\n"
            "\xe2\x80\xa2 downloaded lists and the video helper\n\nFrom these folders:\n"
            "%s\n%s\n%s\n\nFiles in your Downloads folder are kept.%s",
            B.confdir, B.datadir, B.cachedir,
            B.downloads ? "\n\nA download is still running and will be stopped." : "");
        if (confirm("Reset Sparrow completely?", detail, "_Delete everything and restart"))
            restart_sparrow(AFTER_RESET);
        g_free(detail);
        break;
    }
    }
}

/* ---------- the settings pages ----------
 * Grouped by what a person is looking for, not by how each option works. Every page starts
 * with its title and a line saying what is on it. */

static GtkWidget *page_start(const char *title, const char *about) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *t = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<span size='x-large' weight='bold'>%s</span>", title);
    gtk_label_set_markup(GTK_LABEL(t), m);
    g_free(m);
    gtk_label_set_xalign(GTK_LABEL(t), 0);
    add(box, t);
    index_add(t, title, NULL);
    if (about) {
        GtkWidget *a = note(about);
        gtk_widget_set_margin_start(a, 0);
        add(box, a);
    }
    return box;
}

/* A button with a line saying what it does, in a two-column grid. */
static GtkWidget *tool_row(GtkWidget *grid, int row, const char *label, const char *about,
                           GCallback cb, gpointer data) {
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    GtkWidget *l = gtk_label_new(about);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "dim-label");
    gtk_grid_attach(GTK_GRID(grid), b, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), l, 1, row, 1, 1);
    index_add(b, label, about);
    return b;
}

static GtkWidget *tool_grid(GtkWidget *box) {
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g), 6);
    gtk_grid_set_column_spacing(GTK_GRID(g), 12);
    gtk_widget_set_margin_top(g, 6);
    add(box, g);
    return g;
}

static GtkWidget *general_page(void) {
    GtkWidget *box = page_start("General", "Starting Sparrow, searching, and moving around pages.");
    section(box, "Starting up", "startup launch open");
    text_entry(box, "Start page", "homepage", "sparrow:home");
    index_more("home homepage new tab");
    global_check(box, "browser", "restore-session", TRUE, "Reopen tabs at the next start",
                 "The tabs open when Sparrow closed come back; each loads when you first look at it.",
                 TRUE);

    GString *names = g_string_new("engine search address bar");
    for (guint i = 0; i < G_N_ELEMENTS(engines); i++) g_string_append_printf(names, " %s", engines[i].name);
    section(box, "Search engine", names->str);
    g_string_free(names, TRUE);
    GtkWidget *combo = engine_combo();
    add(box, combo);
    GtkWidget *about = gtk_label_new(current_engine()->about);
    gtk_label_set_xalign(GTK_LABEL(about), 0);
    gtk_label_set_line_wrap(GTK_LABEL(about), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(about), 58);
    add(box, about);
    GtkWidget *custom = gtk_entry_new();
    char *url = cfg_str("search", "");
    gtk_entry_set_text(GTK_ENTRY(custom), url);
    gtk_entry_set_placeholder_text(GTK_ENTRY(custom), "Your own: https://example.org/search?q=%s");
    g_free(url);
    g_signal_connect(custom, "changed", G_CALLBACK(on_entry), "search");
    gtk_widget_set_sensitive(custom, current_engine()->url == NULL);
    add(box, custom);
    g_object_set_data(G_OBJECT(combo), "about", about);
    g_object_set_data(G_OBJECT(combo), "entry", custom);
    bangs_section(box);

    section(box, "Moving around", "mouse scrolling");
    global_check(box, "browser", "autoscroll", TRUE, "Scroll with the middle mouse button",
        "Middle-click an empty part of a page, then move the mouse: the page scrolls faster "
        "the farther you move. Click or press a key to stop. Links still open in a new tab.",
        FALSE);
    newer_section(box);
    return box;
}

static GtkWidget *appearance_page(void) {
    GtkWidget *box = page_start("Appearance", "How Sparrow and the pages in it look.");
    section(box, "Dark mode", "night black theme colours colors");
    GtkWidget *dark = global_check(box, "browser", "dark", FALSE, "Dark mode",
        "Darkens the simple view, and sites that have a dark theme use it. The browser's own "
        "bars turn dark only if your desktop theme has a dark version. Costs next to nothing.",
        FALSE);
    GtkWidget *invert = global_check(box, "browser", "dark-invert", TRUE,
        "Darken all other sites too",
        "Inverts the colours of pages without a dark theme. Some look odd. Scrolling took up "
        "to twice the processor time in tests, so turn this off on a slow computer. Can be "
        "switched off per site.", FALSE);
    depends_on(invert, dark);
    section(box, "Toolbar", "shield");
    global_check(box, "browser", "shield-count", FALSE, "Show the number blocked on the shield",
                 "The shield button shows how many requests were stopped on the page.", FALSE);
    return box;
}

static GtkWidget *content_page(void) {
    GtkWidget *box = page_start("Page content",
        "What pages may load, and which version of a site you get. Holding things back saves "
        "data and memory. Each site can be set differently: click the shield, then Settings "
        "for this site.");
    GString *words = g_string_new("images photos click load held placeholder");
    for (int i = 0; i < IMG_MODES; i++) g_string_append_printf(words, " %s %s", image_labels[i], image_notes[i]);
    section(box, "Pictures", words->str);
    g_string_free(words, TRUE);
    GtkWidget *combo = gtk_combo_box_text_new();
    for (int i = 0; i < IMG_MODES; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), image_labels[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), global_images());
    gtk_widget_set_sensitive(combo, B.extdir != NULL);
    images_about = note("");
    gtk_widget_set_margin_start(images_about, 0);
    set_note(images_about, image_notes[global_images()]);
    g_signal_connect(combo, "changed", G_CALLBACK(on_default_images), NULL);
    g_signal_connect(images_about, "destroy", G_CALLBACK(gtk_widget_destroyed), &images_about);
    add(box, combo);
    add(box, images_about);
    GtkWidget *how = note("A held-back picture is not downloaded. One click on its grey box loads "
        "it and does nothing else; click again to follow its link. To click what is behind it "
        "without loading it, right-click the box.");
    gtk_widget_set_margin_start(how, 0);
    add(box, how);

    section(box, "Scripts", "javascript js");
    global_check(box, "browser", "javascript", TRUE, "Run JavaScript",
        "Switching this off makes pages much lighter but breaks most logins, menus and web "
        "apps. Better to switch it off only for chosen sites.", FALSE);
    global_check(box, "memory", "block-third-party-scripts", FALSE, "Block scripts from other sites",
        "Saved 60-100 MB of memory on the news pages tested. Comments, video players, sign-in "
        "and payment boxes often break, as can menus on big sites. Can be switched off per site.",
        FALSE);

    section(box, "Embedded content, fonts and video", "iframe frames embeds media");
    global_check(box, "memory", "click-frames", FALSE, "Load embedded boxes only when clicked",
        "Embedded videos, posts and maps from other sites show a button first. Saved about "
        "180 MB of memory on a page with two embedded videos. CAPTCHAs and payment or bank "
        "verification boxes need a click too.", FALSE);
    global_check(box, "browser", "lite", FALSE, "Block web fonts and video",
        "Saves data. Some icons and all in-page video disappear.", FALSE);

    section(box, "Which version of a site", NULL);
    global_check(box, "browser", "mobile", TRUE, "Ask for the mobile version",
        "Sites send their phone pages, which are smaller and faster to draw. Some sites look "
        "narrow on a big screen.", FALSE);
    global_check(box, "browser", "light-all", FALSE, "Simple view for every page that is an article",
        "Shows news and wiki pages as plain text. Pages that are not articles are left as "
        "they are, but their scripts stay blocked, so web apps will not work.", FALSE);
    light_section(box);
    return box;
}

static GtkWidget *blocking_page(void) {
    GtkWidget *box = page_start("Ads and blocking",
        "What is stopped before it is downloaded, and the lists that decide it. Each site can "
        "be set differently from the shield button.");
    section(box, "What to block", "adblock adverts advertising");
    global_check(box, "browser", "block-ads", TRUE, "Block ads and trackers",
                 "EasyList and EasyPrivacy.", FALSE);
    global_check(box, "browser", "hide-annoyances", FALSE, "Hide cookie notices and popups",
        "Fanboy's Annoyance list. Hiding a notice does not answer it, so some sites may stay "
        "unscrollable.", FALSE);
    updates_section(box);
    GtkWidget *up = gtk_button_new_with_label("Update block lists now");
    gtk_widget_set_halign(up, GTK_ALIGN_START);
    gtk_widget_set_margin_top(up, 6);
    if (B.updating || B.ads.busy || B.annoy.busy)
        lists_wait_start(GTK_BUTTON(up), "The block lists are being prepared");
    g_signal_connect(up, "clicked", G_CALLBACK(on_update_lists), NULL);
    add(box, up);
    index_add(up, "Update block lists now", "refresh download");

    section(box, "Your own block lists", "custom hosts file easylist subscribe");
    S.custom_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    add(box, S.custom_box);
    fill_custom_box();
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    S.custom_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(S.custom_entry), "List address (https://...) or file");
    gtk_box_pack_start(GTK_BOX(row), S.custom_entry, TRUE, TRUE, 0);
    GtkWidget *browse = gtk_button_new_with_label("File...");
    g_signal_connect(browse, "clicked", G_CALLBACK(on_browse_list), NULL);
    add(row, browse);
    S.custom_add = gtk_button_new_with_label("Add");
    g_signal_connect(S.custom_add, "clicked", G_CALLBACK(on_add_list), NULL);
    add(row, S.custom_add);
    add(box, row);
    S.custom_state = note("Ad-block (EasyList style) and hosts-file lists work. Rules needing "
                          "scripts are skipped.");
    gtk_widget_set_margin_start(S.custom_state, 0);
    add(box, S.custom_state);
    return box;
}

static GtkWidget *privacy_page(void) {
    GtkWidget *box = page_start("Privacy and security",
        "What sites and the network can learn about you, protection from dangerous sites, and "
        "clearing what is stored.");
    section(box, "Privacy", "tracking trackers");
    GtkWidget *clean = global_check(box, "browser", "clean-urls", TRUE,
        "Remove tracking from addresses", "Takes parts like utm_source and fbclid out of "
        "addresses, as the CleanURLs extension does, and skips redirect pages for links you "
        "open in a new tab or copy. If a site misbehaves, turn it off for that site.", FALSE);
    gtk_widget_set_sensitive(clean, B.extdir != NULL);
    global_check(box, "browser", "gpc", TRUE, "Tell sites not to sell or share my data",
        "Sends the Global Privacy Control signal (a Sec-GPC header and "
        "navigator.globalPrivacyControl), which Firefox and Brave send too. Some laws "
        "oblige sites to respect it. Can be switched off per site.", FALSE);

    section(box, "Security", "secure safe");
    global_check(box, "browser", "https-only", TRUE, "HTTPS-only: open sites securely",
        "Addresses that start with http:// are opened as https://. If a site has no secure "
        "version, Sparrow says so and you can choose to open it unencrypted. Addresses on "
        "this computer or your home network (and numbers like 192.168.1.1) are left alone. "
        "Can be switched off per site.", FALSE);
    char *about = security_about();
    global_check(box, "browser", "block-dangerous", TRUE, "Warn before phishing and malware sites",
                 about, FALSE);
    index_more("scam fraud virus dangerous");
    g_free(about);

    GString *names = g_string_new("doh dns-over-https name lookup provider");
    for (guint i = 0; i < G_N_ELEMENTS(dns_providers); i++) g_string_append_printf(names, " %s", dns_providers[i].name);
    section(box, "Encrypted DNS", names->str);
    g_string_free(names, TRUE);
    GtkWidget *dns = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dns), "Off: use the system's DNS");
    char *dns_now = cfg_str("dns-provider", "off");
    int dns_active = 0;
    for (guint i = 0; i < G_N_ELEMENTS(dns_providers); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dns), dns_providers[i].name);
        if (g_str_equal(dns_now, dns_providers[i].id)) dns_active = i + 1;
    }
    g_free(dns_now);
    gtk_combo_box_set_active(GTK_COMBO_BOX(dns), dns_active);
    g_signal_connect(dns, "changed", G_CALLBACK(on_dns_provider), NULL);
    add(box, dns);
    GtkWidget *dns_note = note("Looks up site names over an encrypted connection, so your internet "
        "provider or network cannot read which sites you look up. It does not hide the sites "
        "you connect to. Needs a restart. Adds a small helper program and a little delay for "
        "each new site. Pages on this computer and your home network use the system's DNS, "
        "and so do video streams played in mpv. If the helper cannot start, Sparrow says so "
        "and uses the system's DNS.");
    gtk_widget_set_margin_start(dns_note, 0);
    add(box, dns_note);
    g_object_set_data(G_OBJECT(dns), "address",
                      text_entry(box, "Another provider's address (https://...)", "dns-url", ""));
    dns_own_address(GTK_COMBO_BOX(dns));

    section(box, "Clearing what is stored", "delete remove erase history browsing data cookies logins");
    GtkWidget *clear = gtk_button_new_with_label("Clear browsing data...");
    gtk_widget_set_halign(clear, GTK_ALIGN_START);
    g_signal_connect(clear, "clicked", G_CALLBACK(on_clear), NULL);
    add(box, clear);
    index_add(clear, "Clear browsing data...", "delete cookies cache site data logged out history");
    GtkWidget *what = note("Deletes cookies, the page cache and what sites saved; you are logged "
                           "out everywhere. Bookmarks and settings stay.");
    gtk_widget_set_margin_start(what, 0);
    add(box, what);
    global_check(box, "browser", "clear-cache-on-quit", FALSE, "Empty the page cache when Sparrow closes",
                 "The cached files show which sites you visited to anyone who can read your account.",
                 FALSE);
    return box;
}

static GtkWidget *speed_page(void) {
    GtkWidget *box = page_start("Speed and memory",
        "Most of these trade memory for speed, or speed for memory. The biggest memory "
        "savings come from what pages load: see Page content. Which settings help depends on "
        "the computer: This computer, Test this computer.");
    section(box, "Memory", "ram save");
    GtkWidget *opt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_top(opt, 6);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(row, gtk_label_new("Tabs kept loaded (0 = automatic)"));
    GtkWidget *spin = gtk_spin_button_new_with_range(0, 20, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin),
        g_key_file_get_integer(B.cfg, "browser", "max-live-tabs", NULL));
    g_signal_connect(spin, "value-changed", G_CALLBACK(on_tabs_changed), NULL);
    add(row, spin);
    add(opt, row);
    add(box, opt);
    index_add(opt, "Tabs kept loaded", "max-live-tabs unload sleep asleep");
    GtkWidget *n = note("Fewer saves memory, but returning to a tab loads it again. If your computer "
        "has memory to spare and a slow processor, raise this: it saves the work of reloading.");
    gtk_widget_set_margin_start(n, 0);
    add(opt, n);
    global_check(box, "memory", "pause-heavy-pages", TRUE, "Pause a page when the memory runs out",
        "When a page needs more memory than is left, the whole computer can stand still for "
        "minutes. Sparrow then pauses the page and asks whether to stop it or let it go on.", FALSE);
    global_check(box, "memory", "no-jit", FALSE, "Run page scripts without the compiler",
        "Saved about 25 MB per page in tests. Pages take more processor time, and web apps "
        "respond noticeably more slowly.", TRUE);
    global_check(box, "memory", "system-allocator", FALSE, "Use the system memory allocator",
        "Mostly a loss: in tests it saved 5-15 MB on light pages, but cost 12 MB on a news "
        "site and 160 MB on a page whose scripts build much data, and pages used 10-40% more "
        "processor time.", TRUE);

    section(box, "Faster, at a cost in memory", "quicker");
    global_check(box, "browser", "spare-process", FALSE, "Keep a page process ready for the next tab",
        "A new tab normally has to start its own page process, which takes a moment. With this "
        "on, one waits ready, so the first page in a new tab starts sooner. It costs memory all "
        "the time: about 50 MB. Measured gain: a link opened in a new tab shows its page about "
        "0.14 s sooner when you switch to it. A tab you open yourself gains nothing, since "
        "its process starts while you type. Dropped when memory runs short; not used for "
        "private tabs.", FALSE);
    global_check(box, "browser", "prefetch-hover", FALSE, "Load a link in advance when the pointer rests on it",
        "Fetches the page a link leads to a moment after you point at it, so a click can be "
        "answered from a cache. It saves time only where a page is slow to arrive: in a test, a "
        "page that took 1.5 s opened in 0.1 s; on Hacker News and GitHub, on a fast connection, "
        "it made no measurable difference. It uses data for links you never click, and the "
        "site hears about links you only pointed at. Needs WebKitGTK 2.42 or newer (not "
        "Debian 12's). Not used in private tabs, in slow-connection mode, in the simple view or "
        "with the page cache off.", FALSE);

    section(box, "A faster start", "startup boot login");
    global_check(box, "browser", "warm-start", TRUE, "Look up the search engine and bookmarks at start-up",
        "Finds the network addresses of your search engine, start page and first bookmarks a "
        "moment after starting, so the first visit skips that wait. Costs no memory. Whoever "
        "answers your DNS queries (your provider, or the encrypted DNS service) sees those "
        "names a little earlier than otherwise.", FALSE);
    GtkWidget *pre = global_check(box, "browser", "preload-login", FALSE,
        "Read Sparrow's files into memory when you log in",
        "Asks the system, at the lowest priority a few seconds after login, to read the browser's "
        "program files into its file cache, so the first start of the day is faster on a computer "
        "with a slow disk. The system takes the memory back whenever it is needed. Writes a small "
        "file in ~/.config/autostart; if your desktop does not read that folder, add the command "
        "sparrow --preload to its start-up list instead.", FALSE);
    g_signal_connect(pre, "toggled", G_CALLBACK(on_preload_toggled), NULL);

    section(box, "Processor cores and graphics card", "cpu gpu threads cores hardware acceleration");
    GtkWidget *par = global_check(box, "browser", "parallel-compile", FALSE,
        "Prepare block lists on several cores",
        "Speeds up the first start and list updates: about 30% on two cores, 2-7 times on "
        "four in tests. It uses 150-330 MB more memory while it works, and only when that "
        "much is free.", FALSE);
    gtk_widget_set_sensitive(par, g_get_num_processors() > 1);
    GtkWidget *gpu = global_check(box, "browser", "gpu", FALSE, "Draw pages with the graphics card (GPU)",
        "Lets the graphics card draw and scroll pages, and turns on WebGL. Whether that is "
        "faster depends on the card and its driver: use the test under This computer. It "
        "costs memory; the test shows how much. If Sparrow or its pages crash with it on, it "
        "switches itself off. If windows or menus come up black or empty, start sparrow "
        "--no-gpu and untick this. \"How Sparrow is running\" shows whether the card is "
        "really used.", TRUE);
    GtkWidget *copy = global_check(box, "browser", "gpu-copy", gpu_driver_needs_copy(),
        "Compatibility: copy finished frames through memory",
        "Tick it if pages stay blank or look broken with the card on. It is ticked by itself "
        "for the virtual 3D driver of VirtualBox and VMware, where pages were blank without "
        "it. The card still does the drawing; the copying costs a little.", TRUE);
    depends_on(copy, gpu);
    GtkWidget *thr = global_check(box, "browser", "threads", FALSE, "Use more threads on several cores",
        "Lets page scripts use the engine's heaviest compiler, which works on its own thread, "
        "and, with the graphics card option on, paints pages on more threads (one fewer than "
        "the cores). Without that option no extra painting threads are used. Costs some "
        "memory; on two cores the compiler alone measured slightly slower.", TRUE);
    gtk_widget_set_sensitive(thr, g_get_num_processors() > 1);
    return box;
}

static GtkWidget *network_page(void) {
    GtkWidget *box = page_start("Connection and cache",
        "For slow or capped connections, and the copies of pages Sparrow keeps on disk.");
    section(box, "Slow or capped connection", "dial-up bandwidth metered data save-data mobile");
    global_check(box, "browser", "low-bandwidth", FALSE, "Slow-connection mode (dial-up)",
        "Pictures wait for a click, web fonts, audio and video are not downloaded, embedded "
        "boxes wait for a click, sites that support the \"Save-Data\" request send lighter "
        "pages, and pages are kept in a cache so going back costs nothing. Scripts still run, "
        "so sites keep working. For plain text try the simple view button as well. Uses some "
        "more memory and disk for the cache. Can be switched off per site.", FALSE);

    section(box, "Page cache", "disk files offline");
    GtkWidget *cache = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cache), "Off: keep nothing between visits");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cache), "Small (recommended)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cache), "Full");
    char *level = cfg_str("page-cache", "small");
    gtk_combo_box_set_active(GTK_COMBO_BOX(cache), g_str_equal(level, "off") ? 0
                                                   : g_str_equal(level, "full") ? 2 : 1);
    g_free(level);
    g_signal_connect(cache, "changed", G_CALLBACK(on_page_cache), NULL);
    add(box, cache);
    GtkWidget *n = note("Keeps copies of the files of pages you visit, so a second visit loads "
        "faster and downloads less. In tests the second visit of busy news pages was "
        "about 35% faster and fetched 15-30% less, with no extra memory; pages that "
        "cannot be cached (Wikipedia) gained nothing. It uses some disk (about 5 MB "
        "after a few busy pages; the engine keeps it in bounds). The files show which sites "
        "you visited: Privacy and security has the ways to remove them. Private tabs never "
        "use it. Slow-connection mode uses the full cache.");
    gtk_widget_set_margin_start(n, 0);
    add(box, n);
    global_check(box, "browser", "cache-refresh", FALSE, "Refresh the page cache while idle",
        "Once a week, when nobody has used the computer for five minutes, loads the sites "
        "listed under This computer, Optimize, so their files are fresh in the page "
        "cache. Stops when you come back. It downloads about 35 MB each time (measured with the "
        "list of sites as shipped), so leave it off on a metered or slow connection. Needs the "
        "page cache on.", FALSE);
    return box;
}

static GtkWidget *video_page(void) {
    GtkWidget *box = page_start("Video", "YouTube, and playing videos in mpv, a light video player.");
    section(box, "YouTube", "simple light");
    global_check(box, "browser", "light-youtube", FALSE, "Simple view for YouTube",
        "A plain search and video list, using less than half the memory. Videos play in mpv. "
        "No comments or subscriptions.", FALSE);

    GString *q = g_string_new("resolution 1080p 720p 480p hd");
    for (guint i = 0; i < G_N_ELEMENTS(qualities); i++) g_string_append_printf(q, " %s", quality_names[i]);
    section(box, "Video quality", q->str);
    g_string_free(q, TRUE);
    GtkWidget *quality = gtk_combo_box_text_new();
    char *ask = g_strdup_printf("Ask each time (suggests %s)",
                                quality_names[quality_index(suggested_quality())]);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(quality), ask);
    g_free(ask);
    for (guint i = 0; i < G_N_ELEMENTS(qualities); i++) {
        char *always = g_strdup_printf("Always %s", quality_names[i]);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(quality), always);
        g_free(always);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(quality),
        g_key_file_has_key(B.cfg, "browser", "video-quality", NULL)
        ? quality_index(g_key_file_get_integer(B.cfg, "browser", "video-quality", NULL)) + 1 : 0);
    g_signal_connect(quality, "changed", G_CALLBACK(on_quality), NULL);
    add(box, quality);
    GtkWidget *qn = note("Higher quality needs a faster computer and network. The suggestion is an "
        "estimate from this computer's memory, processor, graphics and screen.");
    gtk_widget_set_margin_start(qn, 0);
    add(box, qn);

    section(box, "Playing videos in mpv", "player yt-dlp helper install");
    S.video_state = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(S.video_state), 0);
    gtk_label_set_line_wrap(GTK_LABEL(S.video_state), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(S.video_state), 55);
    add(box, S.video_state);
    GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_top(buttons, 6);
    if (!have_program("mpv")) {
        GtkWidget *m = gtk_button_new_with_label("Install mpv (asks for your password)");
        g_signal_connect(m, "clicked", G_CALLBACK(on_install_mpv), NULL);
        add(buttons, m);
        index_add(m, "Install mpv", "player");
    }
    S.video_button = gtk_button_new_with_label("Install or update the video helper");
    gtk_widget_set_sensitive(S.video_button, !S.installing);
    g_signal_connect(S.video_button, "clicked", G_CALLBACK(on_install_helper), NULL);
    add(buttons, S.video_button);
    add(box, buttons);
    index_add(S.video_button, "Install or update the video helper", "yt-dlp youtube-dl update");
    GtkWidget *hn = note("Downloads the latest yt-dlp from its official GitHub releases into your "
        "home folder, for Sparrow only. Video sites change often, so update it when videos "
        "stop playing. The copy in Debian is usually too old for YouTube.");
    gtk_widget_set_margin_start(hn, 0);
    add(box, hn);
    global_check(box, "browser", "light-video-output", FALSE, "Light video output",
        "For computers without working 3D graphics. In a test it cut mpv from 200 to 126 MB "
        "and its processor use by more than half. Full screen may look rough or stutter. "
        "On Wayland (phones) only the smaller picture applies.", FALSE);
    char *board = board_name();
    if (board)          /* a PC's decoders are found without asking */
        global_check(box, "browser", "board-video-decoder", FALSE, "Use this board's video decoder",
                     "Plays H.264 with the decoder built into boards such as the Raspberry Pi 3 and 4 "
                     "(V4L2), instead of the processor. It depends on the board and the versions of its "
                     "programs: if videos stop, stay black or show stripes, switch it off again. "
                     "Without such a decoder it changes nothing.", FALSE);
    g_free(board);
    video_state(S.installing ? "Downloading..." : NULL);
    return box;
}

static GtkWidget *data_page(void) {
    GtkWidget *box = page_start("Your data",
        "Backing up, moving and importing what Sparrow keeps, and how much disk it uses. "
        "Clearing it is under Privacy and security.");
    data_section(box);
    storage_section(box);
    return box;
}

static GtkWidget *computer_page(void) {
    GtkWidget *box = page_start("This computer",
        "Which settings help on this computer, and how it is set up.");
    section(box, "Test and tune", "benchmark performance measure faster");
    GtkWidget *g = tool_grid(box);
    tool_row(g, 0, "Optimize...", "Update the lists, load common sites ahead, test this computer.",
             G_CALLBACK(on_optimize_button), NULL);
    tool_row(g, 1, "Test this computer...", "Measures what each speed and memory setting does here.",
             G_CALLBACK(on_bench_button), NULL);
    tool_row(g, 2, "View results", "The results of the last test.",
             G_CALLBACK(on_bench_button), GINT_TO_POINTER(1));
    GtkWidget *live = tool_row(g, 3, "Live performance...",
        "Memory and processor use right now (also Shift+Esc).", NULL, NULL);
    g_signal_connect_swapped(live, "clicked", G_CALLBACK(show_performance), NULL);

    section(box, "Setting up this computer", "system zram swap earlyoom check");
    GtkWidget *intro = note("Sparrow only looks; it changes nothing. Run any command yourself in a "
                  "terminal. Green \xe2\x9c\x93 good, amber ! could be better, red \xe2\x9c\x97 "
                  "needs attention.");
    gtk_widget_set_margin_start(intro, 0);
    add(box, intro);
    GPtrArray *checks = system_checks(B.datadir);
    for (guint i = 0; i < checks->len; i++) {
        Check *c = checks->pdata[i];
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_margin_top(row, 6);
        add(row, light_mark(c->light));
        GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget *title = heading(c->title);
        gtk_widget_set_margin_top(title, 0);
        add(text, title);
        GtkWidget *detail = note(c->detail);
        gtk_widget_set_margin_start(detail, 0);
        add(text, detail);
        if (c->command) {
            GtkWidget *cmd = gtk_label_new(NULL);
            char *m = g_markup_printf_escaped("<tt><small>%s</small></tt>", c->command);
            gtk_label_set_markup(GTK_LABEL(cmd), m);
            g_free(m);
            gtk_label_set_selectable(GTK_LABEL(cmd), TRUE);
            gtk_label_set_line_wrap(GTK_LABEL(cmd), TRUE);
            gtk_label_set_line_wrap_mode(GTK_LABEL(cmd), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_max_width_chars(GTK_LABEL(cmd), 52);
            gtk_label_set_xalign(GTK_LABEL(cmd), 0);
            add(text, cmd);
            GtkWidget *copy = gtk_button_new_with_label("Copy command");
            gtk_widget_set_halign(copy, GTK_ALIGN_START);
            g_object_set_data_full(G_OBJECT(copy), "text", g_strdup(c->command), g_free);
            g_signal_connect(copy, "clicked", G_CALLBACK(on_copy), NULL);
            add(text, copy);
        }
        gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
        add(box, row);
        index_add(row, c->title, c->detail);
    }
    g_ptr_array_unref(checks);
    return box;
}

static GtkWidget *troubleshoot_page(void) {
    GtkWidget *box = page_start("Troubleshooting",
        "See Sparrow's own screens again, or start over.");
    section(box, "See the screens again", "preview test show");
    GtkWidget *g = tool_grid(box);
    tool_row(g, 0, "First-launch screen", "What a new user sees while Sparrow sets itself up.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_PREVIEW));
    tool_row(g, 1, "Video error message", "Shown when a video cannot be played.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_VIDEO));
    tool_row(g, 2, "Dangerous-site warning", "Shown before a phishing or malware site opens.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_WARNING));
    tool_row(g, 3, "\"Page stopped\" screen", "Shown when a page's process stops or crashes.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_CRASH));
    section(box, "Start again", "reset restart reinstall fresh");
    g = tool_grid(box);
    tool_row(g, 0, "Restart Sparrow", "Closes and reopens Sparrow with the same tabs.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_RESTART));
    tool_row(g, 1, "Run first-launch setup again...",
             "Downloads the block lists again and checks the video parts. Settings stay.",
             G_CALLBACK(on_try), GINT_TO_POINTER(TRY_SETUP));
    GtkWidget *reset = tool_row(g, 2, "Reset Sparrow completely...",
        "Deletes settings, bookmarks, logins and everything else. Asks first.",
        G_CALLBACK(on_try), GINT_TO_POINTER(TRY_RESET));
    gtk_style_context_add_class(gtk_widget_get_style_context(reset), "destructive-action");
    section(box, "About Sparrow", "about version engine webkit system credits license report");
    g = tool_grid(box);
    tool_row(g, 0, "About Sparrow",
             "Its version, what it runs on (useful in a problem report), where it keeps your "
             "data, and credits.", G_CALLBACK(on_about_tab), NULL);
    return box;
}

/* The wheel must scroll the settings page, not change a drop-down or a number that
 * happens to be under the pointer: hand the scroll to the page instead. */
static gboolean pass_scroll_on(GtkWidget *w, GdkEvent *e, gpointer d) {
    GtkWidget *parent = gtk_widget_get_parent(w);
    if (parent) gtk_propagate_event(parent, e);
    return TRUE;
}

static void keep_wheel_for_page(GtkWidget *w, gpointer d) {
    if (GTK_IS_COMBO_BOX(w) || GTK_IS_SPIN_BUTTON(w))
        g_signal_connect(w, "scroll-event", G_CALLBACK(pass_scroll_on), NULL);
    if (GTK_IS_CONTAINER(w)) gtk_container_forall(GTK_CONTAINER(w), keep_wheel_for_page, NULL);
}

/* ---------- the settings window ----------
 * A side bar of pages, with a search box above it. Typing lists the settings whose name,
 * description or section matches; choosing one opens its page, scrolls to it and marks it
 * for a moment. Every page is built once when the window opens and never rebuilt, since
 * background work (installs, list updates) writes into some of its widgets. */

static const struct { const char *name, *icons; GtkWidget *(*make)(void); } settings_pages[SP_N] = {
    [SP_GENERAL]    = { "General", "preferences-system|emblem-system", general_page },
    [SP_APPEARANCE] = { "Appearance", "preferences-desktop-appearance|color-select|weather-clear-night", appearance_page },
    [SP_CONTENT]    = { "Page content", "image-x-generic|insert-image|emblem-photos", content_page },
    [SP_BLOCKING]   = { "Ads and blocking", "action-unavailable|process-stop", blocking_page },
    [SP_PRIVACY]    = { "Privacy and security", "security-high|channel-secure", privacy_page },
    [SP_SPEED]      = { "Speed and memory", "speedometer|power-profile-performance|applications-utilities", speed_page },
    [SP_NETWORK]    = { "Connection and cache", "network-wireless|network-wired|network-transmit-receive", network_page },
    [SP_VIDEO]      = { "Video", "video-x-generic|camera-video|applications-multimedia", video_page },
    [SP_DATA]       = { "Your data", "folder-documents|drive-harddisk|folder", data_page },
    [SP_COMPUTER]   = { "This computer", "computer|video-display", computer_page },
    [SP_TROUBLE]    = { "Troubleshooting", "system-help|help-faq|help-about|dialog-warning", troubleshoot_page },
};

static int settings_last = SP_GENERAL;     /* the page shown last, for the next opening */

static struct {
    GtkWidget *stack, *sidebar, *search, *results, *results_title, *results_box;
    GtkWidget *scroll[SP_N];
    /* on a phone: the list of pages and one page take turns (nstack) */
    GtkWidget *nstack, *page_title;
} SW;

/* On a phone, show one page (or the search results) instead of the list, or the list again. */
static void narrow_show(gboolean page, const char *title) {
    if (!SW.nstack) return;
    if (title) gtk_label_set_text(GTK_LABEL(SW.page_title), title);
    gtk_stack_set_visible_child_name(GTK_STACK(SW.nstack), page ? "page" : "list");
}

static gboolean narrow_on_page(void) {
    return SW.nstack && g_strcmp0(gtk_stack_get_visible_child_name(GTK_STACK(SW.nstack)), "page") == 0;
}

/* Words people use for the same thing. A word of a search that begins one of these (three
 * letters at least) also finds the others. */
static const char *const settings_synonyms[][7] = {
    { "picture", "image", "photo", "img", NULL },
    { "dark", "night", NULL },
    { "memory", "ram", NULL },
    { "gpu", "graphics", "acceleration", NULL },
    { "javascript", "js", "script", NULL },
    { "ad", "ads", "advert", "adblock", "advertising", NULL },
    { "tracker", "tracking", NULL },
    { "delete", "clear", "remove", "erase", "wipe", NULL },
    { "history", "browsing", NULL },
    { "speed", "faster", "quick", "performance", NULL },
    { "video", "youtube", "mpv", NULL },
    { "start", "startup", "launch", NULL },
    { "home", "homepage", NULL },
    { "https", "secure", "ssl", "tls", "encrypted", NULL },
    { "phishing", "malware", "dangerous", "scam", NULL },
    { "update", "refresh", NULL },
    { "backup", "export", "import", NULL },
    { "bang", "shortcut", NULL },
    { "font", "fonts", NULL },
    { "popup", "popups", "annoyance", NULL },
    { "cookie", "cookies", NULL },
};

/* Lower case, without accents' effect on matching, with anything that is not a letter or
 * digit turned into a space; begins with a space so " word" finds the start of a word. */
static char *search_form(const char *text) {
    char *norm = g_utf8_normalize(text ? text : "", -1, G_NORMALIZE_ALL);
    char *fold = g_utf8_casefold(norm ? norm : "", -1);
    GString *out = g_string_new(" ");
    for (const char *p = fold; *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if (g_unichar_isalnum(c)) g_string_append_unichar(out, c);
        else if (out->str[out->len - 1] != ' ') g_string_append_c(out, ' ');
    }
    g_free(fold);
    g_free(norm);
    return g_string_free(out, FALSE);
}

/* 2: the whole word is there; 1: a word begins with it; 0: neither. */
static int word_in(const char *hay, const char *word) {
    char *needle = g_strconcat(" ", word, NULL);
    int got = 0;
    for (const char *at = strstr(hay, needle); at && got < 2; at = strstr(at + 1, needle)) {
        char next = at[strlen(needle)];
        got = next == ' ' || next == 0 ? 2 : MAX(got, 1);
    }
    g_free(needle);
    return got;
}

/* 0: the word is not there. Higher in the setting's name than elsewhere, and higher for a
 * whole word than for the start of one. */
static int word_score(Found *f, const char *word) {
    const char *alts[8] = { word, NULL };
    int n = 1;
    for (guint g = 0; g < G_N_ELEMENTS(settings_synonyms) && n == 1; g++)
        for (int i = 0; settings_synonyms[g][i]; i++) {
            const char *s = settings_synonyms[g][i];
            if (g_str_equal(word, s) || (strlen(word) >= 3 && g_str_has_prefix(s, word))) {
                for (int j = 0; settings_synonyms[g][j] && n < 7; j++) alts[n++] = settings_synonyms[g][j];
                break;
            }
        }
    int best = 0;
    for (int i = 0; i < n; i++) {
        int in_name = word_in(f->hay_label, alts[i]);
        int score = in_name ? 2 + 2 * in_name : word_in(f->hay, alts[i]);
        best = MAX(best, score);
    }
    return best;
}

typedef struct { int score, order; Found *f; } Hit;

static int hit_cmp(const void *a, const void *b) {
    const Hit *x = a, *y = b;
    return x->score != y->score ? y->score - x->score : x->order - y->order;
}

static void clear_children(GtkWidget *c) {
    GList *old = gtk_container_get_children(GTK_CONTAINER(c));
    for (GList *l = old; l; l = l->next) gtk_widget_destroy(l->data);
    g_list_free(old);
}

static GtkWidget *focusable_in(GtkWidget *w) {
    if (gtk_widget_get_can_focus(w) && gtk_widget_is_sensitive(w) && gtk_widget_get_visible(w)) return w;
    if (!GTK_IS_CONTAINER(w)) return NULL;
    GList *kids = gtk_container_get_children(GTK_CONTAINER(w));
    GtkWidget *got = NULL;
    for (GList *l = kids; l && !got; l = l->next) got = focusable_in(l->data);
    g_list_free(kids);
    return got;
}

typedef struct { GtkWidget *w; int page, tries; } Reveal;

static gboolean unmark_found(gpointer w) {
    gtk_style_context_remove_class(gtk_widget_get_style_context(w), "sw-found");
    g_object_unref(w);
    return G_SOURCE_REMOVE;
}

/* The page is only laid out once it is shown: wait for that, then scroll and mark. */
static gboolean reveal_step(gpointer p) {
    Reveal *r = p;
    GtkAllocation a;
    gtk_widget_get_allocation(r->w, &a);
    if (settings_window && (!gtk_widget_get_mapped(r->w) || a.width <= 1)) {
        if (++r->tries < 60) return G_SOURCE_CONTINUE;
    }
    if (settings_window && gtk_widget_get_mapped(r->w)) {
        GtkWidget *page = gtk_bin_get_child(GTK_BIN(gtk_bin_get_child(GTK_BIN(SW.scroll[r->page]))));
        int x, y;
        if (gtk_widget_translate_coordinates(r->w, page, 0, 0, &x, &y)) {
            GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(SW.scroll[r->page]));
            gtk_adjustment_set_value(adj, MAX(0, y - 30));
        }
        gtk_style_context_add_class(gtk_widget_get_style_context(r->w), "sw-found");
        g_timeout_add(2500, unmark_found, g_object_ref(r->w));
        GtkWidget *f = focusable_in(r->w);
        if (f) gtk_widget_grab_focus(f);
    }
    g_object_unref(r->w);
    g_free(r);
    return G_SOURCE_REMOVE;
}

static void show_settings_page(int page) {
    settings_last = page;
    gtk_stack_set_visible_child(GTK_STACK(SW.stack), SW.scroll[page]);
}

static void go_to_found(Found *f) {
    GtkListBoxRow *row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(SW.sidebar), f->page);
    gtk_list_box_select_row(GTK_LIST_BOX(SW.sidebar), row);
    gtk_entry_set_text(GTK_ENTRY(SW.search), "");      /* also when the page was already selected */
    show_settings_page(f->page);
    narrow_show(TRUE, settings_pages[f->page].name);
    Reveal *r = g_new0(Reveal, 1);
    r->w = g_object_ref(f->target);
    r->page = f->page;
    g_timeout_add(25, reveal_step, r);
}

static void on_result(GtkListBox *l, GtkListBoxRow *row, gpointer d) {
    Found *f = g_object_get_data(G_OBJECT(row), "found");
    if (f) go_to_found(f);
}

static GtkWidget *result_row(Found *f) {
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    g_object_set(box, "margin-start", 8, "margin-end", 8, "margin-top", 5, "margin-bottom", 5, NULL);
    GtkWidget *name = gtk_label_new(f->label);
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    add(box, name);
    const char *page = settings_pages[f->page].name;
    gboolean own = !*f->section || g_str_equal(f->section, f->label);
    char *where = own ? g_strdup(g_str_equal(f->label, page) ? "Page" : page)
                      : g_strdup_printf("%s \xe2\x80\xba %s", page, f->section);
    GtkWidget *path = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<small>%s</small>", where);
    gtk_label_set_markup(GTK_LABEL(path), m);
    gtk_label_set_xalign(GTK_LABEL(path), 0);
    gtk_label_set_ellipsize(GTK_LABEL(path), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(path), "dim-label");
    add(box, path);
    gtk_container_add(GTK_CONTAINER(row), box);
    g_object_set_data(G_OBJECT(row), "found", f);
    g_free(m);
    g_free(where);
    return row;
}

static void on_settings_search(GtkSearchEntry *e, gpointer d) {
    char *q = search_form(gtk_entry_get_text(GTK_ENTRY(e)));
    char **words = g_strsplit(g_strstrip(q), " ", -1);
    if (!words[0] || !*words[0] || !found_all) {
        show_settings_page(settings_last);
        narrow_show(FALSE, NULL);
        g_strfreev(words);
        g_free(q);
        return;
    }
    GArray *hits = g_array_new(FALSE, FALSE, sizeof(Hit));
    for (guint i = 0; i < found_all->len; i++) {
        Found *f = found_all->pdata[i];
        if (!f->hay) {
            char *all = g_strconcat(f->label, " ", f->section, " ", settings_pages[f->page].name,
                                    " ", f->words, NULL);
            f->hay = search_form(all);
            f->hay_label = search_form(f->label);
            g_free(all);
        }
        int score = 0;
        for (int w = 0; words[w]; w++) {
            int s = *words[w] ? word_score(f, words[w]) : 0;
            if (*words[w] && !s) { score = 0; break; }
            score += s;
        }
        if (score) {
            Hit h = { score, (int)i, f };
            g_array_append_val(hits, h);
        }
    }
    /* "Dark mode" the section and "Dark mode" the option: only the option */
    for (int i = 0; i < (int)hits->len; i++)
        for (int j = 0; j < (int)hits->len; j++) {
            Found *a = g_array_index(hits, Hit, i).f, *b = g_array_index(hits, Hit, j).f;
            if (i != j && a->page == b->page && g_str_equal(a->label, b->label) &&
                g_array_index(hits, Hit, i).order < g_array_index(hits, Hit, j).order &&
                (!*a->section || g_str_equal(a->section, a->label))) {
                g_array_remove_index(hits, i);
                i--;
                break;
            }
        }
    g_array_sort(hits, hit_cmp);
    clear_children(SW.results);
    for (guint i = 0; i < hits->len && i < 40; i++)
        gtk_container_add(GTK_CONTAINER(SW.results), result_row(g_array_index(hits, Hit, i).f));
    gtk_widget_show_all(SW.results);
    char *title = hits->len
        ? hits->len > 40 ? g_strdup_printf("%u settings found; these 40 fit best", hits->len)
                         : g_strdup_printf("%u setting%s found", hits->len, hits->len == 1 ? "" : "s")
        : g_strdup_printf("No setting matches \xe2\x80\x9c%s\xe2\x80\x9d. Try another word, "
                          "or look through the pages on the left.", gtk_entry_get_text(GTK_ENTRY(e)));
    gtk_label_set_text(GTK_LABEL(SW.results_title), title);
    gtk_widget_set_visible(SW.results, hits->len > 0);
    gtk_stack_set_visible_child(GTK_STACK(SW.stack), SW.results_box);
    narrow_show(TRUE, "Search");
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(SW.results_box));
    gtk_adjustment_set_value(adj, 0);
    g_free(title);
    g_array_free(hits, TRUE);
    g_strfreev(words);
    g_free(q);
}

static void on_search_activate(GtkEntry *e, gpointer d) {
    on_settings_search(GTK_SEARCH_ENTRY(SW.search), NULL);  /* the box waits a moment after each letter */
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(SW.results), 0);
    if (first && gtk_stack_get_visible_child(GTK_STACK(SW.stack)) == SW.results_box)
        on_result(GTK_LIST_BOX(SW.results), first, NULL);
}

static gboolean on_search_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(SW.results), 0);
    if (e->keyval == GDK_KEY_Down && first &&
        gtk_stack_get_visible_child(GTK_STACK(SW.stack)) == SW.results_box) {
        gtk_widget_grab_focus(GTK_WIDGET(first));
        return TRUE;
    }
    return FALSE;
}

static void on_settings_page(GtkListBox *l, GtkListBoxRow *row, gpointer activated) {
    if (!row) return;
    if (*gtk_entry_get_text(GTK_ENTRY(SW.search))) gtk_entry_set_text(GTK_ENTRY(SW.search), "");
    int i = gtk_list_box_row_get_index(row);
    show_settings_page(i);
    /* on a phone only a tap opens the page: GTK also selects rows by itself, such as when
     * the list is shown again */
    if (activated) narrow_show(TRUE, settings_pages[i].name);
}

static void on_narrow_back(GtkButton *b, gpointer d) {
    if (*gtk_entry_get_text(GTK_ENTRY(SW.search))) gtk_entry_set_text(GTK_ENTRY(SW.search), "");
    narrow_show(FALSE, NULL);
}

/* Escape first empties the search; only an empty search lets it close the window. */
static gboolean on_settings_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if (e->keyval == GDK_KEY_Escape) {
        if (narrow_on_page()) {             /* on a phone: back to the list first */
            on_narrow_back(NULL, NULL);
            gtk_widget_grab_focus(SW.search);
        } else if (*gtk_entry_get_text(GTK_ENTRY(SW.search))) {
            gtk_entry_set_text(GTK_ENTRY(SW.search), "");
            gtk_widget_grab_focus(SW.search);
        } else {
            gtk_dialog_response(GTK_DIALOG(settings_window), GTK_RESPONSE_CLOSE);
        }
        return TRUE;
    }
    if ((e->state & GDK_CONTROL_MASK) && (e->keyval == GDK_KEY_f || e->keyval == GDK_KEY_F)) {
        gtk_widget_grab_focus(SW.search);
        return TRUE;
    }
    return FALSE;
}

static void settings_style(void) {
    static gboolean done;
    if (done) return;
    done = TRUE;
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".sw-found { background-color: alpha(@theme_selected_bg_color, 0.25); border-radius: 4px; }\n"
        ".sw-pages row { padding: 7px 10px; }\n"
        ".sw-card { background-color: alpha(@theme_fg_color, 0.06); border-radius: 8px; padding: 12px; }\n"
        ".sw-cards flowboxchild { padding: 0; }\n",
        -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}

/* The settings window's widgets take some 5 MB. Freed, they stay with the C library for later
 * use; this hands back what it can. (musl returns memory by itself.) */
static gboolean trim_heap(gpointer d) {
#ifdef __GLIBC__
    malloc_trim(0);
#endif
    return G_SOURCE_REMOVE;
}

/* However the window goes (Close, Escape, or destroyed from outside), nothing may point
 * into it afterwards. */
static void settings_destroyed(GtkWidget *w, gpointer unused) {
    g_timeout_add_seconds(1, trim_heap, NULL);
    if (settings_window != w) return;
    S.video_state = S.video_button = NULL;
    S.custom_box = NULL;
    settings_window = NULL;
    g_clear_pointer(&found_all, g_ptr_array_unref);       /* it points at the window's widgets */
    found_last = NULL;
    g_clear_pointer(&found_section, g_free);
    memset(&SW, 0, sizeof SW);
}

static void settings_done(GtkDialog *d, int response, gpointer unused) {
    gtk_widget_destroy(GTK_WIDGET(d));
    if (B.win) settings_closed(current_tab());
}

static GtkWidget *scrolled(GtkWidget *child) {
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sc), child);
    return sc;
}

/* A window of its own, not a blocking question: the performance and downloads windows
 * work while it is open. If it is already open it just comes to the front. page -1: the
 * page shown last. */
static void show_settings(int page) {
    if (site_window) gtk_dialog_response(GTK_DIALOG(site_window), GTK_RESPONSE_CLOSE);
    gboolean asked = page >= 0 && page < SP_N;     /* a page, not just the window */
    if (page < 0 || page >= SP_N) page = settings_last;
    if (settings_window) {
        gtk_list_box_select_row(GTK_LIST_BOX(SW.sidebar),
                                gtk_list_box_get_row_at_index(GTK_LIST_BOX(SW.sidebar), page));
        show_settings_page(page);
        if (asked) narrow_show(TRUE, settings_pages[page].name);
        gtk_window_present(GTK_WINDOW(settings_window));
        return;
    }
    S.changed = FALSE;
    settings_style();

    GtkWidget *d = gtk_dialog_new_with_buttons("Sparrow settings", GTK_WINDOW(B.win),
        GTK_DIALOG_DESTROY_WITH_PARENT, "_Close", GTK_RESPONSE_CLOSE, NULL);
    /* On a phone (the main window in its phone layout) one column: the list of pages, then
     * the page chosen. */
    gboolean narrow = C.on;
    fit_window(GTK_WINDOW(d), 760, 500);                    /* fits an 800x600 screen */
    settings_window = d;
    g_signal_connect(d, "response", G_CALLBACK(settings_done), NULL);
    g_signal_connect(d, "destroy", G_CALLBACK(settings_destroyed), NULL);
    g_signal_connect(d, "key-press-event", G_CALLBACK(on_settings_key), NULL);
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    SW.search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(SW.search), "Find a setting");
    gtk_widget_set_tooltip_text(SW.search, "Type a word, such as dark, pictures, cookies or memory "
                                           "(Ctrl+F)");
    g_object_set(SW.search, "margin", 6, NULL);
    if (!narrow) add(side, SW.search);
    SW.sidebar = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(SW.sidebar), GTK_SELECTION_BROWSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(SW.sidebar), "sw-pages");
    for (int i = 0; i < SP_N; i++) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        add(row, row_icon(settings_pages[i].icons));
        GtkWidget *l = gtk_label_new(settings_pages[i].name);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(row), l, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(SW.sidebar), row);
    }
    gtk_box_pack_start(GTK_BOX(side), scrolled(SW.sidebar), TRUE, TRUE, 0);
    if (!narrow) {
        gtk_box_pack_start(GTK_BOX(outer), side, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(outer), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE, 0);
    }

    SW.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(SW.stack), GTK_STACK_TRANSITION_TYPE_NONE);
    found_all = g_ptr_array_new_with_free_func(found_free);
    found_building = TRUE;
    for (int i = 0; i < SP_N; i++) {
        found_page = i;
        g_clear_pointer(&found_section, g_free);
        found_last = NULL;
        GtkWidget *box = settings_pages[i].make();
        gtk_container_set_border_width(GTK_CONTAINER(box), narrow ? 10 : 18);
        SW.scroll[i] = scrolled(box);
        gtk_stack_add_named(GTK_STACK(SW.stack), SW.scroll[i], settings_pages[i].name);
    }
    found_building = FALSE;
    found_last = NULL;
    g_clear_pointer(&found_section, g_free);

    GtkWidget *rbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(rbox), 18);
    SW.results_title = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(SW.results_title), 0);
    gtk_label_set_line_wrap(GTK_LABEL(SW.results_title), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(SW.results_title), PANGO_WRAP_WORD_CHAR);   /* one long word */
    gtk_label_set_max_width_chars(GTK_LABEL(SW.results_title), 50);
    add(rbox, SW.results_title);
    SW.results = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(SW.results), GTK_SELECTION_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(SW.results), "frame");
    g_signal_connect(SW.results, "row-activated", G_CALLBACK(on_result), NULL);
    add(rbox, SW.results);
    SW.results_box = scrolled(rbox);
    gtk_stack_add_named(GTK_STACK(SW.stack), SW.results_box, "results");
    if (narrow) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(outer), GTK_ORIENTATION_VERTICAL);
        add(outer, SW.search);
        SW.nstack = gtk_stack_new();
        gtk_stack_add_named(GTK_STACK(SW.nstack), side, "list");
        GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *back = icon_button("go-previous-symbolic");
        gtk_button_set_relief(GTK_BUTTON(back), GTK_RELIEF_NONE);
        gtk_widget_set_tooltip_text(back, "All settings (Esc)");
        g_signal_connect(back, "clicked", G_CALLBACK(on_narrow_back), NULL);
        SW.page_title = gtk_label_new("");
        gtk_style_context_add_class(gtk_widget_get_style_context(SW.page_title), "sw-switcher-title");
        gtk_label_set_ellipsize(GTK_LABEL(SW.page_title), PANGO_ELLIPSIZE_END);
        gtk_label_set_xalign(GTK_LABEL(SW.page_title), 0);
        gtk_box_pack_start(GTK_BOX(head), back, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(head), SW.page_title, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(pg), head, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(pg), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(pg), SW.stack, TRUE, TRUE, 0);
        gtk_stack_add_named(GTK_STACK(SW.nstack), pg, "page");
        gtk_box_pack_start(GTK_BOX(outer), SW.nstack, TRUE, TRUE, 0);
    } else {
        gtk_box_pack_start(GTK_BOX(outer), SW.stack, TRUE, TRUE, 0);
    }

    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), outer, TRUE, TRUE, 0);
    g_signal_connect(SW.search, "search-changed", G_CALLBACK(on_settings_search), NULL);
    g_signal_connect(SW.search, "activate", G_CALLBACK(on_search_activate), NULL);
    g_signal_connect(SW.search, "key-press-event", G_CALLBACK(on_search_key), NULL);
    g_signal_connect(SW.sidebar, "row-selected", G_CALLBACK(on_settings_page), NULL);
    g_signal_connect(SW.sidebar, "row-activated", G_CALLBACK(on_settings_page), GINT_TO_POINTER(1));
    keep_wheel_for_page(outer, NULL);
    if (!narrow) {      /* with large text: pages that fit beside the list, and room for its names */
        GdkRectangle a;
        int names = 0, pages = 0;
        screen_area(&a);
        gtk_widget_show_all(outer);
        gtk_widget_get_preferred_width(SW.stack, &pages, NULL);
        gtk_widget_get_preferred_width(SW.sidebar, NULL, &names);
        int room = a.width - 20 - CLAMP(names + 6, 190, MAX(a.width / 3, 190));
        if (pages > room) narrow_fit(SW.stack, room);
        gtk_widget_get_preferred_width(SW.stack, &pages, NULL);
        gtk_widget_set_size_request(side, CLAMP(names + 6, 190, MAX(a.width - pages - 20, 190)), -1);
    }
    fit_to_screen(outer);
    gtk_widget_show_all(d);
    gtk_list_box_select_row(GTK_LIST_BOX(SW.sidebar),
                            gtk_list_box_get_row_at_index(GTK_LIST_BOX(SW.sidebar), page));
    show_settings_page(page);
    narrow_show(asked, settings_pages[page].name);
    /* on a phone the on-screen keyboard would cover half the list */
    if (!narrow) gtk_widget_grab_focus(SW.search);
}

/* ---------- menus ---------- */


static void on_home(GtkButton *b, gpointer d);

static void on_menu_item(GtkMenuItem *i, gpointer d) {
    switch (GPOINTER_TO_INT(d)) {
    case M_START: on_home(NULL, NULL); break;
    case M_ADS: toggle_site("adblock", TRUE); break;
    case M_ANNOY_HERE: toggle_site("annoyances", TRUE); break;
    case M_BLOCKING: show_settings(SP_BLOCKING); break;
    case M_SITE_DIALOG: show_site_dialog(); break;
    case M_FIND: find_show(); break;
    case M_ZIN: zoom(0.1); break;
    case M_ZOUT: zoom(-0.1); break;
    case M_PRINT: print_page(); break;
    case M_BOOK: bookmark_current(); break;
    case M_HOME: show_bookmarks(); break;
    case M_MPV: play_in_mpv(); break;
    case M_REOPEN: reopen_tab(); break;
    case M_PRIVATE: tab_new_private("sparrow:home", TRUE); break;
    case M_PERF: show_performance(); break;
    case M_DOWNLOADS: dm_show(); break;
    case M_SETTINGS: show_settings(-1); break;
    case M_QUIT: gtk_window_close(GTK_WINDOW(B.win)); break;
    }
}

typedef struct {
    int id;
    const char *icon, *name;     /* name NULL: separator */
    int check;                   /* -1: not a check box */
    gboolean enabled;
} Item;

/* Menus are built when opened, so they always match the current page. */
static void show_menu(GtkWidget *under, const Item *items, int n) {
    GtkWidget *m = gtk_menu_new();
    for (int i = 0; i < n; i++) {
        const Item *x = &items[i];
        GtkWidget *it;
        if (x->id < 0) continue;                    /* not in this layout */
        if (!x->name) {
            it = gtk_separator_menu_item_new();
        } else {
            it = x->check >= 0 ? gtk_check_menu_item_new() : gtk_menu_item_new();
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
            if (x->icon)
                gtk_box_pack_start(GTK_BOX(row), icon_image(x->icon), FALSE, FALSE, 0);
            /* "Find in page   Ctrl+F": no keyboard hints in the phone layout */
            const char *cut = C.on ? strstr(x->name, "   ") : NULL;
            char *text = cut ? g_strndup(x->name, cut - x->name) : g_strdup(x->name);
            GtkWidget *label = gtk_label_new(text);
            g_free(text);
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_box_pack_start(GTK_BOX(row), label, TRUE, TRUE, 0);
            gtk_container_add(GTK_CONTAINER(it), row);
            if (x->check >= 0)
                gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(it), x->check);
            gtk_widget_set_sensitive(it, x->enabled);
            g_signal_connect(it, "activate", G_CALLBACK(on_menu_item), GINT_TO_POINTER(x->id));
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(m), it);
    }
    gtk_menu_attach_to_widget(GTK_MENU(m), under, NULL);
    g_signal_connect(m, "selection-done", G_CALLBACK(gtk_widget_destroy), NULL);
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), under, GDK_GRAVITY_SOUTH_EAST,
                             GDK_GRAVITY_NORTH_EAST, NULL);
}

static void on_shield(GtkButton *b, gpointer d) {
    Tab *t = current_tab();
    char *h = t && is_web(t->uri) ? host_of(t->uri) : NULL;
    gboolean here = h && !(t && t->opener);
    gboolean ads = cfg_bool("block-ads", TRUE), annoy = cfg_bool("hide-annoyances", FALSE);
    char *head = !h ? g_strdup("Blocking is not used on this page")
               : here ? g_strdup_printf("On %s", h)
                      : g_strdup("This window follows the page that opened it");
    int blocked = t ? t->blocked : 0;
    char *count = g_strdup_printf("%d request%s blocked on this page", blocked,
                                  blocked == 1 ? "" : "s");
    char *size = received(t ? t->bytes : 0, t ? t->unsized : 0);
    char *used = t && !t->bytes && t->unsized ? g_strdup("The site did not say how large this page is")
                                              : g_strdup_printf("%s downloaded for this page", size);
    g_free(size);
    Item items[] = {
        { M_HEADER, NULL, head, -1, FALSE },
        { M_HEADER, NULL, h ? count : "Nothing to count here", -1, FALSE },
        { M_HEADER, NULL, h ? used : "", -1, FALSE },
        { M_ADS, "action-unavailable-symbolic", "Block ads and trackers here",
          here && ads && site_get(h, "adblock", TRUE), here && ads },
        { M_ANNOY_HERE, "window-close-symbolic", "Hide cookie notices and popups here",
          here && annoy && site_get(h, "annoyances", TRUE), here && annoy },
        { 0, NULL, NULL },
        { M_SITE_DIALOG, "applications-internet-symbolic", "Settings for this site...", -1, TRUE },
        { M_BLOCKING, "preferences-system-symbolic", "Blocking settings...", -1, TRUE },
    };
    show_menu(GTK_WIDGET(b), items, G_N_ELEMENTS(items));
    g_free(count);
    g_free(used);
    g_free(head);
    g_free(h);
}

static void on_menu(GtkButton *b, gpointer d) {
    Tab *t = current_tab();
    gboolean web = t && is_web(t->uri);
    gboolean marked = web && is_bookmarked(t->uri);
    /* Grouped: this page, then what you keep, then Sparrow itself. The settings of the
     * current site are in the shield menu, next to blocking. */
    Item items[] = {
        { C.on ? M_START : -1, "go-home-symbolic", "Start page", -1, TRUE },
        { M_FIND, "edit-find-symbolic", "Find in page   Ctrl+F", -1, TRUE },
        { M_ZIN, "zoom-in-symbolic", "Zoom in   Ctrl++", -1, TRUE },
        { M_ZOUT, "zoom-out-symbolic", "Zoom out   Ctrl+-", -1, TRUE },
        { M_PRINT, "document-print-symbolic", "Print or save as PDF...   Ctrl+P", -1, TRUE },
        { M_MPV, "media-playback-start-symbolic", "Play video in mpv...", -1, web },
        { 0, NULL, NULL },
        { M_BOOK, "starred-symbolic", marked ? "Edit bookmark...   Ctrl+D" : "Bookmark this page   Ctrl+D",
          -1, web },
        { M_HOME, "user-bookmarks-symbolic", "All bookmarks...   Ctrl+Shift+O", -1, TRUE },
        { M_DOWNLOADS, "folder-download-symbolic", "Downloads   Ctrl+J", -1, TRUE },
        { M_REOPEN, "edit-undo-symbolic", "Reopen closed tab   Ctrl+Shift+T", -1,
          !g_queue_is_empty(&closed_tabs) },
        { M_PRIVATE, "changes-prevent-symbolic", "New private tab   Ctrl+Shift+P", -1, TRUE },
        { 0, NULL, NULL },
        /* Breeze has the usual name only as a large coloured picture; Debian 12's Adwaita
         * has neither of the first two */
        { M_PERF, gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), "speedometer-symbolic")
                  ? "speedometer-symbolic"
                  : gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), "utilities-system-monitor-symbolic")
                  ? "utilities-system-monitor-symbolic" : "dialog-information-symbolic",
          "How Sparrow is running...   Shift+Esc", -1, TRUE },
        { M_SETTINGS, "preferences-system-symbolic", "Settings...", -1, TRUE },
        { M_QUIT, "application-exit-symbolic", "Quit   Ctrl+Q", -1, TRUE },
    };
    show_menu(GTK_WIDGET(b), items, G_N_ELEMENTS(items));
}

#include "menus.h"
#include "errors.h"
#include "perf.h"
#include "pause.h"
#include "downloads.h"

/* 0 to 9 for a digit key: the row above the letters, also where it needs Shift for digits
 * (French layouts), and the number pad. -1 for any other key. */
static int digit_key(GdkEventKey *e) {
    guint k = e->keyval;
    if (k >= GDK_KEY_KP_0 && k <= GDK_KEY_KP_9) return k - GDK_KEY_KP_0;
    if (k >= GDK_KEY_0 && k <= GDK_KEY_9) return k - GDK_KEY_0;
    if ((e->state & GDK_SHIFT_MASK) || k == GDK_KEY_minus || k == GDK_KEY_plus || k == GDK_KEY_equal ||
        !gdk_keymap_translate_keyboard_state(gdk_keymap_get_for_display(gdk_display_get_default()),
            e->hardware_keycode, GDK_SHIFT_MASK, e->group, &k, NULL, NULL, NULL)) return -1;
    return k >= GDK_KEY_0 && k <= GDK_KEY_9 ? (int)(k - GDK_KEY_0) : -1;
}

static guint held_key;
static guint32 held_time;

static gboolean on_key_release(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if (gdk_keyval_to_lower(e->keyval) == held_key) held_key = 0;
    return FALSE;
}

static gboolean on_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    note_input();
    /* Until the first-launch setup is over: nothing but quitting, and going to its buttons
     * and pressing them. */
    if (setup_active()) {
        if ((e->state & GDK_CONTROL_MASK) && gdk_keyval_to_lower(e->keyval) == GDK_KEY_q)
            gtk_window_close(GTK_WINDOW(B.win));
        static const guint pass[] = { GDK_KEY_Tab, GDK_KEY_ISO_Left_Tab, GDK_KEY_Up, GDK_KEY_Down,
            GDK_KEY_Left, GDK_KEY_Right, GDK_KEY_space, GDK_KEY_Return, GDK_KEY_KP_Enter };
        for (guint i = 0; i < G_N_ELEMENTS(pass) && !(e->state & GDK_CONTROL_MASK); i++)
            if (e->keyval == pass[i]) return FALSE;
        return TRUE;
    }
    Tab *t = current_tab();
    guint k = gdk_keyval_to_lower(e->keyval);
    /* held down: pressed again and again, and never let go (see on_key_release()) */
    gboolean held = k == held_key && e->time - held_time < 1000;
    held_key = k;
    held_time = e->time;
    GtkNotebook *nb = GTK_NOTEBOOK(B.book);
    int n = gtk_notebook_get_n_pages(nb), cur = gtk_notebook_get_current_page(nb);
    if (e->state & GDK_CONTROL_MASK) {
        int digit = digit_key(e);
        if (digit > 0) {                /* 9: the last tab */
            gtk_notebook_set_current_page(nb, digit == 9 ? n - 1 : MIN(digit - 1, n - 1));
            return TRUE;
        }
        if (digit == 0) { zoom(0); return TRUE; }
        switch (k) {
        case GDK_KEY_l: url_focus(); return TRUE;
        case GDK_KEY_t:
            if (held) return TRUE;          /* or fifty tabs, each with a process, in three seconds */
            if (e->state & GDK_SHIFT_MASK) reopen_tab();
            else tab_new("sparrow:home", TRUE);
            return TRUE;
        case GDK_KEY_w: if (t) tab_close(t, TRUE); return TRUE;
        case GDK_KEY_r: reload_current(); return TRUE;
        case GDK_KEY_f: find_show(); return TRUE;
        case GDK_KEY_d: bookmark_current(); return TRUE;
        case GDK_KEY_o: if (e->state & GDK_SHIFT_MASK) { show_bookmarks(); return TRUE; } break;
        case GDK_KEY_j: dm_show(); return TRUE;
        case GDK_KEY_p:
            if (e->state & GDK_SHIFT_MASK) tab_new_private("sparrow:home", TRUE);
            else print_page();
            return TRUE;
        case GDK_KEY_q: on_menu_item(NULL, GINT_TO_POINTER(M_QUIT)); return TRUE;
        case GDK_KEY_plus: case GDK_KEY_equal: case GDK_KEY_KP_Add: zoom(0.1); return TRUE;
        case GDK_KEY_minus: case GDK_KEY_KP_Subtract: zoom(-0.1); return TRUE;
        case GDK_KEY_Tab: case GDK_KEY_Page_Down:
            gtk_notebook_set_current_page(nb, (cur + 1) % n); return TRUE;
        case GDK_KEY_ISO_Left_Tab: case GDK_KEY_Page_Up:
            gtk_notebook_set_current_page(nb, (cur + n - 1) % n); return TRUE;
        }
    }
    if (e->state & GDK_MOD1_MASK) {
        if (k == GDK_KEY_Left) { on_back(NULL, NULL); return TRUE; }
        if (k == GDK_KEY_Right) { on_fwd(NULL, NULL); return TRUE; }
    }
    if (k == GDK_KEY_F3) { find_step(!(e->state & GDK_SHIFT_MASK)); return TRUE; }
    if (k == GDK_KEY_F5) { reload_current(); return TRUE; }
    if (k == GDK_KEY_F6) { url_focus(); return TRUE; }
    if (k == GDK_KEY_F11) {
        GdkWindow *gw = gtk_widget_get_window(B.win);
        if (gdk_window_get_state(gw) & GDK_WINDOW_STATE_FULLSCREEN)
            gtk_window_unfullscreen(GTK_WINDOW(B.win));
        else
            gtk_window_fullscreen(GTK_WINDOW(B.win));
        return TRUE;
    }
    if (k == GDK_KEY_Escape && (e->state & GDK_SHIFT_MASK)) { show_performance(); return TRUE; }
    if (k == GDK_KEY_Escape && switcher_shown()) { switcher_hide(); return TRUE; }
    if (k == GDK_KEY_Escape && gtk_widget_has_focus(B.url)) {      /* give up typing */
        g_object_set_data(G_OBJECT(B.url), "edited", NULL);
        if (t && t->view) gtk_widget_grab_focus(GTK_WIDGET(t->view));
        update_ui();
        return TRUE;
    }
    if (k == GDK_KEY_Escape && !gtk_widget_get_visible(B.findbar) && t && t->view &&
        webkit_web_view_is_loading(t->view)) {
        webkit_web_view_stop_loading(t->view);
        return TRUE;
    }
    if (k == GDK_KEY_Escape && gtk_widget_get_visible(B.findbar)) { find_hide(); return TRUE; }
    return FALSE;
}

static void add_completion(const char *uri, const char *title, void *store) {
    GtkTreeIter it;
    gtk_list_store_insert_with_values(store, &it, -1, 0, uri, -1);
}

/* Typing "exam" finds "https://www.example.org/": nobody types the beginning. */
static gboolean completion_fits(GtkEntryCompletion *c, const char *key, GtkTreeIter *it, gpointer d) {
    char *uri = NULL;
    gtk_tree_model_get(gtk_entry_completion_get_model(c), it, 0, &uri, -1);
    char *low = uri ? g_utf8_casefold(uri, -1) : g_strdup("");
    const char *s = strstr(low, "://");
    s = s ? s + 3 : low;
    gboolean fits = *key && (g_str_has_prefix(low, key) || g_str_has_prefix(s, key) ||
                             (g_str_has_prefix(s, "www.") && g_str_has_prefix(s + 4, key)));
    g_free(low);
    g_free(uri);
    return fits;
}

/* Choosing one opens it, without a second Enter. */
static gboolean on_completion(GtkEntryCompletion *c, GtkTreeModel *m, GtkTreeIter *it, gpointer d) {
    char *uri = NULL;
    gtk_tree_model_get(m, it, 0, &uri, -1);
    gtk_entry_set_text(GTK_ENTRY(B.url), uri ? uri : "");
    g_free(uri);
    g_signal_emit_by_name(B.url, "activate");
    return TRUE;
}

static GtkWidget *button(const char *icon, const char *tip, GCallback cb) {
    GtkWidget *b = icon_button(icon);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(b, tip);
    if (cb) g_signal_connect(b, "clicked", cb, NULL);
    return b;
}

static void on_destroy(GtkWidget *w, gpointer d) {
    if (Pause.pid) kill(Pause.pid, SIGKILL);        /* a stopped process would stay behind */
    save_tab_icons();
    /* GTK may run the main loop once more, to hand on copied text: nothing may look at what is gone. */
    if (DM.ticker) g_source_remove(DM.ticker);
    DM.ticker = 0;
    DM.button = NULL;
    if (P.win) gtk_widget_destroy(P.win);
    gtk_window_set_focus(GTK_WINDOW(w), NULL);      /* GTK would look at it again after it is gone */
    B.win = NULL;
    if (B.status_timer) g_source_remove(B.status_timer);
    B.status_timer = 0;
    B.status = NULL;            /* the pages may still report something while they end */
    stop_setup_helper();        /* do not leave a download running on its own */
    g_application_quit(G_APPLICATION(B.app));
}

/* Logging out, shutting down, "kill": a normal exit, only without questions. */
static gboolean end_now(gpointer d) {
    if (B.win) gtk_widget_destroy(B.win);
    return G_SOURCE_REMOVE;
}

static gboolean on_signal(gpointer d) {
    alarm(8);           /* the end anyway if something is stuck; so is a second signal */
    if (B.win) {
        save_session();
        /* a question or the print window has a loop of its own, which would go on */
        GList *all = gtk_window_list_toplevels();
        g_list_foreach(all, (GFunc)(void *)g_object_ref, NULL);
        for (GList *l = all; l; l = l->next)
            if (GTK_IS_DIALOG(l->data) && gtk_widget_get_visible(l->data))
                gtk_dialog_response(l->data, GTK_RESPONSE_DELETE_EVENT);
        g_list_free_full(all, g_object_unref);
        g_idle_add(end_now, NULL);      /* after those loops have ended */
    } else {
        g_application_quit(G_APPLICATION(B.app));
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_delete(GtkWidget *w, GdkEvent *e, gpointer d) {
    save_session();
    if (leave_check(0)) return TRUE;
    if (prints) {
        GtkWidget *q = gtk_message_dialog_new(GTK_WINDOW(w), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
            GTK_BUTTONS_NONE, "A page is still being printed");
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(q),
            "If you quit now, the rest of it will be missing.");
        gtk_dialog_add_buttons(GTK_DIALOG(q), "_Stay open", GTK_RESPONSE_CANCEL,
                               "_Quit anyway", GTK_RESPONSE_ACCEPT, NULL);
        gtk_dialog_set_default_response(GTK_DIALOG(q), GTK_RESPONSE_CANCEL);
        int answer = gtk_dialog_run(GTK_DIALOG(q));
        gtk_widget_destroy(q);
        if (answer != GTK_RESPONSE_ACCEPT) return TRUE;
    }
    if (!B.downloads) return FALSE;
    GtkWidget *q = gtk_message_dialog_new(GTK_WINDOW(w), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
        GTK_BUTTONS_NONE, "%d download%s still running", B.downloads, B.downloads == 1 ? "" : "s");
    gtk_dialog_add_buttons(GTK_DIALOG(q), "_Stay open", GTK_RESPONSE_CANCEL,
        "_Quit and stop", GTK_RESPONSE_REJECT, "_Finish in background", GTK_RESPONSE_ACCEPT, NULL);
    int answer = gtk_dialog_run(GTK_DIALOG(q));
    gtk_widget_destroy(q);
    if (answer == GTK_RESPONSE_REJECT) {
        gtk_widget_destroy(w);          /* ends the program, and with it the transfers */
        return TRUE;
    }
    if (answer != GTK_RESPONSE_ACCEPT) return TRUE;
    if (!B.downloads) return FALSE;     /* finished while we were asking */
    gtk_widget_hide(w);                 /* quits when they finish */
    /* nobody could answer these any more, and they would keep us running */
    while (unanswered)
        gtk_dialog_response(GTK_DIALOG(((Wanted *)unanswered->data)->question), GTK_RESPONSE_CANCEL);
    return TRUE;
}

/* A child of a hidden-by-default widget, made visible in advance. */
static void put(GtkWidget *box, GtkWidget *w) {
    gtk_box_pack_start(GTK_BOX(box), w, FALSE, FALSE, 0);
    gtk_widget_show(w);
}

static GtkWidget *text(const char *markup) {
    GtkWidget *l = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 48);
    return l;
}

static void preview_end(GtkButton *b, gpointer d);

static void on_setup_bench(GtkButton *b, gpointer d);

static void build_notices(void) {
    /* The large one: opaque, over the whole page area. */
    B.notice = gtk_event_box_new();
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".sparrow-notice{background-color:@theme_base_color;color:@theme_text_color}", -1, NULL);
    GtkStyleContext *sc = gtk_widget_get_style_context(B.notice);
    gtk_style_context_add_provider(sc, GTK_STYLE_PROVIDER(css),
                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_style_context_add_class(sc, "sparrow-notice");
    g_object_unref(css);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_container_set_border_width(GTK_CONTAINER(box), 16);
    GtkWidget *big = gtk_image_new_from_icon_name(APP_ID, GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(big), 96);
    put(box, big);
    C.notice_icon = big;
    B.notice_title = text("<span size='xx-large' weight='bold'>"
                          "Please wait: Sparrow is getting ready</span>");
    put(box, B.notice_title);
    B.notice_text = text("<span size='large'>The ad blocker is being set up. This happens after "
                         "the block lists change.\n\nPages will load by themselves when it is "
                         "done.</span>");
    put(box, B.notice_text);
    B.notice_bar = gtk_progress_bar_new();
    put(box, B.notice_bar);
    B.notice_what = text("");
    put(box, B.notice_what);

    /* only during the first launch */
    B.setup_search = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(B.setup_search, GTK_ALIGN_CENTER);
    put(B.setup_search, gtk_label_new("Search engine:"));
    put(B.setup_search, engine_combo());
    gtk_widget_set_no_show_all(B.setup_search, TRUE);
    gtk_box_pack_start(GTK_BOX(box), B.setup_search, FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
    C.notice_row = row;
    B.setup_mpv = gtk_button_new_with_label("Install mpv (asks for your password)");
    g_signal_connect(B.setup_mpv, "clicked", G_CALLBACK(on_setup_mpv), NULL);
    B.setup_bench = gtk_button_new_with_label("Optimize...");
    g_signal_connect(B.setup_bench, "clicked", G_CALLBACK(on_setup_bench), NULL);
    gtk_widget_set_no_show_all(B.setup_bench, TRUE);
    gtk_box_pack_start(GTK_BOX(row), B.setup_bench, FALSE, FALSE, 0);
    B.setup_skip = gtk_button_new_with_label("Skip");
    g_signal_connect(B.setup_skip, "clicked", G_CALLBACK(on_setup_skip), NULL);
    gtk_box_pack_start(GTK_BOX(row), B.setup_mpv, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), B.setup_skip, FALSE, FALSE, 0);
    gtk_widget_set_no_show_all(B.setup_mpv, TRUE);
    gtk_widget_set_no_show_all(B.setup_skip, TRUE);
    put(box, row);
    B.preview_close = gtk_button_new_with_label("Close preview");
    gtk_widget_set_halign(B.preview_close, GTK_ALIGN_CENTER);
    g_signal_connect(B.preview_close, "clicked", G_CALLBACK(preview_end), NULL);
    gtk_widget_set_no_show_all(B.preview_close, TRUE);
    gtk_box_pack_start(GTK_BOX(box), B.preview_close, FALSE, FALSE, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);       /* for a low window or large text */
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), box);
    gtk_container_add(GTK_CONTAINER(B.notice), scroll);
    gtk_widget_show_all(scroll);
    gtk_widget_set_no_show_all(B.notice, TRUE);

    /* The small one, for work that does not stop browsing. */
    B.banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(B.banner), 8);
    GtkWidget *icon = gtk_image_new();
    set_shield_image(icon, 24, SHIELD_ON);
    put(B.banner, icon);
    B.banner_what = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(B.banner_what), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(B.banner_what), 0);
    gtk_box_pack_start(GTK_BOX(B.banner), B.banner_what, TRUE, TRUE, 0);
    gtk_widget_show(B.banner_what);
    B.banner_bar = gtk_progress_bar_new();
    gtk_widget_set_valign(B.banner_bar, GTK_ALIGN_CENTER);
    put(B.banner, B.banner_bar);
    gtk_widget_set_no_show_all(B.banner, TRUE);
}

/* ---------- the phone layout ---------- */

/* A long press does what a right click does, for touch screens (it also works with a held
 * mouse button). The press is claimed, so the button is not clicked as well. The menu opens
 * when the finger lifts: a menu that opens under a held press closes again on its release. */
static void on_long_press(GtkGestureLongPress *g, double x, double y, gpointer fn) {
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    g_object_set_data(G_OBJECT(g), "held", GINT_TO_POINTER(1));
}

static void on_long_press_end(GtkGesture *g, GdkEventSequence *seq, gpointer fn) {
    if (!g_object_get_data(G_OBJECT(g), "held")) return;
    g_object_set_data(G_OBJECT(g), "held", NULL);
    ((void (*)(GtkWidget *))fn)(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)));
}

static void long_press(GtkWidget *w, void (*fn)(GtkWidget *)) {
    GtkGesture *g = gtk_gesture_long_press_new(w);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
    g_signal_connect(g, "pressed", G_CALLBACK(on_long_press), NULL);
    g_signal_connect(g, "end", G_CALLBACK(on_long_press_end), (gpointer)fn);
    g_object_set_data_full(G_OBJECT(w), "long-press", g, g_object_unref);
}

static void long_back(GtkWidget *w) { history_menu(w, NULL, FALSE); }
static void long_forward(GtkWidget *w) { history_menu(w, NULL, TRUE); }
static void long_tabs(GtkWidget *w) { closed_tabs_menu(w, NULL); }

/* the tabs in the window, as the tab list shows them */
static guint tabs_shown(void) {
    guint n = 0;
    for (int i = 0; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(B.book)); i++)
        if (g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(B.book), i)), "tab")) n++;
    return n;
}

static void tabs_count_update(void) {
    if (!C.tabs_count) return;
    char n[16];
    guint count = tabs_shown();
    g_snprintf(n, sizeof n, count > 99 ? ":D" : "%u", count);
    gtk_label_set_text(GTK_LABEL(C.tabs_count), n);
}

/* --- the list of tabs --- */

static gboolean switcher_shown(void) {
    return C.stack && gtk_stack_get_visible_child(GTK_STACK(C.stack)) == C.switcher;
}

static void switcher_hide(void) {
    if (switcher_shown()) gtk_stack_set_visible_child(GTK_STACK(C.stack), C.browser);
}

static void on_switcher_row(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    Tab *t = g_object_get_data(G_OBJECT(row), "tab");
    switcher_hide();
    if (t && g_list_find(B.tabs, t))
        gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book),
                                      gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page));
}

static void on_switcher_close(GtkButton *b, Tab *t) {
    if (g_list_find(B.tabs, t)) tab_close(t, TRUE);        /* the list follows (page-removed) */
}

static void on_switcher_menu(GtkButton *b, Tab *t) {
    if (g_list_find(B.tabs, t)) show_tab_menu(t, NULL, GTK_WIDGET(b));
}

static void on_switcher_new(GtkButton *b, gpointer priv) {
    switcher_hide();
    if (priv) tab_new_private("sparrow:home", TRUE);
    else tab_new("sparrow:home", TRUE);
}

static void on_switcher_reopen(GtkButton *b, gpointer d) {
    switcher_hide();
    reopen_tab();
}

/* the tab's own icon, as its tab shows it */
static GtkWidget *tab_icon_copy(Tab *t) {
    GtkWidget *img = gtk_image_new();
    if (gtk_image_get_storage_type(GTK_IMAGE(t->icon)) == GTK_IMAGE_SURFACE) {
        cairo_surface_t *sf = NULL;
        g_object_get(t->icon, "surface", &sf, NULL);
        gtk_image_set_from_surface(GTK_IMAGE(img), sf);
        if (sf) cairo_surface_destroy(sf);
    } else {
        char *name = NULL;
        g_object_get(t->icon, "icon-name", &name, NULL);
        gtk_image_set_from_icon_name(GTK_IMAGE(img), name, GTK_ICON_SIZE_MENU);
        g_free(name);
    }
    gtk_widget_set_opacity(img, gtk_widget_get_opacity(t->icon));
    return img;
}

static void label_row_style(GtkWidget *w) {
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    gtk_label_set_ellipsize(GTK_LABEL(w), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(w), 8);
}

static void switcher_fill(void) {
    if (!C.list) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(C.list));
    for (GList *l = old; l; l = l->next) gtk_widget_destroy(l->data);
    g_list_free(old);
    Tab *cur = current_tab();
    guint n = 0;
    for (int i = 0; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(B.book)); i++) {
        Tab *t = g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(B.book), i)), "tab");
        if (!t) continue;
        n++;
        GtkWidget *row = gtk_list_box_row_new(), *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        g_object_set_data(G_OBJECT(row), "tab", t);
        gtk_container_set_border_width(GTK_CONTAINER(box), 6);
        gtk_box_pack_start(GTK_BOX(box), tab_icon_copy(t), FALSE, FALSE, 0);
        GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gboolean home = g_str_equal(t->uri, "sparrow:home");
        char *shown = without_userinfo(t->uri);
        GtkWidget *title = gtk_label_new(t->title && *t->title ? t->title : home ? "Start page" : shown);
        GtkWidget *where = gtk_label_new(home ? "" : shown);
        g_free(shown);
        label_row_style(title);
        label_row_style(where);
        gtk_style_context_add_class(gtk_widget_get_style_context(where), "dim-label");
        if (t->priv) {
            char *m = g_markup_printf_escaped("<i>%s</i>  (private)", gtk_label_get_text(GTK_LABEL(title)));
            gtk_label_set_markup(GTK_LABEL(title), m);
            g_free(m);
        }
        gtk_box_pack_start(GTK_BOX(text), title, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(text), where, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box), text, TRUE, TRUE, 0);
        GtkWidget *more = icon_button("view-more-symbolic"), *x = icon_button("window-close-symbolic");
        gtk_widget_set_tooltip_text(more, "More for this tab");
        gtk_widget_set_tooltip_text(x, "Close this tab");
        gtk_button_set_relief(GTK_BUTTON(more), GTK_RELIEF_NONE);
        gtk_button_set_relief(GTK_BUTTON(x), GTK_RELIEF_NONE);
        gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(x, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(box), more, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box), x, FALSE, FALSE, 0);
        g_signal_connect(more, "clicked", G_CALLBACK(on_switcher_menu), t);
        g_signal_connect(x, "clicked", G_CALLBACK(on_switcher_close), t);
        gtk_container_add(GTK_CONTAINER(row), box);
        gtk_widget_show_all(row);
        gtk_container_add(GTK_CONTAINER(C.list), row);
        if (t == cur) gtk_list_box_select_row(GTK_LIST_BOX(C.list), GTK_LIST_BOX_ROW(row));
    }
    char *head = n == 1 ? g_strdup("1 tab") : g_strdup_printf("%u tabs", n);
    gtk_label_set_text(GTK_LABEL(C.title), head);
    g_free(head);
    gtk_widget_set_sensitive(C.reopen, !g_queue_is_empty(&closed_tabs));
}

static void on_tabs_button(GtkButton *b, gpointer d) {
    if (switcher_shown()) { switcher_hide(); return; }
    switcher_fill();
    gtk_stack_set_visible_child(GTK_STACK(C.stack), C.switcher);
}

static gboolean switcher_refill_idle(gpointer d) {
    if (switcher_shown()) switcher_fill();
    return G_SOURCE_REMOVE;
}

static void on_tab_count(GtkNotebook *nb, GtkWidget *child, guint n, gpointer added) {
    tabs_count_update();
    if (added) switcher_hide();                 /* a new tab is to be seen */
    else if (switcher_shown()) g_idle_add(switcher_refill_idle, NULL);
}

static GtkWidget *switcher_new(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(head), 6);
    GtkWidget *back = gtk_button_new_with_label("Done");
    g_signal_connect_swapped(back, "clicked", G_CALLBACK(switcher_hide), NULL);
    C.title = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(C.title), "sw-switcher-title");
    GtkWidget *add = button("tab-new-symbolic", "New tab", G_CALLBACK(on_switcher_new));
    GtkWidget *priv = button("changes-prevent-symbolic", "New private tab", NULL);
    g_signal_connect(priv, "clicked", G_CALLBACK(on_switcher_new), GINT_TO_POINTER(1));
    gtk_box_pack_start(GTK_BOX(head), back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(head), C.title, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(head), priv, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(head), add, FALSE, FALSE, 0);
    C.list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(C.list), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(C.list), TRUE);
    g_signal_connect(C.list, "row-activated", G_CALLBACK(on_switcher_row), NULL);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sc), C.list);
    C.reopen = gtk_button_new_with_label("Reopen closed tab");
    gtk_container_set_border_width(GTK_CONTAINER(C.reopen), 6);
    g_signal_connect(C.reopen, "clicked", G_CALLBACK(on_switcher_reopen), NULL);
    gtk_box_pack_start(GTK_BOX(box), head, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), C.reopen, FALSE, FALSE, 0);
    return box;
}

/* --- switching layouts --- */

static void move_child(GtkWidget *w, GtkWidget *to, int pos, gboolean expand) {
    g_object_ref(w);
    GtkWidget *from = gtk_widget_get_parent(w);
    if (from) gtk_container_remove(GTK_CONTAINER(from), w);
    gtk_box_pack_start(GTK_BOX(to), w, expand, expand, 0);
    gtk_box_reorder_child(GTK_BOX(to), w, pos);
    g_object_unref(w);
}

/* The same buttons move between the bars, so whatever keeps them up to date (sensitivity,
 * icons, the shield's count) needs to know nothing of this. */
static void set_compact(gboolean on) {
    if (on == C.on || !C.bottom) return;
    C.on = on;
    newer_bar_layout(on);
    if (on) {               /* bottom: Back Forward Tabs Simple-view Shield Menu */
        move_child(B.back, C.bottom, 0, TRUE);
        move_child(B.fwd, C.bottom, 1, TRUE);
        move_child(B.light_button, C.bottom, 3, TRUE);
        move_child(B.shield, C.bottom, 4, TRUE);
        move_child(C.menu, C.bottom, 5, TRUE);
    } else {                /* top: Back Forward Reload Home [address] Simple-view Star Shield Downloads Menu */
        switcher_hide();
        move_child(B.back, B.toolbar, 0, FALSE);
        move_child(B.fwd, B.toolbar, 1, FALSE);
        move_child(B.light_button, B.toolbar, 5, FALSE);
        move_child(B.shield, B.toolbar, 7, FALSE);
        move_child(C.menu, B.toolbar, 9, FALSE);
    }
    gtk_widget_set_visible(C.home, !on);
    gtk_widget_set_visible(B.star, !on);
    gtk_widget_set_visible(C.bottom, on);
    /* the setup screens: buttons below each other */
    GtkOrientation way = on ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
    gtk_orientable_set_orientation(GTK_ORIENTABLE(C.notice_row), way);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(B.setup_search), way);
    gtk_widget_set_visible(C.notice_icon, !on);
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(B.book), !on);
    /* hidden with the row, but GTK would still give it the keyboard: then no key does anything */
    GtkWidget *plus = gtk_notebook_get_action_widget(GTK_NOTEBOOK(B.book), GTK_PACK_END);
    if (plus) gtk_widget_set_visible(plus, !on);
    tabs_count_update();
}

/* Narrower than 600 pixels: the phone layout; back at 640 (no flapping in between).
 * SPARROW_COMPACT=1 or 0 forces it, for tests. */
static gboolean compact_wanted(int width) {
    const char *force = g_getenv("SPARROW_COMPACT");
    if (force) return atoi(force) != 0;
    return C.on ? width < 640 : width < 600;
}

static guint compact_idle;

static gboolean compact_apply(gpointer d) {
    compact_idle = 0;
    if (B.win) set_compact(compact_wanted(gtk_widget_get_allocated_width(B.win)));
    return G_SOURCE_REMOVE;
}

static void on_window_size(GtkWidget *w, GdkRectangle *a, gpointer d) {
    /* not in the middle of a size allocation: after it */
    if (compact_wanted(a->width) != C.on && !compact_idle)
        compact_idle = g_idle_add(compact_apply, NULL);
}

static GtkWidget *bottom_bar_new(void) {
    C.bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_set_homogeneous(GTK_BOX(C.bottom), TRUE);
    gtk_widget_set_no_show_all(C.bottom, TRUE);
    C.tabs_button = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(C.tabs_button), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(C.tabs_button, "Tabs. Hold: reopen a closed tab");
    C.tabs_count = gtk_label_new("1");
    gtk_style_context_add_class(gtk_widget_get_style_context(C.tabs_count), "sw-tab-count");
    gtk_widget_set_halign(C.tabs_count, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(C.tabs_count, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(C.tabs_button), C.tabs_count);
    g_signal_connect(C.tabs_button, "clicked", G_CALLBACK(on_tabs_button), NULL);
    long_press(C.tabs_button, long_tabs);
    gtk_widget_show_all(C.tabs_button);
    gtk_box_pack_start(GTK_BOX(C.bottom), C.tabs_button, TRUE, TRUE, 0);
    return C.bottom;
}

static void build_window(void) {
    tmark("building the window");
    /* private tabs: a violet address bar and italic tab titles */
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        "entry.private { background-image: none; background-color: #4a3568; color: #f1ecf8; }"
        "entry.private selection { background-color: #8e6cc4; }"
        /* the phone layout's tabs button shows the number of tabs in a box */
        ".sw-tab-count { border: 2px solid; border-radius: 5px; padding: 0 5px; font-weight: bold;"
        " min-width: 12px; }"
        ".sw-switcher-title { font-weight: bold; }", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    B.win = gtk_application_window_new(B.app);
    GdkRectangle win_area;
    screen_area(&win_area);
    fit_window(GTK_WINDOW(B.win), 1000, 680);       /* old computers often have 800x600 or 1024x768 */

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    B.toolbar = bar;
    B.back = button("go-previous-symbolic", "Back (Alt+Left)", G_CALLBACK(on_back));
    B.fwd = button("go-next-symbolic", "Forward (Alt+Right)", G_CALLBACK(on_fwd));
    B.reload = button("view-refresh-symbolic", "Reload / stop", G_CALLBACK(on_reload));
    B.url = gtk_entry_new();
    update_placeholder();
    g_signal_connect(B.url, "activate", G_CALLBACK(on_url_go), NULL);
    g_signal_connect(B.url, "copy-clipboard", G_CALLBACK(on_url_copy), NULL);
    g_signal_connect(B.url, "cut-clipboard", G_CALLBACK(on_url_copy), GINT_TO_POINTER(1));
    g_signal_connect(B.url, "changed", G_CALLBACK(on_url_edit), NULL);
    g_signal_connect(B.url, "icon-press", G_CALLBACK(on_padlock), NULL);
    g_signal_connect(B.url, "button-press-event", G_CALLBACK(on_url_click), NULL);
    g_signal_connect(B.url, "populate-popup", G_CALLBACK(on_url_menu), NULL);

    B.completions = gtk_list_store_new(1, G_TYPE_STRING);
    each_bookmark(add_completion, B.completions);
    GtkEntryCompletion *comp = gtk_entry_completion_new();
    gtk_entry_completion_set_model(comp, GTK_TREE_MODEL(B.completions));
    gtk_entry_completion_set_text_column(comp, 0);
    gtk_entry_completion_set_match_func(comp, completion_fits, NULL, NULL);
    g_signal_connect(comp, "match-selected", G_CALLBACK(on_completion), NULL);
    gtk_entry_set_completion(GTK_ENTRY(B.url), comp);
    g_object_unref(comp);

    B.shield = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(B.shield), GTK_RELIEF_NONE);
    B.shield_img = gtk_image_new();
    B.shield_state = -1;
    gtk_container_add(GTK_CONTAINER(B.shield), B.shield_img);
    g_signal_connect(B.shield, "clicked", G_CALLBACK(on_shield), NULL);

    B.light_button = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(B.light_button),
        icon_image("accessories-dictionary-symbolic"));
    gtk_button_set_relief(GTK_BUTTON(B.light_button), GTK_RELIEF_NONE);
    g_signal_connect(B.light_button, "toggled", G_CALLBACK(on_light), NULL);

    B.star = button("non-starred-symbolic", "Bookmark this page (Ctrl+D)", G_CALLBACK(on_star));

    gtk_box_pack_start(GTK_BOX(bar), B.back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.fwd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.reload, FALSE, FALSE, 0);
    C.home = button("go-home-symbolic", "Start page", G_CALLBACK(on_home));
    gtk_box_pack_start(GTK_BOX(bar), C.home, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.url, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.light_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.star, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), B.shield, FALSE, FALSE, 0);
    DM.button = button("folder-download-symbolic", "Downloads", G_CALLBACK(on_dl_button_click));
    gtk_widget_set_no_show_all(DM.button, TRUE);
    gtk_box_pack_start(GTK_BOX(bar), DM.button, FALSE, FALSE, 0);
    C.menu = button("open-menu-symbolic", "Menu", G_CALLBACK(on_menu));
    gtk_box_pack_start(GTK_BOX(bar), C.menu, FALSE, FALSE, 0);
    long_press(B.back, long_back);              /* the right-click menus, for touch */
    long_press(B.fwd, long_forward);
    /* the phone layout's list of tabs gives way to what these show */
    for (GtkWidget **w = (GtkWidget *[]){ B.back, B.fwd, B.reload, B.light_button, NULL }; *w; w++)
        g_signal_connect_swapped(*w, "clicked", G_CALLBACK(switcher_hide), NULL);
    g_signal_connect_swapped(B.url, "activate", G_CALLBACK(switcher_hide), NULL);

    B.book = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(B.book), TRUE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(B.book), FALSE);
    g_signal_connect(B.book, "switch-page", G_CALLBACK(on_switch), NULL);
    g_signal_connect(B.book, "button-press-event", G_CALLBACK(on_strip_click), NULL);
    g_signal_connect(B.book, "page-added", G_CALLBACK(on_tab_count), GINT_TO_POINTER(1));
    g_signal_connect(B.book, "page-removed", G_CALLBACK(on_tab_count), NULL);
    g_signal_connect(B.book, "page-reordered", G_CALLBACK(save_session), NULL);
    g_signal_connect(B.back, "button-press-event", G_CALLBACK(on_history_click), NULL);
    g_signal_connect(B.fwd, "button-press-event", G_CALLBACK(on_history_click),
                     GINT_TO_POINTER(1));
    /* The new-tab button sits at the right end of the tab row. */
    GtkWidget *plus = button("tab-new-symbolic", "New tab (Ctrl+T). Right click: reopen a closed tab",
                             G_CALLBACK(on_newtab));
    g_signal_connect(plus, "button-press-event", G_CALLBACK(on_plus_click), NULL);
    gtk_widget_show_all(plus);
    gtk_notebook_set_action_widget(GTK_NOTEBOOK(B.book), plus, GTK_PACK_END);

    B.findbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_start(B.findbar, 6);
    B.findentry = gtk_search_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(B.findentry), 5);           /* a phone's width is enough for */
    gtk_entry_set_max_width_chars(GTK_ENTRY(B.findentry), 20);      /* it with the number of matches */
    find_result = gtk_label_new("");
    g_signal_connect(B.findentry, "changed", G_CALLBACK(on_find_changed), NULL);
    g_signal_connect(B.findentry, "activate", G_CALLBACK(on_find_next), NULL);
    g_signal_connect(B.findentry, "key-press-event", G_CALLBACK(on_find_key), NULL);
    gtk_box_pack_start(GTK_BOX(B.findbar), gtk_label_new("Find:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(B.findbar), B.findentry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(B.findbar), button("go-up-symbolic", "Previous (Shift+Enter)",
                       G_CALLBACK(on_find_prev_button)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(B.findbar), button("go-down-symbolic", "Next (Enter)",
                       G_CALLBACK(on_find_next_button)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(B.findbar), find_result, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(B.findbar), button("window-close-symbolic", "Close (Esc)",
                       G_CALLBACK(find_hide)), FALSE, FALSE, 0);

    B.status = gtk_label_new(NULL);
    gtk_label_set_ellipsize(GTK_LABEL(B.status), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_xalign(GTK_LABEL(B.status), 0);
    gtk_widget_set_margin_start(B.status, 6);
    gtk_widget_set_margin_end(B.status, 6);

    gtk_box_pack_start(GTK_BOX(root), bar, FALSE, FALSE, 0);
    build_notices();
    GtkWidget *stack = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(stack), B.book);
    gtk_overlay_add_overlay(GTK_OVERLAY(stack), B.notice);
    gtk_box_pack_start(GTK_BOX(root), B.banner, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), deps_bar_new(), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), newer_bar_new(), FALSE, FALSE, 0);
    C.browser = stack;
    C.switcher = switcher_new();
    C.stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(C.stack), C.browser, "browser");
    gtk_stack_add_named(GTK_STACK(C.stack), C.switcher, "tabs");
    gtk_box_pack_start(GTK_BOX(root), C.stack, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), B.findbar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), B.status, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), bottom_bar_new(), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(B.win), root);

    g_signal_connect(B.win, "key-press-event", G_CALLBACK(on_key), NULL);
    g_signal_connect(B.win, "key-release-event", G_CALLBACK(on_key_release), NULL);
    g_signal_connect(B.win, "delete-event", G_CALLBACK(on_delete), NULL);
    g_signal_connect(B.win, "destroy", G_CALLBACK(on_destroy), NULL);
    g_signal_connect(B.win, "size-allocate", G_CALLBACK(on_window_size), NULL);
    tmark("window parts made");
    gtk_widget_show_all(root);
    gtk_widget_hide(B.findbar);
    gtk_widget_hide(B.status);
    /* a phone screen gets the phone layout from the start: the wide one would not fit */
    if (compact_wanted(win_area.width)) set_compact(TRUE);
    gtk_widget_show(B.win);
    tmark("window shown");
}

/* ---------- startup ---------- */

static void setup_context(void) {
    long ram = total_ram_mb();
    int n = g_key_file_get_integer(B.cfg, "browser", "max-live-tabs", NULL);
    B.max_live = n > 0 ? n : auto_tabs();

    WebKitWebsiteDataManager *dm;
    WebKitMemoryPressureSettings *mp = NULL;
    if (B.tuning) {
        /* The engine starts freeing caches and collecting garbage as a
         * process approaches this limit. Nothing is killed. */
        mp = webkit_memory_pressure_settings_new();
        webkit_memory_pressure_settings_set_memory_limit(mp, CLAMP(ram * 2 / 5, 200, 800));
        webkit_memory_pressure_settings_set_conservative_threshold(mp, 0.33);
        webkit_memory_pressure_settings_set_strict_threshold(mp, 0.5);
        webkit_memory_pressure_settings_set_poll_interval(mp, 5);
        webkit_website_data_manager_set_memory_pressure_settings(mp);  /* network process */
    }
    dm = webkit_website_data_manager_new("base-data-directory", B.datadir,
                                         "base-cache-directory", B.cachedir, NULL);
    doh_apply(dm);
    webkit_website_data_manager_set_tls_errors_policy(dm, WEBKIT_TLS_ERRORS_POLICY_FAIL);
    webkit_website_data_manager_set_itp_enabled(dm, !g_getenv("SPARROW_TEST_NO_ITP"));   /* the variable: for measuring */

    B.ctx = g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "website-data-manager", dm,
                         mp ? "memory-pressure-settings" : NULL, mp, NULL);
    if (mp) webkit_memory_pressure_settings_free(mp);

    /* Web pages run in a sandbox. Must be set before any page process exists. */
    if (!g_getenv("SPARROW_NO_SANDBOX"))
        webkit_web_context_set_sandbox_enabled(B.ctx, TRUE);
    set_cache_model();

    char *cookies = g_build_filename(B.datadir, "cookies.sqlite", NULL);
    check_cookie_file(cookies);
    char *hsts = g_build_filename(B.cachedir, "hsts-storage.sqlite", NULL);
    check_https_file(hsts);
    g_free(hsts);
    WebKitCookieManager *cm = webkit_web_context_get_cookie_manager(B.ctx);
    webkit_cookie_manager_set_persistent_storage(cm, cookies, WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
    webkit_cookie_manager_set_accept_policy(cm, WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
    g_free(cookies);

    load_clean_rules();
    push_clean();
    if (B.extdir) {
        g_signal_connect(B.ctx, "initialize-web-extensions", G_CALLBACK(on_init_extensions), NULL);
        webkit_web_context_add_path_to_sandbox(B.ctx, B.extdir, TRUE);
        webkit_web_context_set_web_extensions_directory(B.ctx, B.extdir);
    }

    char *icons = g_build_filename(B.cachedir, "favicons", NULL);       /* the engine's store, up to 0.1.4 */
    delete_tree(icons);
    g_free(icons);

    webkit_web_context_register_uri_scheme(B.ctx, "sparrow", on_internal_page, NULL, NULL);
    WebKitSecurityManager *sm = webkit_web_context_get_security_manager(B.ctx);
    webkit_security_manager_register_uri_scheme_as_local(sm, "sparrow");
    webkit_security_manager_register_uri_scheme_as_display_isolated(sm, "sparrow");
    g_signal_connect(B.ctx, "download-started", G_CALLBACK(on_download), NULL);
}

/* The engine context of private tabs: its data manager keeps everything in memory, so
 * cookies, the cache and site data end with the last private tab. It has its own page
 * and network processes. */
static WebKitWebContext *private_context(void) {
    if (B.pctx) return B.pctx;
    WebKitMemoryPressureSettings *mp = NULL;
    if (B.tuning) {
        mp = webkit_memory_pressure_settings_new();
        webkit_memory_pressure_settings_set_memory_limit(mp, CLAMP(total_ram_mb() * 2 / 5, 200, 800));
        webkit_memory_pressure_settings_set_conservative_threshold(mp, 0.33);
        webkit_memory_pressure_settings_set_strict_threshold(mp, 0.5);
        webkit_memory_pressure_settings_set_poll_interval(mp, 5);
    }
    WebKitWebsiteDataManager *dm = webkit_website_data_manager_new_ephemeral();
    doh_apply(dm);
    webkit_website_data_manager_set_tls_errors_policy(dm, WEBKIT_TLS_ERRORS_POLICY_FAIL);
    webkit_website_data_manager_set_itp_enabled(dm, TRUE);
    B.pctx = g_object_new(WEBKIT_TYPE_WEB_CONTEXT, "website-data-manager", dm,
                           mp ? "memory-pressure-settings" : NULL, mp, NULL);
    g_object_unref(dm);
    if (mp) webkit_memory_pressure_settings_free(mp);
    if (!g_getenv("SPARROW_NO_SANDBOX")) webkit_web_context_set_sandbox_enabled(B.pctx, TRUE);
    if (B.tuning) webkit_web_context_set_cache_model(B.pctx, WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
    webkit_cookie_manager_set_accept_policy(webkit_web_context_get_cookie_manager(B.pctx),
                                            WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
    if (B.extdir) {
        g_signal_connect(B.pctx, "initialize-web-extensions", G_CALLBACK(on_init_extensions), NULL);
        webkit_web_context_add_path_to_sandbox(B.pctx, B.extdir, TRUE);
        webkit_web_context_set_web_extensions_directory(B.pctx, B.extdir);
    }
    webkit_web_context_register_uri_scheme(B.pctx, "sparrow", on_internal_page, NULL, NULL);
    WebKitSecurityManager *sm = webkit_web_context_get_security_manager(B.pctx);
    webkit_security_manager_register_uri_scheme_as_local(sm, "sparrow");
    webkit_security_manager_register_uri_scheme_as_display_isolated(sm, "sparrow");
    g_signal_connect(B.pctx, "download-started", G_CALLBACK(on_download), NULL);
    return B.pctx;
}

/* Gives a new window its icon. GTK would do so from the icon's name, but then keeps every
 * size of the picture in memory (0.75 MB); here they go once the X server has them. */
static int by_width(gconstpointer a, gconstpointer b) {
    return gdk_pixbuf_get_width((GdkPixbuf *)a) - gdk_pixbuf_get_width((GdkPixbuf *)b);
}

static gboolean icon_for_window(GSignalInvocationHint *hint, guint n, const GValue *v, gpointer d) {
    GtkWidget *w = g_value_get_object(v);
    if (!GTK_IS_WINDOW(w) || gtk_window_get_window_type(GTK_WINDOW(w)) != GTK_WINDOW_TOPLEVEL) return TRUE;
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    int *sizes = gtk_icon_theme_get_icon_sizes(theme, APP_ID);
    GList *all = NULL;
    for (int i = 0; sizes[i]; i++) {
        int px = sizes[i];
        if (px < 0) continue;                                       /* the drawing: any size */
        GtkIconInfo *info = gtk_icon_theme_lookup_icon(theme, APP_ID, px, 0);
        const char *file = info ? gtk_icon_info_get_filename(info) : NULL;
        GdkPixbuf *p = file ? gdk_pixbuf_new_from_file_at_size(file, px, px, NULL) : NULL;
        if (p) all = g_list_insert_sorted(all, p, by_width);
        g_clear_object(&info);
    }
    if (all) gdk_window_set_icon_list(gtk_widget_get_window(w), all);
    g_list_free_full(all, g_object_unref);
    g_free(sizes);
    return TRUE;                /* and for the next window */
}

/* The icon is found even when run from the build folder, not installed. */
static void use_own_icon(void) {
    char *dir = g_path_get_dirname(B.self);
    const char *const places[] = { "icons", "../share/icons" };
    for (int i = 0; i < 2; i++) {
        char *d = g_build_filename(dir, places[i], NULL);
        if (g_file_test(d, G_FILE_TEST_IS_DIR))
            gtk_icon_theme_append_search_path(gtk_icon_theme_get_default(), d);
        g_free(d);
    }
    g_free(dir);
    if (on_wayland()) gtk_window_set_default_icon_name(APP_ID);
    else g_signal_add_emission_hook(g_signal_lookup("realize", GTK_TYPE_WIDGET), 0, icon_for_window, NULL, NULL);
}

static void apply_globals_early(void) {
    if (cfg_bool("dark", FALSE))
        g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
}

static gboolean doh_failed;          /* encrypted DNS was asked for and did not start */
static gboolean settings_damaged;    /* see load_ini() */

static void on_startup(GApplication *app, gpointer d) {
    alarm(0);                           /* this is the running Sparrow: see no_answer() */
    signal(SIGALRM, SIG_DFL);
    char *wanted = cfg_str("dns-provider", "off");
    if (!g_str_equal(wanted, "off")) {          /* asked for: either it runs or the user is told */
        char *url = dns_provider_url();
        if (!url || !doh_start()) doh_failed = TRUE;
        g_free(url);
    }
    g_free(wanted);
    if (B.tuning)   /* also makes pages see prefers-reduced-motion */
        g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, NULL);
    setup_context();
    make_scripts();
    apply_globals_early();
    use_own_icon();
    tmark("engine set up");
}

/* Normally a second start hands its page to the Sparrow that is running, over the session
 * bus. Without a bus both run, on the same files. TRUE if another one has them already;
 * with "take" they count as this one's from here on. */
static gboolean profile_shared(gboolean take) {
    char *p = g_build_filename(B.confdir, "in-use", NULL);
    int fd = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0600);     /* stays open, and locked, until the end */
    g_free(p);
    gboolean shared = fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    if (fd >= 0 && !take) close(fd);
    return shared;
}

static int on_command_line(GApplication *app, GApplicationCommandLine *cl, gpointer d) {
    int argc;
    char **argv = g_application_command_line_get_arguments(cl, &argc);
    gboolean first = !B.win;
    if (first) {
        build_window();
        if (doh_failed)
            start_message("Encrypted DNS could not be started, so the system's DNS is used.");
        if (cookies_damaged)
            start_message("The file with your cookies was damaged and had to be deleted: you will "
                          "have to sign in to sites again.");
        if (settings_damaged)
            start_message("Some of your settings were damaged and are back at their defaults. The "
                          "file was kept, with \".damaged\" at the end of its name.");
        if (profile_shared(TRUE))
            start_message("Another Sparrow is running with the same settings and bookmarks. Close "
                          "one of them: what is changed in one can be lost to the other.");
        init_filters();
        list_schedule_start();
        gpu_trial_begin();
        if (B.gpu_fell_back)
            start_message("Sparrow did not stay running last time with the graphics card on, so it "
                          "has been switched off.");
        g_timeout_add_seconds(2, warm_connections, NULL);      /* after the first page has started */
        spare_sync();
        g_timeout_add_seconds(5, memory_watch, NULL);
        g_timeout_add_seconds(2, deps_check, NULL);       /* anything this system lacks? */
        g_timeout_add_seconds(3, nv_start, NULL);         /* a newer Sparrow, found earlier? */
        if (g_getenv("SPARROW_SKIP_SETUP")) {            /* for testing */
            start_filters(&B.ads);
        } else if (!have_state("ran")) {
            setup_start();
        } else {
            start_filters(&B.ads);
            g_timeout_add_seconds(20, setup_retry, NULL);
        }
    }
    int urls = 0;
    for (int i = 1; i < argc; i++) urls += argv[i][0] != '-';
    /* Keep the previous tabs even when started by clicking a link. */
    gboolean cut_short = first && start_note_leave();
    gboolean restored = first && restore_session(urls == 0 && !cut_short);
    if (cut_short && restored) {
        start_message("Sparrow ended soon after its last start. Your tabs are here, but none was "
                      "loaded: click one to load it.");
        restored = FALSE;               /* a start page in front of them */
    }
    for (int i = 1, seen = 0; i < argc; i++) {
        if (argv[i][0] == '-') continue;
        char *path = g_canonicalize_filename(argv[i], g_application_command_line_get_cwd(cl));
        char *u = g_file_test(path, G_FILE_TEST_EXISTS)
            ? g_filename_to_uri(path, NULL, NULL) : resolve_input(argv[i]);
        if (u) {
            char *to = link_for(u, NULL);   /* a link clicked in another program */
            tab_new(to, ++seen == urls);    /* load only the one shown */
            g_free(to);
        }
        g_free(u);
        g_free(path);
    }
    if (!urls && (first ? !restored : TRUE)) {
        char *home = home_address();
        tab_new(home, TRUE);
        g_free(home);
    }
    gtk_window_present(GTK_WINDOW(B.win));
    if (start_says) status(start_says->str, 30);
    if (start_says) g_string_free(start_says, TRUE);
    start_says = NULL;
    if (first) tmark("window built");
    g_strfreev(argv);
    return 0;
}

/* The engine loads every library in this directory, so it holds only ours. */
static char *find_extension(const char *self) {
    char *dir = g_path_get_dirname(self);
    const char *const places[] = { "ext", "../lib/sparrow" };
    char *found = NULL;
    for (int i = 0; i < 2 && !found; i++) {
        char *d = g_build_filename(dir, places[i], NULL);
        char *so = g_build_filename(d, "sparrow-images.so", NULL);
        if (g_file_test(so, G_FILE_TEST_EXISTS)) found = g_canonicalize_filename(d, NULL);
        g_free(so);
        g_free(d);
    }
    g_free(dir);
    return found;
}

static char *find_light(const char *self) {
    char *dir = g_path_get_dirname(self);
    const char *const places[] = { "light", "../share/sparrow/light" };
    char *found = NULL;
    for (int i = 0; i < 2 && !found; i++) {
        char *js = g_build_filename(dir, places[i], "light.js", NULL);
        if (g_file_test(js, G_FILE_TEST_EXISTS)) found = g_path_get_dirname(js);
        g_free(js);
    }
    g_free(dir);
    return found;
}

static char *find_filters(const char *self) {
    const char *env = g_getenv("SPARROW_FILTERS");
    if (env) return g_strdup(env);
    char *user = g_build_filename(B.datadir, "filters", NULL);    /* updated lists */
    char *dir = g_path_get_dirname(self);
    char *beside = g_build_filename(dir, "filters", NULL);
    char *installed = g_build_filename(dir, "..", "share", "sparrow", "filters", NULL);
    g_free(dir);
    if (!g_file_test(user, G_FILE_TEST_IS_DIR)) {       /* ended while they were being replaced */
        char *old = g_build_filename(B.datadir, "filters.old", NULL);
        g_rename(old, user);
        g_free(old);
    }
    if (g_file_test(user, G_FILE_TEST_IS_DIR)) {
        GPtrArray *lists = filter_files(user, "ads");
        gboolean good = lists->len > 0;
        g_ptr_array_unref(lists);
        if (good) { g_free(beside); g_free(installed); return user; }
        remove_dir(user);                               /* nothing in it: fetch them again soon */
        state_set_time("lists-updated", 0);
    }
    g_free(user);
    if (g_file_test(beside, G_FILE_TEST_IS_DIR)) { g_free(installed); return beside; }
    g_free(beside);
    return installed;
}

/* Deletes a folder and everything in it, never following links. */
static void delete_tree(const char *path) {
    GStatBuf st;
    if (g_lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        GDir *d = g_dir_open(path, 0, NULL);
        const char *n;
        while (d && (n = g_dir_read_name(d))) {
            char *child = g_build_filename(path, n, NULL);
            delete_tree(child);
            g_free(child);
        }
        if (d) g_dir_close(d);
        g_rmdir(path);
    } else {
        g_unlink(path);
    }
}

/* The note that asked for it goes last: a reset that is cut short is finished at the next start. */
static void reset_everything(const char *note) {
    const char *const folders[] = { B.confdir, B.cachedir, B.datadir };
    for (int i = 0; i < 3; i++) {
        char *name = g_path_get_basename(folders[i]);
        gboolean ours = g_path_is_absolute(folders[i]) && g_str_equal(name, "sparrow");
        g_free(name);
        GDir *d = ours ? g_dir_open(folders[i], 0, NULL) : NULL;
        const char *n;
        while (d && (n = g_dir_read_name(d))) {
            char *child = g_build_filename(folders[i], n, NULL);
            if (!g_str_equal(child, note)) delete_tree(child);
            g_free(child);
        }
        if (d) g_dir_close(d);
    }
    int fd = open(B.datadir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        if (fsync(fd) != 0) g_debug("no fsync");
        close(fd);
    }
    g_unlink(note);
}

/* Engine switches go in the environment. Remember which ones are ours, so that a
 * restart does not carry a switched-off option over. */
static const char *env_set[32];

static void set_engine_env(const char *name, const char *value) {
    static int n;
    if (g_getenv(name)) return;                                         /* the user's wins */
    if (n >= (int)G_N_ELEMENTS(env_set) - 1) {
        g_printerr("sparrow: too many engine switches; %s not set\n", name);
        return;
    }
    g_setenv(name, value, TRUE);
    env_set[n++] = name;
}

/* Reading stops at a damaged line, and the next change of a setting would write only
 * what was read. Damaged lines are left out instead, and the file is kept as it was. */
static void load_ini(GKeyFile *k, const char *path) {
    GError *e = NULL;
    char *text = NULL;
    gsize n = 0;
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, &e) ||
        g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
        g_clear_error(&e);
        return;
    }
    g_printerr("sparrow: %s: %s\n", path, e->message);
    g_clear_error(&e);
    settings_damaged = TRUE;
    char *kept = g_strconcat(path, ".damaged", NULL);
    if (g_file_get_contents(path, &text, &n, NULL)) {
        g_file_set_contents_full(kept, text, n, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
        GString *good = g_string_new(NULL);
        char **line = g_strsplit(text, "\n", -1);
        gboolean group = FALSE;
        for (int i = 0; line[i]; i++) {
            const char *l = g_strstrip(line[i]);
            GKeyFile *one = g_key_file_new();
            char *alone = g_strconcat(*l == '[' ? "" : "[x]\n", l, "\n", NULL);
            gboolean ok = g_utf8_validate(l, -1, NULL) &&
                          g_key_file_load_from_data(one, alone, -1, G_KEY_FILE_NONE, NULL);
            if (*l == '[') group = ok;      /* what follows a damaged heading belongs nowhere */
            if (ok && group) g_string_append_printf(good, "%s\n", l);
            g_free(alone);
            g_key_file_free(one);
        }
        g_key_file_load_from_data(k, good->str, -1, G_KEY_FILE_NONE, NULL);
        g_strfreev(line);
        g_string_free(good, TRUE);
        g_free(text);
    } else {
        g_rename(path, kept);               /* unreadable: do not write over it */
    }
    g_free(kept);
}

/* A file is written beside the old one, as "session.A1B2C3", and then takes its place. What a
 * power cut or a kill left of that goes. */
static void remove_half_written(const char *dir) {
    static const char *const ours[] = { "session", "bookmarks", "config.ini", "sites.ini",
        "custom-lists.ini", "setup.ini", "dependencies.ini", NULL };
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        const char *dot = strrchr(n, '.');
        if (!dot || strlen(dot) != 7 || strspn(dot + 1, G_CSET_A_2_Z G_CSET_a_2_z G_CSET_DIGITS) != 6) continue;
        char *name = g_strndup(n, dot - n), *path = g_build_filename(dir, n, NULL);
        GStatBuf st;
        if (g_strv_contains(ours, name) && g_lstat(path, &st) == 0 && S_ISREG(st.st_mode) &&
            st.st_mtime < time(NULL) - 60) g_unlink(path);      /* not one being written now */
        g_free(path);
        g_free(name);
    }
    if (d) g_dir_close(d);
}

/* Without its own folders the engine crashes with nothing said. */
static void need_folder(const char *path) {
    if (g_path_is_absolute(path) && g_utf8_validate(path, -1, NULL) &&
        g_file_test(path, G_FILE_TEST_IS_DIR)) return;
    char *name = g_filename_display_name(path);
    const char *help = "Sparrow keeps your settings, bookmarks and cookies there. Check that your home "
        "folder exists, that you may write to it, that the disk is not full, and that its name has "
        "no damaged letters.";
    g_printerr("sparrow: cannot use the folder %s\n%s\n", name, help);
    if (gtk_init_check(NULL, NULL)) {
        GtkWidget *d = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                                              "Sparrow can't use the folder \"%s\"", name);
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", help);
        gtk_window_set_title(GTK_WINDOW(d), "Sparrow");
        gtk_dialog_run(GTK_DIALOG(d));
    }
    exit(1);
}

/* A second start hands its page to the Sparrow that is running and waits for it, for ever if
 * that one hangs. After a while it starts over as "--no-answer", which says so. */
static char *own_file;

static void no_answer(int sig) {
    char *again[] = { own_file, "--no-answer", NULL };
    execv(own_file, again);
    _exit(1);
}

static int running_pid(void) {
    guint32 pid = 0;
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    GVariant *r = bus ? g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "GetConnectionUnixProcessID", g_variant_new("(s)", APP_ID),
        G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 3000, NULL, NULL) : NULL;
    if (r) {
        g_variant_get(r, "(u)", &pid);
        g_variant_unref(r);
    }
    g_clear_object(&bus);
    char *path = g_strdup_printf("/proc/%u/comm", pid), *comm = NULL;
    if (!pid || !g_file_get_contents(path, &comm, NULL, NULL) || !g_str_has_prefix(comm, "sparrow")) pid = 0;
    g_free(comm);
    g_free(path);
    return pid;
}

static int no_answer_main(const char *self) {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);          /* inherited from the signal handler */
    int pid = running_pid();
    g_printerr("sparrow: the Sparrow that is running does not answer (process %d)\n", pid);
    if (!gtk_init_check(NULL, NULL)) return 1;
    GtkWidget *d = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
                                          "Sparrow is already running, but it does not answer");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d),
        "It may only be busy: wait a little and look at its window. If it stays like this, end it "
        "and start it again. Your tabs come back; what you typed into pages is lost.");
    gtk_window_set_title(GTK_WINDOW(d), "Sparrow");
    gtk_dialog_add_button(GTK_DIALOG(d), "_Wait", GTK_RESPONSE_CANCEL);
    if (pid) gtk_dialog_add_button(GTK_DIALOG(d), "_End it and start again", GTK_RESPONSE_ACCEPT);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_CANCEL);
    int answer = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    while (gtk_events_pending()) gtk_main_iteration();
    if (answer != GTK_RESPONSE_ACCEPT || running_pid() != pid) return 1;
    kill(pid, SIGTERM);
    for (int i = 0; i < 100 && kill(pid, 0) == 0; i++) {
        if (i == 50) kill(pid, SIGKILL);            /* five seconds for a normal end */
        g_usleep(100000);
    }
    char *again[] = { (char *)self, NULL };
    execv(self, again);
    return 1;
}

int main(int argc, char **argv) {
    own_file = g_file_read_link("/proc/self/exe", NULL);
    if (!own_file) own_file = argv[0];
    if (argc == 2 && g_str_equal(argv[1], "--no-answer")) return no_answer_main(own_file);
    if (argc == 2 && (g_str_equal(argv[1], "--preload") || g_str_equal(argv[1], "--preload-evict")))
        return preload_main(g_str_equal(argv[1], "--preload-evict"));
    if (argc == 3 && g_str_equal(argv[1], "--doh-proxy"))
        return doh_proxy_main(argv[2]);
    if (argc == 5 && g_str_equal(argv[1], "--compile-filters"))
        return compile_filters(argv[2], argv[3], argv[4], 0, 1);
    if (argc == 7 && g_str_equal(argv[1], "--compile-filters")) {
        guint count = CLAMP(atoi(argv[6]), 1, 8);
        return compile_filters(argv[2], argv[3], argv[4], MIN(atoi(argv[5]), (int)count - 1), count);
    }

    t_main = g_get_monotonic_time();
    B.tuning = TRUE;
    for (int i = 1; i < argc; i++)
        if (g_str_equal(argv[i], "--no-tuning")) B.tuning = FALSE;   /* for benchmarks */
    /* Many systems back every large memory reservation with 2 MB "huge" pages, so a few
     * bytes used make 2 MB resident. The engine reserves big areas and uses them thinly:
     * ordinary pages saved 40-50 MB per page shown. The setting is inherited by every process
     * started from here. The window and the network process run no heavy scripts and keep
     * it. Page processes pay for it in scripts that build much data (one test ran 55% longer),
     * so they take huge pages back (in the web extension) unless memory is short. */
    if (B.tuning && !g_getenv("SPARROW_KEEP_HUGE_PAGES")) {
        prctl(PR_SET_THP_DISABLE, 1, 0, 0, 0);
        if (total_ram_mb() > 2048) set_engine_env("SPARROW_PAGE_HUGE_PAGES", "1");
    }

    B.confdir = g_build_filename(g_get_user_config_dir(), "sparrow", NULL);
    B.lists = g_key_file_new();
    B.allowed = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    B.http_ok = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    B.datadir = g_build_filename(g_get_user_data_dir(), "sparrow", NULL);
    B.cachedir = g_build_filename(g_get_user_cache_dir(), "sparrow", NULL);
    g_mkdir_with_parents(B.confdir, 0700);
    g_mkdir_with_parents(B.datadir, 0700);
    g_mkdir_with_parents(B.cachedir, 0700);
    need_folder(B.confdir);
    need_folder(B.datadir);
    need_folder(B.cachedir);
    g_chmod(B.confdir, 0700);
    g_chmod(B.datadir, 0700);
    g_chmod(B.cachedir, 0700);
    remove_half_written(B.confdir);
    remove_half_written(B.datadir);

    /* A reset the user confirmed. The note proves it, also at a later start if the power went. */
    gboolean reset = argc == 2 && g_str_equal(argv[1], "--reset-now");
    char *wanted = g_build_filename(B.datadir, "reset-requested", NULL);
    if (g_file_test(wanted, G_FILE_TEST_EXISTS) && (reset || !profile_shared(FALSE))) {
        g_usleep(1500000);              /* the old engine processes are closing */
        reset_everything(wanted);
    }
    g_free(wanted);
    if (reset) argc = 1;

    /* An import, staged before the restart. One that was cut short (power, kill) left its marker
     * and is finished at the next start, whatever that start is for. */
    gboolean restored = FALSE, asked = argc == 2 && g_str_equal(argv[1], "--restore-now");
    char *marker = g_build_filename(B.datadir, "restore-requested", NULL);
    if (g_file_test(marker, G_FILE_TEST_EXISTS) && (asked || !profile_shared(FALSE))) {
        g_usleep(1500000);              /* the old engine processes are closing */
        apply_pending_restore();
        g_unlink(marker);
        restored = TRUE;
    }
    g_free(marker);
    if (asked) argc = 1;

    B.cfg = g_key_file_new();
    B.sites = g_key_file_new();
    char *p = g_build_filename(B.confdir, "config.ini", NULL);
    load_ini(B.cfg, p);
    g_free(p);
    p = g_build_filename(B.confdir, "sites.ini", NULL);
    load_ini(B.sites, p);
    g_free(p);
    p = g_build_filename(B.confdir, "custom-lists.ini", NULL);
    load_ini(B.lists, p);
    g_free(p);

    if (cfg_bool("clear-cache-on-quit", FALSE)) {      /* what a last run may have left */
        char *old = g_build_filename(B.cachedir, "WebKitCache", NULL);
        delete_tree(old);
        g_free(old);
    }
    B.self = g_file_read_link("/proc/self/exe", NULL);
    if (!B.self) B.self = g_strdup(argv[0]);
    if (restored) preload_apply(cfg_bool("preload-login", FALSE));
    B.filterdir = find_filters(B.self);
    B.extdir = find_extension(B.self);
    child.started = g_get_monotonic_time();
    B.lightdir = find_light(B.self);

    B.threads = B.tuning && cfg_bool("threads", FALSE);
    if (B.tuning) {
        gpu_check_trial();
        B.gpu = cfg_bool("gpu", FALSE);
        for (int i = 1; i < argc; i++)
            if (g_str_equal(argv[i], "--no-gpu")) B.gpu = FALSE;
        graphics_environment(set_engine_env);
        if (mem_opt("no-jit")) set_engine_env("JSC_useJIT", "false");
        if (mem_opt("system-allocator")) {
            set_engine_env("Malloc", "1");
            set_engine_env("MALLOC_ARENA_MAX", "2");
        }
    }

    g_set_prgname("sparrow");   /* installed, the program file is sparrow-bin behind a launcher */
    GApplicationFlags flags = G_APPLICATION_HANDLES_COMMAND_LINE;
    if (g_getenv("SPARROW_NEW_INSTANCE")) flags |= G_APPLICATION_NON_UNIQUE;
    B.app = gtk_application_new(APP_ID, flags);
    g_signal_connect(B.app, "startup", G_CALLBACK(on_startup), NULL);
    g_signal_connect(B.app, "command-line", G_CALLBACK(on_command_line), NULL);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    g_unix_signal_add(SIGHUP, on_signal, NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);
    signal(SIGALRM, no_answer);
    alarm(g_getenv("SPARROW_ANSWER_WAIT") ? atoi(g_getenv("SPARROW_ANSWER_WAIT")) : 25);   /* on_startup() ends this */
    int rc = g_application_run(G_APPLICATION(B.app), argc, argv);
    alarm(0);                               /* set by on_signal */
    g_object_unref(B.app);
    gpu_trial_end();                        /* a normal exit is not a crash */
    start_note_remove(NULL);
    if (cfg_bool("clear-cache-on-quit", FALSE)) {
        g_usleep(700000);                   /* the engine's processes are closing */
        char *old = g_build_filename(B.cachedir, "WebKitCache", NULL);
        delete_tree(old);
        g_free(old);
    }
    if (B.after_quit != AFTER_EXIT) {
        /* Starting the program afresh closes the engine's processes. A reset is
         * carried out by that new program, before it opens any file. */
        char *again[] = { B.self, B.after_quit == AFTER_RESET ? "--reset-now"
                                 : B.after_quit == AFTER_RESTORE ? "--restore-now" : NULL, NULL };
        for (int i = 0; env_set[i]; i++) g_unsetenv(env_set[i]);
        execv(B.self, again);
        g_printerr("sparrow: could not restart\n");
        char *marker = g_build_filename(B.datadir, "reset-requested", NULL);
        g_unlink(marker);       /* never reset at some later start instead */
        g_free(marker);
    }
    return rc;
}
