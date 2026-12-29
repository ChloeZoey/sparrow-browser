/* Right-click menus: pages, links, tabs, the tab row, back/forward and the
 * address bar. Included by sparrow.c. */

static void copy_text(const char *s) {
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), s, -1);
}

/* ---------- inside the page ---------- */

/* The page menu belongs to the engine: Sparrow changes its items. */
typedef struct { void (*run)(const char *); char *arg; } PageAction;

static void page_action_run(GSimpleAction *a, GVariant *v, PageAction *p) { p->run(p->arg); }

static void page_action_free(gpointer p, GClosure *c) {
    g_free(((PageAction *)p)->arg);
    g_free(p);
}

static void page_item(WebKitContextMenu *menu, int pos, const char *label,
                      void (*run)(const char *), const char *arg) {
    static int n;
    char *name = g_strdup_printf("sparrow%d", n++);
    GSimpleAction *a = g_simple_action_new(name, NULL);
    PageAction *p = g_new0(PageAction, 1);
    p->run = run;
    p->arg = g_strdup(arg);
    g_signal_connect_data(a, "activate", G_CALLBACK(page_action_run), p, page_action_free, 0);
    webkit_context_menu_insert(menu,
        webkit_context_menu_item_new_from_gaction(G_ACTION(a), label, NULL), pos);
    g_object_unref(a);
    g_free(name);
}

static const char *current_uri(void) {
    Tab *t = current_tab();
    return t ? t->uri : "";
}

/* A new tab, not a window: the engine's "new window" items would make popups
 * tied to the page they came from. The tab loads when first shown, and the
 * address is checked then, like any other. */
static void act_open(const char *uri) {
    char *to = link_for(uri, current_uri());
    int at = gtk_notebook_get_current_page(GTK_NOTEBOOK(B.book)) + 1;
    Tab *t = tab_new_from(current_tab(), to, FALSE);
    gtk_notebook_reorder_child(GTK_NOTEBOOK(B.book), t->page, at);
    lookup_favicon(t);
    save_session();
    status("Opened in a new tab.", 3);
    g_free(to);
}

static void act_open_private(const char *uri) {
    char *to = link_for(uri, current_uri());
    tab_new_private(to, TRUE);
    g_free(to);
}

static void act_copy_link(const char *uri) {
    char *to = link_for(uri, current_uri());
    copy_text(to);
    g_free(to);
}

static void act_open_here(const char *uri) {
    Tab *t = current_tab();
    if (t) tab_go(t, uri);      /* an address on the danger list gets its warning */
}

static void act_save(const char *uri) {
    Tab *t = current_tab();
    if (t && t->view) g_object_unref(webkit_web_view_download_uri(t->view, uri));   /* asks first */
}

static void act_copy_plain(const char *uri) { copy_text(uri); }
static void act_play(const char *uri) { ask_play(uri); }
static void act_bookmark(const char *uri) {
    Tab *t = current_tab();
    toggle_bookmark(uri, t && g_str_equal(t->uri, uri) ? t->title : "");
}
static void act_unfavorite(const char *uri) { set_favorite(uri, FALSE); }
static void act_unbookmark_here(const char *uri) {
    toggle_bookmark(uri, "");           /* the start page is reloaded with it */
}
static void act_print(const char *unused) { print_page(); }
static void act_find(const char *unused) { find_show(); }

static void selection_read(GObject *o, GAsyncResult *r, gpointer d) {
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(o), r, NULL);
    char *s = v ? jsc_value_to_string(v) : NULL;
    if (s) g_strstrip(g_strdelimit(s, "\t\r\n", ' '));
    if (s && *s && B.win) {
        char *shorter = g_utf8_substring(s, 0, MIN(g_utf8_strlen(s, -1), 300));
        char *url = search_url(shorter);
        tab_new_from(tab_of_view(WEBKIT_WEB_VIEW(o)), url, TRUE);     /* private stays private */
        g_free(url);
        g_free(shorter);
    } else if (B.win) {
        status("The selected text could not be read (it may be inside a frame).", 6);
    }
    g_free(s);
    g_clear_object(&v);
}

