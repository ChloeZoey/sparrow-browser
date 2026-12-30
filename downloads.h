/* The download window: progress, speed, time left and control over each download,
 * after the old Internet Explorer "file flies from the globe to the folder"
 * dialog. Included by sparrow.c. */

enum { DL_ACTIVE, DL_DONE, DL_FAILED, DL_CANCELLED };

typedef struct {
    WebKitDownload *dl;             /* NULL once it has ended */
    char *name, *path, *host, *url, *error;
    guint64 received, total, mark;  /* mark: received at the last speed reading */
    double rate;                    /* bytes per second, smoothed */
    gint64 started, ended;
    int state;
    gboolean priv;                  /* from a private tab */
    GtkWidget *row, *art, *bar, *title, *time, *where, *speed;
    GtkWidget *open, *folder, *cancel, *retry, *remove;
} Dl;

static struct {
    GList *items;                   /* newest first */
    GtkWidget *win, *box, *empty, *summary, *close_when_done;
    GtkWidget *button;              /* in the toolbar, shown after the first download */
    guint ticker;
    int frame;
} DM;

static char *dl_shorten(const char *path) {
    char *home = g_strconcat(g_get_home_dir(), "/", NULL);
    char *s = g_str_has_prefix(path, home) ? g_strconcat("~/", path + strlen(home), NULL)
                                           : g_strdup(path);
    g_free(home);
    return s;
}

static char *dl_duration(double secs) {
    long s = (long)(secs + 0.5);
    if (s < 1) return g_strdup("less than a second");
    if (s < 60) return g_strdup_printf("%ld sec", s);
    if (s < 3600) return g_strdup_printf("%ld min %ld sec", s / 60, s % 60);
    return g_strdup_printf("%ld hr %ld min", s / 3600, s % 3600 / 60);
}

static char *dl_size(guint64 n) { return g_format_size(n); }

/* ---------- the picture: a file flying from the globe to the folder ---------- */

static void draw_globe(cairo_t *cr, double cx, double cy, double r) {
    cairo_save(cr);
    cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
    cairo_clip_preserve(cr);
    cairo_pattern_t *g = cairo_pattern_create_radial(cx - r * .35, cy - r * .4, r * .1, cx, cy, r);
    cairo_pattern_add_color_stop_rgb(g, 0, .55, .78, 1);
    cairo_pattern_add_color_stop_rgb(g, 1, .08, .27, .70);
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgb(cr, .25, .65, .30);                /* a few lands */
    cairo_arc(cr, cx - r * .25, cy - r * .2, r * .38, 0, 2 * G_PI);
    cairo_arc(cr, cx + r * .35, cy + r * .30, r * .30, 0, 2 * G_PI);
    cairo_arc(cr, cx + r * .2, cy - r * .55, r * .2, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, .45);                /* meridians and parallels */
    cairo_set_line_width(cr, .8);
    for (int i = -1; i <= 1; i++) {
        cairo_new_path(cr);
        cairo_arc(cr, cx, cy + i * r * .5, r * 1.02, 0, 2 * G_PI);
        cairo_save(cr);
        cairo_translate(cr, cx, cy);
        cairo_scale(cr, 1, .22);
        cairo_translate(cr, -cx, -cy);
        cairo_new_path(cr);
        cairo_arc(cr, cx, cy + i * r * 1.9, r * 1.02, 0, 2 * G_PI);
        cairo_restore(cr);
        cairo_stroke(cr);
    }
    for (int i = 0; i < 3; i++) {
        cairo_save(cr);
        cairo_translate(cr, cx, cy);
        cairo_scale(cr, (i + 1) * .27, 1);
        cairo_new_path(cr);
        cairo_arc(cr, 0, 0, r, 0, 2 * G_PI);
        cairo_restore(cr);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
    cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, .05, .15, .45);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);
}

static void draw_folder(cairo_t *cr, double x, double y, double w, double h, gboolean open) {
    cairo_set_line_width(cr, 1);
    cairo_set_source_rgb(cr, .80, .62, .12);                /* back and tab */
    cairo_move_to(cr, x, y + h);
    cairo_line_to(cr, x, y + 4);
    cairo_line_to(cr, x + w * .38, y + 4);
    cairo_line_to(cr, x + w * .46, y);
    cairo_line_to(cr, x + w, y);
    cairo_line_to(cr, x + w, y + h);
    cairo_close_path(cr);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, .45, .32, .05);
    cairo_stroke(cr);
}