static void act_click_through(const char *unused) {
    Tab *t = current_tab();
    if (t && t->view)
        webkit_web_view_evaluate_javascript(t->view, "globalThis.swClickThrough&&swClickThrough()",
            -1, WORLD, NULL, NULL, NULL, NULL);
}

static void act_search(const char *unused) {
    Tab *t = current_tab();
    if (t && t->view)           /* read in Sparrow's own world, out of the page's reach */
        webkit_web_view_evaluate_javascript(t->view, "String(window.getSelection())", -1,
            WORLD, NULL, NULL, selection_read, NULL);
}

/* Judged by the real host and path, not by text anywhere in the address. */
static gboolean video_page_address(const char *uri) {
    char *host = NULL, *path = NULL;
    if (uri && is_web(uri))
        g_uri_split(uri, G_URI_FLAGS_PARSE_RELAXED, NULL, NULL, &host, NULL, &path,
                    NULL, NULL, NULL);
    gboolean video = host && path &&
        ((is_youtube(host) && (g_str_equal(path, "/watch") || g_str_has_prefix(path, "/shorts/")))
         || (g_str_equal(host, "youtu.be") && strlen(path) > 1));
    g_free(host);
    g_free(path);
    return video;
}

static void tidy_separators(WebKitContextMenu *menu) {
    gboolean after_separator = TRUE;
    for (int i = 0; i < (int)webkit_context_menu_get_n_items(menu); i++) {
        WebKitContextMenuItem *it = webkit_context_menu_get_item_at_position(menu, i);
        gboolean sep = webkit_context_menu_item_is_separator(it);
        if (sep && (after_separator || i == (int)webkit_context_menu_get_n_items(menu) - 1)) {
            webkit_context_menu_remove(menu, it);
            i--;
        } else {
            after_separator = sep;
        }
    }
}

static gboolean on_context_menu(WebKitWebView *v, WebKitContextMenu *menu, GdkEvent *e,
                                WebKitHitTestResult *hit, Tab *t) {
    const char *link = webkit_hit_test_result_context_is_link(hit)
                       ? webkit_hit_test_result_get_link_uri(hit) : NULL;
    const char *image = webkit_hit_test_result_context_is_image(hit)
                        ? webkit_hit_test_result_get_image_uri(hit) : NULL;
    const char *media = webkit_hit_test_result_context_is_media(hit)
                        ? webkit_hit_test_result_get_media_uri(hit) : NULL;

    for (int i = (int)webkit_context_menu_get_n_items(menu) - 1; i >= 0; i--) {
        WebKitContextMenuItem *it = webkit_context_menu_get_item_at_position(menu, i);
        WebKitContextMenuAction does = webkit_context_menu_item_get_stock_action(it);
        /* what is there is the placeholder box, not the picture */
        if (t->held_here && (does == WEBKIT_CONTEXT_MENU_ACTION_COPY_IMAGE_TO_CLIPBOARD ||
                             does == WEBKIT_CONTEXT_MENU_ACTION_COPY_IMAGE_URL_TO_CLIPBOARD ||
                             does == WEBKIT_CONTEXT_MENU_ACTION_DOWNLOAD_IMAGE_TO_DISK)) {
            webkit_context_menu_remove(menu, it);
            continue;
        }
        switch (does) {
        case WEBKIT_CONTEXT_MENU_ACTION_COPY_LINK_TO_CLIPBOARD:
            webkit_context_menu_remove(menu, it);
            if (link) page_item(menu, i, "Copy link", act_copy_link, link);
            break;
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK:
            if (link && is_web(link)) {
                webkit_context_menu_remove(menu, it);
                page_item(menu, i, "Open link", act_open_here, link);
            }
            break;
        case WEBKIT_CONTEXT_MENU_ACTION_DOWNLOAD_LINK_TO_DISK:
            if (link && is_web(link)) {
                webkit_context_menu_remove(menu, it);
                page_item(menu, i, "Save link as...", act_save, link);
            }
            break;
        case WEBKIT_CONTEXT_MENU_ACTION_DOWNLOAD_IMAGE_TO_DISK:
            if (image && is_web(image)) {
                webkit_context_menu_remove(menu, it);
                page_item(menu, i, "Save image as...", act_save, image);
            }
            break;
        case WEBKIT_CONTEXT_MENU_ACTION_COPY_IMAGE_URL_TO_CLIPBOARD:
            if (image && is_web(image)) {
                webkit_context_menu_remove(menu, it);
                page_item(menu, i, "Copy image address", act_copy_plain, image);
            }
            break;
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_LINK_IN_NEW_WINDOW:
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_IMAGE_IN_NEW_WINDOW:
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_FRAME_IN_NEW_WINDOW:
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_VIDEO_IN_NEW_WINDOW:
        case WEBKIT_CONTEXT_MENU_ACTION_OPEN_AUDIO_IN_NEW_WINDOW:
        case WEBKIT_CONTEXT_MENU_ACTION_INSPECT_ELEMENT:
            webkit_context_menu_remove(menu, it);
            break;
        default:
            break;
        }
    }

    int top = 0;
    if (t->held_here)
        page_item(menu, top++, "Click without loading the image", act_click_through, "");
    t->held_here = FALSE;
    if (link && (is_web(link) || g_str_equal(link, "sparrow:home")))
        page_item(menu, top++, "Open link in new tab", act_open, link);
    if (link && is_web(link))
        page_item(menu, top++, "Open link in private tab", act_open_private, link);
    if (link && video_page_address(link))
        page_item(menu, top++, "Play link in mpv", act_play, link);
    if (link && g_str_equal(t->uri, "sparrow:home") && is_bookmarked(link)) {
        page_item(menu, top++, "Remove from favorites", act_unfavorite, link);
        page_item(menu, top++, "Remove bookmark", act_unbookmark_here, link);
    }
    if (image && is_web(image))
        page_item(menu, top++, "Open image in new tab", act_open, image);
    if (media && is_web(media))
        page_item(menu, top++, "Open video or audio in new tab", act_open, media);
    /* A player usually has no address of its own, so the page's is used. */
    if (is_web(t->uri) && (media || (!link && video_page_address(t->uri))))
        page_item(menu, top++, "Play this video in mpv", act_play, t->uri);
    gboolean editable = webkit_hit_test_result_context_is_editable(hit);
    gboolean selection = webkit_hit_test_result_context_is_selection(hit);
    if (selection && !editable)
        page_item(menu, top++, "Search the web for the selection", act_search, "");
    if (top && webkit_context_menu_get_n_items(menu) > (guint)top)
        webkit_context_menu_insert(menu, webkit_context_menu_item_new_separator(), top);

    if (!link && !image && !media && !editable && !selection) {
        webkit_context_menu_append(menu, webkit_context_menu_item_new_separator());
        if (is_web(t->uri)) {
            page_item(menu, -1, is_bookmarked(t->uri) ? "Remove bookmark" : "Bookmark this page",
                      act_bookmark, t->uri);
            page_item(menu, -1, "Copy page address", act_copy_link, t->uri);
        }
        page_item(menu, -1, "Find in page", act_find, "");
        page_item(menu, -1, "Print or save as PDF...", act_print, "");
    }
    tidy_separators(menu);
    return FALSE;               /* show it */
}

/* ---------- Sparrow's own pop-up menus ---------- */

static GtkWidget *popup_new(void) {
    GtkWidget *m = gtk_menu_new();
    gtk_menu_attach_to_widget(GTK_MENU(m), B.book, NULL);
    g_signal_connect(m, "selection-done", G_CALLBACK(gtk_widget_destroy), NULL);
    return m;
}

static GtkWidget *popup_item(GtkWidget *m, const char *label, gboolean enabled,
                             GCallback cb, gpointer data) {
    GtkWidget *it = gtk_menu_item_new_with_label(label);
    gtk_widget_set_sensitive(it, enabled);
    if (cb) g_signal_connect(it, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), it);
    return it;
}