static void draw_folder_front(cairo_t *cr, double x, double y, double w, double h, gboolean open) {
    double lean = open ? 7 : 0;
    cairo_pattern_t *g = cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgb(g, 0, 1, .90, .45);
    cairo_pattern_add_color_stop_rgb(g, 1, .95, .72, .15);
    cairo_move_to(cr, x + lean, y + 12);
    cairo_line_to(cr, x + w + lean * .3, y + 12);
    cairo_line_to(cr, x + w, y + h);
    cairo_line_to(cr, x, y + h);
    cairo_close_path(cr);
    cairo_set_source(cr, g);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, .45, .32, .05);
    cairo_stroke(cr);
    cairo_pattern_destroy(g);
}

static void draw_sheet(cairo_t *cr, double x, double y, double w, double h, double turn) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_rotate(cr, turn);
    cairo_move_to(cr, -w / 2, -h / 2);
    cairo_line_to(cr, w / 2 - 5, -h / 2);
    cairo_line_to(cr, w / 2, -h / 2 + 5);
    cairo_line_to(cr, w / 2, h / 2);
    cairo_line_to(cr, -w / 2, h / 2);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, .35, .35, .4);
    cairo_set_line_width(cr, .9);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, .4, .45, .6, .8);
    for (int i = 0; i < 3; i++) {
        cairo_move_to(cr, -w / 2 + 3, -h / 2 + 8 + i * 5);
        cairo_line_to(cr, w / 2 - 4 - (i == 2 ? 5 : 0), -h / 2 + 8 + i * 5);
    }
    cairo_stroke(cr);
    cairo_restore(cr);
}

static gboolean on_dl_art(GtkWidget *w, cairo_t *cr, gpointer data) {
    Dl *d = data;
    int width = gtk_widget_get_allocated_width(w), height = gtk_widget_get_allocated_height(w);
    double gx = 44, gy = height / 2.0 + 6, fx = width - 76, fy = height / 2.0 - 8;
    gboolean active = d->state == DL_ACTIVE;
    draw_globe(cr, gx, gy, 26);
    draw_folder(cr, fx, fy, 52, 40, active);

    /* One Sparrow carries each page from the globe to the folder and flies back for
     * the next: out for half the round, a moment over the folder, then home. */
    double u = fmod(DM.frame / 44.0, 1.0);
    double sx = gx + 28, sy = gy - 12, ex = fx + 14, ey = fy - 20;
    double bx = 0, by = 0, tilt = 0, flap = sin(DM.frame * 1.15);
    gboolean left = FALSE, carrying = FALSE;
    if (u < .5) {                                           /* out, with the page */
        double t = u / .5;
        bx = sx + (ex - sx) * t;
        by = sy + (ey - sy) * t - sin(t * G_PI) * 12;
        tilt = atan2((ey - sy) - cos(t * G_PI) * G_PI * 12, ex - sx) * .55;
        carrying = TRUE;
    } else if (u < .62) {                                   /* over the folder: let go */
        bx = ex;
        by = ey + sin((u - .5) * 40) * 2;
        flap = sin(DM.frame * 1.8);
    } else {                                                /* back to the globe */
        double t = (u - .62) / .38;
        bx = ex + (sx - ex) * t;
        by = ey + (sy - ey) * t - sin(t * G_PI) * 12;
        tilt = -atan2((sy - ey) + cos(t * G_PI) * G_PI * 12, ex - sx) * .55;
        left = TRUE;
    }
    if (active) {
        draw_sheet(cr, fx + 22, fy + 10, 22, 26, -.1);      /* what is already in the folder */
        if (u >= .5 && u < .62) {                           /* the page falls in */
            double k = (u - .5) / .12;
            draw_sheet(cr, ex + 4 + k * 6, ey + 14 + k * 26, 18, 22, k * .5);
        }
    } else if (d->state == DL_DONE) {
        draw_sheet(cr, fx + 24, fy + 8, 22, 28, -.08);
    }
    draw_folder_front(cr, fx, fy, 52, 40, active);
    if (active) {
        if (carrying) {                                     /* the page hangs from the beak */
            double dir = 1, size = 40;
            double px = bx + dir * size * .50, py = by + size * .02 + 10;
            draw_sheet(cr, px, py, 15, 19, .25 + sin(DM.frame * .5) * .08);
        }
        draw_sparrow(cr, bx, by, 38, flap, left, tilt);
    } else if (d->state == DL_DONE) {                       /* it has landed on the folder */
        draw_sparrow(cr, fx + 28, fy - 12, 34, -.25, FALSE, -.05);
    } else {
        draw_sparrow(cr, gx + 34, gy - 36, 30, -.25, TRUE, 0);
        cairo_set_source_rgb(cr, .8, .1, .1);               /* a red cross on the way */
        cairo_set_line_width(cr, 4);
        double mx = (gx + fx) / 2 + 20, my = height / 2.0;
        cairo_move_to(cr, mx - 12, my - 12);
        cairo_line_to(cr, mx + 12, my + 12);
        cairo_move_to(cr, mx + 12, my - 12);
        cairo_line_to(cr, mx - 12, my + 12);
        cairo_stroke(cr);
    }
    return FALSE;
}

/* ---------- the numbers ---------- */

static gboolean dm_runs_programs(Dl *d) { return runs_programs(d->name); }

static void dm_describe(Dl *d) {
    /* sent compressed, the size told is smaller than the file: then it is not known */
    guint64 total = d->total >= d->received ? d->total : 0;
    char *got = dl_size(d->received), *all = total ? dl_size(total) : NULL;
    char *a, *b, *c;
    double secs = d->state == DL_ACTIVE ? (g_get_monotonic_time() - d->started) / 1e6
                                        : (d->ended - d->started) / 1e6;
    char *shown = dl_shorten(d->path);
    char *safe = g_markup_escape_text(d->name, -1), *site = g_markup_escape_text(d->host, -1);
    char *what = NULL;
    switch (d->state) {
    case DL_ACTIVE: what = g_strdup_printf("<b>Saving:</b>\n%s\n<small>from %s</small>", safe, site); break;
    case DL_DONE: what = g_strdup_printf("<b>Download complete</b>\n%s\n<small>from %s</small>", safe, site); break;
    case DL_FAILED: what = g_strdup_printf("<b>Download failed</b>\n%s\n<small>from %s</small>", safe, site); break;
    default: what = g_strdup_printf("<b>Download cancelled</b>\n%s\n<small>from %s</small>", safe, site);
    }
    gtk_label_set_markup(GTK_LABEL(d->title), what);
    g_free(what);

    if (d->state == DL_ACTIVE) {
        if (total && d->rate > 1) {
            char *left = dl_duration((total - d->received) / d->rate);
            a = g_strdup_printf("Estimated time left:  %s  (%s of %s copied)", left, got, all);
            g_free(left);
        } else if (total) {
            a = g_strdup_printf("Estimated time left:  working it out...  (%s of %s copied)", got, all);
        } else {
            a = g_strdup_printf("%s copied (the size is not known)", got);
        }
        char *rate = dl_size((guint64)d->rate);
        b = g_strdup_printf("Transfer rate:  %s/sec", rate);
        g_free(rate);
    } else if (d->state == DL_DONE) {
        char *took = dl_duration(secs);
        a = g_strdup_printf("Saved %s in %s", got, took);
        char *avg = dl_size(secs > 0.5 ? (guint64)(d->received / secs) : d->received);
        b = g_strdup_printf("Average rate:  %s/sec", avg);
        g_free(took);
        g_free(avg);
    } else {
        a = g_strdup_printf("%s received before it stopped", got);
        b = g_strdup(d->error ? d->error : "");
    }
    c = g_strdup_printf("Download to:  %s", shown);
    gtk_label_set_text(GTK_LABEL(d->time), a);
    gtk_label_set_text(GTK_LABEL(d->speed), b);
    gtk_label_set_text(GTK_LABEL(d->where), c);
    g_free(a); g_free(b); g_free(c); g_free(got); g_free(all); g_free(shown); g_free(safe); g_free(site);

    gboolean active = d->state == DL_ACTIVE;
    gtk_widget_set_visible(d->art, active || d->state == DL_FAILED);   /* compact once done */
    gtk_widget_set_visible(d->bar, active);
    gtk_widget_set_visible(d->speed, *gtk_label_get_text(GTK_LABEL(d->speed)));
    gtk_widget_set_visible(d->cancel, active);
    gtk_widget_set_visible(d->open, d->state == DL_DONE);
    gtk_widget_set_sensitive(d->open, d->state == DL_DONE && !dm_runs_programs(d));
    gtk_widget_set_tooltip_text(d->open, dm_runs_programs(d)
        ? "This kind of file can run programs, so Sparrow does not open it for you."
        : "Open the file with the program your computer uses for it");
    gtk_widget_set_visible(d->folder, d->state != DL_ACTIVE);
    gtk_widget_set_visible(d->retry, (d->state == DL_FAILED || d->state == DL_CANCELLED) &&
                                     is_web(d->url));       /* a page's own blob: cannot be asked again */
    gtk_widget_set_visible(d->remove, !active);
    gtk_widget_queue_draw(d->art);
    if (active) {
        if (total) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(d->bar),
                       (double)d->received / total);
        else gtk_progress_bar_pulse(GTK_PROGRESS_BAR(d->bar));
    }
}