static void popup_separator(GtkWidget *m) {
    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
}

static void popup_show(GtkWidget *m, GdkEventButton *e) {
    gtk_widget_show_all(m);
    gtk_menu_popup_at_pointer(GTK_MENU(m), (GdkEvent *)e);
}

/* For a long press, which has no click event: the menu opens beside the widget pressed
 * (above it in the bottom bar, below it at the top; GTK turns it round where needed). */
static void popup_show_at(GtkWidget *m, GtkWidget *w) {
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), w, GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

/* the event if there was one, else the widget */
static void popup_open(GtkWidget *m, GdkEventButton *e, GtkWidget *w) {
    if (e || !w) popup_show(m, e);
    else popup_show_at(m, w);
}

/* ---------- tabs ---------- */

enum { T_NEW, T_RELOAD, T_DUPLICATE, T_KEEP, T_MUTE, T_COPY, T_BOOKMARK, T_CLOSE,
       T_CLOSE_OTHERS, T_CLOSE_RIGHT, T_REOPEN };

static Tab *tab_of_page(gpointer page) {
    for (GList *l = B.tabs; l; l = l->next)
        if (((Tab *)l->data)->page == page) return l->data;
    return NULL;
}

static void show_tab(Tab *t) {
    gtk_notebook_set_current_page(GTK_NOTEBOOK(B.book),
                                  gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page));
}

static void new_tab_after(const char *uri, Tab *t) {
    int at = gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page) + 1;
    Tab *n = tab_new_from(t, uri, TRUE);
    gtk_notebook_reorder_child(GTK_NOTEBOOK(B.book), n->page, at);
    save_session();
}

/* Closes every other tab, or those after this one. Tabs with unsaved input still
 * ask first. */
static void close_many(Tab *keep, gboolean only_right) {
    int first = only_right ? gtk_notebook_page_num(GTK_NOTEBOOK(B.book), keep->page) + 1 : 0;
    GList *pages = NULL;
    for (int i = first; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(B.book)); i++) {
        GtkWidget *page = gtk_notebook_get_nth_page(GTK_NOTEBOOK(B.book), i);
        if (page != keep->page) pages = g_list_prepend(pages, g_object_ref(page));
    }
    show_tab(keep);
    for (GList *l = pages; l; l = l->next) {
        Tab *t = tab_of_page(l->data);
        if (t) tab_close(t, TRUE);
    }
    g_list_free_full(pages, g_object_unref);
}

static void on_tab_item(GtkMenuItem *item, gpointer d) {
    GtkWidget *menu = gtk_widget_get_parent(GTK_WIDGET(item));
    Tab *t = tab_of_page(g_object_get_data(G_OBJECT(menu), "page"));
    if (GPOINTER_TO_INT(d) == T_REOPEN) { reopen_tab(); return; }
    if (!t) return;                 /* it closed while the menu was open */
    switch (GPOINTER_TO_INT(d)) {
    case T_NEW: new_tab_after("sparrow:home", t); gtk_widget_grab_focus(B.url); break;
    case T_RELOAD:
        if (!t->view) show_tab(t);          /* showing it loads it */
        else {
            apply_site(t, t->uri);
            webkit_web_view_reload(t->view);
        }
        break;
    case T_DUPLICATE: new_tab_after(t->uri, t); break;
    case T_KEEP:
        t->keep = !t->keep;
        tab_icon(t);
        break;
    case T_MUTE:
        if (t->view)
            webkit_web_view_set_is_muted(t->view, !webkit_web_view_get_is_muted(t->view));
        break;
    case T_COPY: act_copy_link(t->uri); break;
    case T_BOOKMARK: toggle_bookmark(t->uri, t->title); break;
    case T_CLOSE: tab_close(t, TRUE); break;
    case T_CLOSE_OTHERS: close_many(t, FALSE); break;
    case T_CLOSE_RIGHT: close_many(t, TRUE); break;
    }
}

static void show_tab_menu(Tab *t, GdkEventButton *e, GtkWidget *near) {
    if (setup_active()) return;
    GtkWidget *m = popup_new();
    g_object_set_data_full(G_OBJECT(m), "page", g_object_ref(t->page), g_object_unref);
    int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(B.book));
    int at = gtk_notebook_page_num(GTK_NOTEBOOK(B.book), t->page);
    gboolean web = is_web(t->uri);
#define ITEM(label, on, what) \
    popup_item(m, label, on, G_CALLBACK(on_tab_item), GINT_TO_POINTER(what))
    ITEM("New tab", TRUE, T_NEW);
    ITEM("Reload tab", TRUE, T_RELOAD);
    ITEM("Duplicate tab", TRUE, T_DUPLICATE);
    GtkWidget *keep = gtk_check_menu_item_new_with_label("Never unload this tab");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(keep), t->keep);
    g_signal_connect(keep, "activate", G_CALLBACK(on_tab_item), GINT_TO_POINTER(T_KEEP));
    gtk_menu_shell_append(GTK_MENU_SHELL(m), keep);
    if (t->view && (webkit_web_view_is_playing_audio(t->view) ||
                    webkit_web_view_get_is_muted(t->view)))
        ITEM(webkit_web_view_get_is_muted(t->view) ? "Unmute tab" : "Mute tab", TRUE, T_MUTE);
    popup_separator(m);
    ITEM("Copy address", web, T_COPY);
    ITEM(web && is_bookmarked(t->uri) ? "Remove bookmark" : "Bookmark tab", web, T_BOOKMARK);
    popup_separator(m);
    ITEM("Close tab", TRUE, T_CLOSE);
    ITEM("Close other tabs", n > 1, T_CLOSE_OTHERS);
    ITEM("Close tabs to the right", at < n - 1, T_CLOSE_RIGHT);
    ITEM("Reopen closed tab", !g_queue_is_empty(&closed_tabs), T_REOPEN);
#undef ITEM
    popup_open(m, e, near);
}

static void on_strip_new(GtkMenuItem *i, gpointer d) {
    tab_new("sparrow:home", TRUE);
}

/* ---------- the new-tab button ---------- */

static void on_recent_item(GtkMenuItem *i, gpointer index) {
    char *uri = g_queue_pop_nth(&closed_tabs, GPOINTER_TO_INT(index));
    if (uri) tab_new(uri, TRUE);
    g_free(uri);
}

/* "https://www.example.org/a/b" -> "example.org/a/b", cut to a menu's width. */
static char *short_address(const char *uri) {
    const char *s = strstr(uri, "://");
    s = s ? s + 3 : uri;
    if (g_str_has_prefix(s, "www.")) s += 4;
    glong n = g_utf8_strlen(s, -1);
    if (n <= 56) return g_strdup(s);
    char *cut = g_utf8_substring(s, 0, 55);
    char *out = g_strconcat(cut, "\xe2\x80\xa6", NULL);
    g_free(cut);
    return out;
}

static void on_private_item(GtkMenuItem *i, gpointer d) {
    tab_new_private("sparrow:home", TRUE);
}

/* The tabs closed lately, and a private tab: a right click on the + button, or a long press
 * on the tabs button of the phone layout. */
static void closed_tabs_menu(GtkWidget *w, GdkEventButton *e) {
    if (setup_active()) return;
    GtkWidget *m = popup_new();
    popup_item(m, "New private tab", TRUE, G_CALLBACK(on_private_item), NULL);
    popup_separator(m);
    if (g_queue_is_empty(&closed_tabs)) {
        popup_item(m, "No recently closed tabs", FALSE, NULL, NULL);
    } else {
        int i = 0;
        for (GList *l = closed_tabs.head; l && i < 8; l = l->next, i++) {
            char *short_uri = short_address(l->data);
            char *label = i == 0 ? g_strdup_printf("Reopen closed tab: %s", short_uri)
                                 : g_strdup(short_uri);
            popup_item(m, label, TRUE, G_CALLBACK(on_recent_item), GINT_TO_POINTER(i));
            g_free(label);
            g_free(short_uri);
        }
    }
    popup_open(m, e, w);
}