static int dm_active_count(void) {
    int n = 0;
    for (GList *l = DM.items; l; l = l->next) n += ((Dl *)l->data)->state == DL_ACTIVE;
    return n;
}

static void dm_summary(void) {
    int n = dm_active_count(), total = g_list_length(DM.items);
    Dl *first = NULL;
    double rate = 0;
    guint64 got = 0, all = 0;
    for (GList *l = DM.items; l; l = l->next) {
        Dl *d = l->data;
        if (d->state != DL_ACTIVE) continue;
        if (!first) first = d;
        rate += d->rate;
        got += d->received;
        all += d->total;
    }
    char *title, *line, *tip;
    if (n && first) {
        int pct = all ? (int)MIN(100.0, got * 100.0 / all) : 0;
        char *r = dl_size((guint64)rate);
        if (n == 1 && all) title = g_strdup_printf("%d%% of %s Completed", pct, first->name);
        else title = g_strdup_printf("%d download%s running", n, n == 1 ? "" : "s");
        line = g_strdup_printf("%d active, %d finished or stopped. Together %s/sec.", n, total - n, r);
        char *part = all ? g_strdup_printf(", %d%%", pct) : g_strdup("");
        tip = g_strdup_printf("%d download%s%s - %s/sec. Click to see them.", n, n == 1 ? "" : "s",
                              part, r);
        g_free(part);
        g_free(r);
    } else {
        title = g_strdup("Downloads");
        line = total ? g_strdup_printf("%d finished or stopped.", total) : g_strdup("");
        tip = g_strdup("Downloads");
    }
    if (DM.win) {
        gtk_window_set_title(GTK_WINDOW(DM.win), title);
        gtk_label_set_text(GTK_LABEL(DM.summary), line);
        gtk_widget_set_visible(DM.empty, total == 0);
    }
    if (DM.button) {
        gtk_widget_set_tooltip_text(DM.button, tip);
        gtk_widget_set_visible(DM.button, total > 0);
    }
    g_free(title); g_free(line); g_free(tip);
}

/* One tick every 100 ms while something downloads: animation, and each second the speed. */
static gboolean dm_tick(gpointer unused) {
    DM.frame++;
    gboolean second = DM.frame % 10 == 0;
    for (GList *l = DM.items; l; l = l->next) {
        Dl *d = l->data;
        if (d->state != DL_ACTIVE) continue;
        if (second) {
            double now = (d->received - d->mark);
            d->rate = d->rate > 0 ? d->rate * .6 + now * .4 : now;
            d->mark = d->received;
            if (d->dl && !d->total) {
                WebKitURIResponse *res = webkit_download_get_response(d->dl);
                if (res) d->total = webkit_uri_response_get_content_length(res);
                if (d->received > d->total) d->total = 0;
            }
        }
        if (DM.win && gtk_widget_get_visible(DM.win)) {
            if (second || !d->total) dm_describe(d);
            gtk_widget_queue_draw(d->art);
            if (d->total && !second)
                gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(d->bar),
                                              MIN(1.0, (double)d->received / d->total));
        }
    }
    if (second) dm_summary();
    if (!dm_active_count()) {
        DM.ticker = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void dm_wake(void) {
    if (!DM.ticker && dm_active_count()) DM.ticker = g_timeout_add(100, dm_tick, NULL);
}

/* ---------- buttons ---------- */

static void dm_forget(Dl *d) {
    DM.items = g_list_remove(DM.items, d);
    if (d->row) gtk_widget_destroy(d->row);
    g_free(d->name); g_free(d->path); g_free(d->host); g_free(d->url); g_free(d->error);
    g_free(d);
    dm_summary();
}

static Dl *dm_of(GtkWidget *button) { return g_object_get_data(G_OBJECT(button), "dl"); }

static void on_dl_cancel(GtkButton *b, gpointer x) {
    Dl *d = dm_of(GTK_WIDGET(b));
    if (d->dl) download_cancel(d->dl);
}

static void on_dl_open(GtkButton *b, gpointer x) {
    Dl *d = dm_of(GTK_WIDGET(b));
    if (dm_runs_programs(d)) return;
    char *uri = g_filename_to_uri(d->path, NULL, NULL);
    GError *e = NULL;
    if (!g_file_test(d->path, G_FILE_TEST_EXISTS))
        status("That file is no longer there.", 6);
    else if (!g_app_info_launch_default_for_uri(uri, NULL, &e))
        status("No program on this computer is set up to open that kind of file.", 8);
    g_clear_error(&e);
    g_free(uri);
}

static void on_dl_folder(GtkButton *b, gpointer x) {
    Dl *d = dm_of(GTK_WIDGET(b));
    char *dir = g_path_get_dirname(d->path), *uri = g_filename_to_uri(dir, NULL, NULL);
    if (!gtk_show_uri_on_window(NULL, uri, GDK_CURRENT_TIME, NULL))
        status("No file manager on this computer is set up to open folders.", 8);
    g_free(uri);
    g_free(dir);
}

static void on_dl_retry(GtkButton *b, gpointer x) {
    Dl *d = dm_of(GTK_WIDGET(b));
    Tab *t = current_tab();
    char *url = g_strdup(d->url);
    if (t && t->view && url && is_web(url)) {
        gboolean priv = d->priv;
        dm_forget(d);
        /* with the cookies it was asked for with: private and normal tabs do not mix */
        for (GList *l = B.tabs; t->priv != priv && l; l = l->next)
            if (((Tab *)l->data)->view && ((Tab *)l->data)->priv == priv) t = l->data;
        if (t->priv != priv) {
            g_object_unref(webkit_web_context_download_uri(priv ? private_context() : B.ctx, url));
        } else {
            t->no_downloads = FALSE;        /* the user asks, not the page */
            g_object_unref(webkit_web_view_download_uri(t->view, url)); /* asks again, as any download */
        }
    }
    g_free(url);
}

static void on_dl_remove(GtkButton *b, gpointer x) { dm_forget(dm_of(GTK_WIDGET(b))); }

static void on_dl_clear(GtkButton *b, gpointer x) {
    GList *copy = g_list_copy(DM.items);
    for (GList *k = copy; k; k = k->next)
        if (((Dl *)k->data)->state != DL_ACTIVE) dm_forget(k->data);
    g_list_free(copy);
}

static void on_dl_close_check(GtkToggleButton *t, gpointer x) {
    g_key_file_set_boolean(B.cfg, "browser", "downloads-close-when-done",
                           gtk_toggle_button_get_active(t));
    save_config();
}

/* ---------- the window ---------- */

static gboolean on_dm_delete(GtkWidget *w, GdkEvent *e, gpointer d) {
    gtk_widget_hide(w);             /* the rows stay for next time */
    return TRUE;
}

static gboolean on_dm_key(GtkWidget *w, GdkEventKey *e, gpointer d) {
    if (e->keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_hide(w);
    return TRUE;
}

static void dm_build(void) {
    DM.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(DM.win), "Downloads");
    gtk_window_set_transient_for(GTK_WINDOW(DM.win), GTK_WINDOW(B.win));
    fit_window(GTK_WINDOW(DM.win), 470, 440);
    g_signal_connect(DM.win, "delete-event", G_CALLBACK(on_dm_delete), NULL);
    g_signal_connect(DM.win, "key-press-event", G_CALLBACK(on_dm_key), NULL);
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(outer), 10);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *logo = gtk_image_new_from_icon_name(APP_ID, GTK_ICON_SIZE_DIALOG);
    gtk_box_pack_start(GTK_BOX(head), logo, FALSE, FALSE, 0);
    GtkWidget *hl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hl), "<big><b>Sparrow downloads</b></big>\n"
                                        "<small>Fetched by hand, one page at a time.</small>");
    gtk_label_set_xalign(GTK_LABEL(hl), 0);
    gtk_box_pack_start(GTK_BOX(head), hl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), head, FALSE, FALSE, 0);
    DM.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    DM.empty = gtk_label_new("No downloads in the list. Files you save will appear here.");
    gtk_label_set_line_wrap(GTK_LABEL(DM.empty), TRUE);
    gtk_box_pack_start(GTK_BOX(DM.box), DM.empty, FALSE, FALSE, 20);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), DM.box);
    gtk_box_pack_start(GTK_BOX(outer), scroll, TRUE, TRUE, 0);
    DM.summary = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(DM.summary), 0);
    gtk_box_pack_start(GTK_BOX(outer), DM.summary, FALSE, FALSE, 0);
    DM.close_when_done = gtk_check_button_new_with_label("Close this window when downloads finish");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(DM.close_when_done),
                                 cfg_bool("downloads-close-when-done", TRUE));
    g_signal_connect(DM.close_when_done, "toggled", G_CALLBACK(on_dl_close_check), NULL);
    GtkWidget *foot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(foot), DM.close_when_done, TRUE, TRUE, 0);
    GtkWidget *clear = gtk_button_new_with_label("Clear finished");
    g_signal_connect(clear, "clicked", G_CALLBACK(on_dl_clear), NULL);
    gtk_box_pack_end(GTK_BOX(foot), clear, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), foot, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(DM.win), outer);
    fit_to_screen(outer);
    gtk_widget_show_all(outer);
}