static gboolean on_plus_click(GtkWidget *w, GdkEventButton *e, gpointer d) {
    if (e->button != 3 || setup_active()) return FALSE;
    closed_tabs_menu(w, e);
    return TRUE;
}

/* A right click on the empty part of the tab row. */
static gboolean on_strip_click(GtkWidget *w, GdkEventButton *e, gpointer d) {
    if (e->button != 3 || gtk_get_event_widget((GdkEvent *)e) != w || setup_active())
        return FALSE;
    GtkWidget *m = popup_new();
    popup_item(m, "New tab", TRUE, G_CALLBACK(on_strip_new), NULL);
    popup_item(m, "Reopen closed tab", !g_queue_is_empty(&closed_tabs),
               G_CALLBACK(on_tab_item), GINT_TO_POINTER(T_REOPEN));
    popup_show(m, e);
    return TRUE;
}

/* ---------- back and forward ---------- */

static void on_history_item(GtkMenuItem *i, gpointer view) {
    Tab *t = current_tab();
    if (t && t->view && t->view == view)
        webkit_web_view_go_to_back_forward_list_item(t->view,
            g_object_get_data(G_OBJECT(i), "entry"));
}

/* The pages behind or ahead: a right click on Back or Forward, or a long press on them. */
static gboolean history_menu(GtkWidget *w, GdkEventButton *e, gboolean forward) {
    Tab *t = current_tab();
    if (!t || !t->view || setup_active()) return FALSE;
    WebKitBackForwardList *list = webkit_web_view_get_back_forward_list(t->view);
    GList *items = forward ? webkit_back_forward_list_get_forward_list_with_limit(list, 12)
                           : webkit_back_forward_list_get_back_list_with_limit(list, 12);
    if (!items) return FALSE;
    GtkWidget *m = popup_new();
    for (GList *l = items; l; l = l->next) {
        const char *title = webkit_back_forward_list_item_get_title(l->data);
        const char *uri = webkit_back_forward_list_item_get_uri(l->data);
        char *label = g_utf8_substring(title && *title ? title : uri, 0,
            MIN(g_utf8_strlen(title && *title ? title : uri, -1), 60));
        GtkWidget *it = popup_item(m, label, TRUE, NULL, NULL);
        g_object_set_data_full(G_OBJECT(it), "entry", g_object_ref(l->data), g_object_unref);
        g_signal_connect(it, "activate", G_CALLBACK(on_history_item), t->view);
        g_free(label);
    }
    g_list_free(items);
    popup_open(m, e, w);
    return TRUE;
}

static gboolean on_history_click(GtkWidget *w, GdkEventButton *e, gpointer forward) {
    if (e->button != 3) return FALSE;
    return history_menu(w, e, forward != NULL);
}

/* ---------- address bar ---------- */

static void pasted_to_go(GtkClipboard *c, const char *text, gpointer d) {
    if (!text || !*text || !B.win) return;
    gtk_entry_set_text(GTK_ENTRY(B.url), text);
    g_signal_emit_by_name(B.url, "activate");
}

static void on_paste_go(GtkMenuItem *i, gpointer d) {
    gtk_clipboard_request_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), pasted_to_go, NULL);
}

static void on_url_menu(GtkEntry *entry, GtkWidget *menu, gpointer d) {
    if (!GTK_IS_MENU(menu)) return;
    GtkWidget *go = gtk_menu_item_new_with_label("Paste and go");
    gtk_widget_set_sensitive(go, gtk_clipboard_wait_is_text_available(
        gtk_clipboard_get(GDK_SELECTION_CLIPBOARD)));
    g_signal_connect(go, "activate", G_CALLBACK(on_paste_go), NULL);
    GtkWidget *sep = gtk_separator_menu_item_new();
    gtk_menu_shell_prepend(GTK_MENU_SHELL(menu), sep);
    gtk_menu_shell_prepend(GTK_MENU_SHELL(menu), go);
    gtk_widget_show(go);
    gtk_widget_show(sep);
}