static void dm_show(void) {
    if (!B.win) return;
    if (!DM.win) dm_build();
    for (GList *l = DM.items; l; l = l->next) dm_describe(l->data);
    dm_summary();
    gtk_window_present(GTK_WINDOW(DM.win));
}

static GtkWidget *dl_button(Dl *d, const char *label, GCallback cb) {
    GtkWidget *b = gtk_button_new_with_label(label);
    g_object_set_data(G_OBJECT(b), "dl", d);
    g_signal_connect(b, "clicked", cb, NULL);
    gtk_widget_set_no_show_all(b, TRUE);
    return b;
}

static void dm_make_row(Dl *d) {
    GtkWidget *frame = gtk_frame_new(NULL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_container_set_border_width(GTK_CONTAINER(box), 8);
    d->art = gtk_drawing_area_new();
    gtk_widget_set_size_request(d->art, C.on ? 240 : 380, 104);    /* drawn to fit; narrower on phones */
    g_signal_connect(d->art, "draw", G_CALLBACK(on_dl_art), d);
    d->title = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(d->title), 0);
    gtk_label_set_ellipsize(GTK_LABEL(d->title), PANGO_ELLIPSIZE_MIDDLE);
    d->bar = gtk_progress_bar_new();
    gtk_widget_set_no_show_all(d->bar, TRUE);
    d->time = gtk_label_new("");
    d->speed = gtk_label_new("");
    d->where = gtk_label_new("");
    GtkWidget *lines[] = { d->time, d->where, d->speed };
    for (int i = 0; i < 3; i++) {
        gtk_label_set_xalign(GTK_LABEL(lines[i]), 0);
        gtk_label_set_ellipsize(GTK_LABEL(lines[i]), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_selectable(GTK_LABEL(lines[i]), FALSE);
    }
    gtk_widget_set_no_show_all(d->speed, TRUE);
    GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    d->open = dl_button(d, "Open", G_CALLBACK(on_dl_open));
    d->folder = dl_button(d, "Open folder", G_CALLBACK(on_dl_folder));
    d->cancel = dl_button(d, "Cancel", G_CALLBACK(on_dl_cancel));
    d->retry = dl_button(d, "Try again", G_CALLBACK(on_dl_retry));
    d->remove = dl_button(d, "Remove from list", G_CALLBACK(on_dl_remove));
    gtk_box_pack_start(GTK_BOX(buttons), d->open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), d->folder, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), d->retry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(buttons), d->cancel, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(buttons), d->remove, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->art, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->time, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->where, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), d->speed, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), buttons, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(frame), box);
    d->row = frame;
    fit_to_screen(frame);
    gtk_widget_show_all(frame);
    gtk_box_pack_start(GTK_BOX(DM.box), frame, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(DM.box), frame, 0);          /* newest on top */
}

/* ---------- called from the download code ---------- */

static void on_dl_data(WebKitDownload *dl, guint64 n, gpointer data) {
    Dl *d = data;
    d->received += n;
    /* sent compressed: the stated size is not that of the file, so it is not known */
    if (d->received > d->total) d->total = 0;
}

static void dm_add(WebKitDownload *dl, const char *path, const char *name) {
    Dl *d = g_new0(Dl, 1);
    d->dl = g_object_ref(dl);
    d->path = g_strdup(path);
    d->name = g_utf8_make_valid(name, -1);
    const char *asked = webkit_uri_request_get_uri(webkit_download_get_request(dl));
    char *host = host_of(asked);
    d->host = g_strdup(host && *host ? host : "this page");
    d->url = g_strdup(asked);
    g_free(host);
    d->priv = g_object_get_data(G_OBJECT(dl), "private") != NULL;
    d->started = g_get_monotonic_time();
    d->state = DL_ACTIVE;
    g_object_set_data(G_OBJECT(dl), "dm", d);
    g_signal_connect(dl, "received-data", G_CALLBACK(on_dl_data), d);
    if (!DM.win && B.win) dm_build();
    DM.items = g_list_prepend(DM.items, d);
    if (DM.win) dm_make_row(d);
    dm_describe(d);
    dm_wake();
    dm_summary();
    dm_show();                      /* like the old dialog, it appears when a download starts */
}

/* A session of days: the oldest finished ones leave the list (not the disk), as every row
 * takes memory and time. */
static void dm_trim(void) {
    int left = 40;
    for (GList *l = DM.items, *next; l; l = next) {
        next = l->next;
        if (((Dl *)l->data)->state != DL_ACTIVE && --left < 0) dm_forget(l->data);
    }
}

static gboolean dm_hide_later(gpointer unused) {
    if (DM.win && !dm_active_count()) gtk_widget_hide(DM.win);
    return G_SOURCE_REMOVE;
}

static void dm_ended(WebKitDownload *dl, int state, const char *error) {
    Dl *d = g_object_get_data(G_OBJECT(dl), "dm");
    if (!d || d->state != DL_ACTIVE) return;
    g_signal_handlers_disconnect_by_data(dl, d);
    WebKitURIResponse *res = webkit_download_get_response(dl);
    if (res && !d->total) d->total = webkit_uri_response_get_content_length(res);
    g_object_set_data(G_OBJECT(dl), "dm", NULL);
    g_clear_object(&d->dl);
    d->state = state;
    d->ended = g_get_monotonic_time();
    if (state == DL_DONE) d->total = d->received;
    g_free(d->error);
    d->error = error ? g_strdup(error) : NULL;
    dm_describe(d);
    dm_trim();
    dm_summary();
    if (!dm_active_count() && DM.win && gtk_widget_get_visible(DM.win) &&
        gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(DM.close_when_done)) && state == DL_DONE) {
        /* let the finished picture be seen for a moment */
        g_timeout_add_seconds(2, dm_hide_later, NULL);
    }
}

static void dm_failed(WebKitDownload *dl, GError *e) {
    gboolean by_user = g_error_matches(e, WEBKIT_DOWNLOAD_ERROR,
                                       WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER);
    dm_ended(dl, by_user ? DL_CANCELLED : DL_FAILED, by_user ? NULL : e->message);
}

static void dm_finished(WebKitDownload *dl) {
    dm_ended(dl, DL_DONE, NULL);      /* ignored if "failed" came first */
}

static void on_dl_button_click(GtkButton *b, gpointer d) { dm_show(); }
