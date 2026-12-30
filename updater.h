/* Keeping the block lists up to date on its own: when the browser is idle, or once a
 * day at a time the user chose. Checked once a minute while Sparrow runs; costs
 * nothing otherwise. Included by sparrow.c.
 *
 * Environment variables for testing: SPARROW_IDLE_SECONDS, SPARROW_CHECK_SECONDS,
 * SPARROW_UPDATE_AGE (seconds), SPARROW_RETRY_SECONDS, SPARROW_FREE_MB. */

static gint64 last_input_us;            /* monotonic time of the last key, click, scroll or move */
static int pointer_x = -1, pointer_y = -1;

static void note_input(void) { last_input_us = g_get_monotonic_time(); }

static long env_seconds(const char *name, long def) {
    const char *v = g_getenv(name);
    return v && atol(v) > 0 ? atol(v) : def;
}

static gint64 state_time(const char *key) {
    char *p;
    GKeyFile *k = state_file(&p);
    gint64 t = g_key_file_get_int64(k, "setup", key, NULL);
    g_key_file_free(k);
    g_free(p);
    return t;
}

static void state_set_time(const char *key, gint64 t) {
    char *p;
    GKeyFile *k = state_file(&p);
    g_key_file_set_int64(k, "setup", key, t);
    g_key_file_save_to_file(k, p, NULL);
    g_key_file_free(k);
    g_free(p);
}

/* When the lists were last made. Lists from before this was recorded count by the
 * age of their folder; the ones shipped with Sparrow count as never. */
static gint64 lists_updated_at(void) {
    gint64 t = state_time("lists-updated");
    if (!t) {
        char *dir = g_build_filename(B.datadir, "filters", NULL);
        GStatBuf st;
        if (g_stat(dir, &st) == 0) t = st.st_mtime;
        g_free(dir);
    }
    /* a time to come was written while the clock was wrong: it would put off every update */
    return t < 0 || t > g_get_real_time() / G_USEC_PER_SEC + 86400 ? 0 : t;
}

static int update_days(void) {
    int d = g_key_file_has_key(B.cfg, "browser", "list-update-days", NULL)
          ? g_key_file_get_integer(B.cfg, "browser", "list-update-days", NULL)
          : cfg_bool("low-bandwidth", FALSE) ? 14 : 3;      /* fewer downloads on a slow line */
    return CLAMP(d, 1, 60);
}

static void update_time_of_day(int *h, int *m) {
    *h = CLAMP(g_key_file_has_key(B.cfg, "browser", "list-update-hour", NULL)
               ? g_key_file_get_integer(B.cfg, "browser", "list-update-hour", NULL) : 3, 0, 23);
    *m = CLAMP(g_key_file_get_integer(B.cfg, "browser", "list-update-minute", NULL), 0, 59);
}

/* The latest moment at or before now that was the chosen time of day. */
static gint64 scheduled_before_now(void) {
    int h, m;
    update_time_of_day(&h, &m);
    GDateTime *now = g_date_time_new_now_local();
    GDateTime *today = g_date_time_new_local(g_date_time_get_year(now), g_date_time_get_month(now),
        g_date_time_get_day_of_month(now), h, m, 0);
    gint64 t = g_date_time_to_unix(today);
    if (t > g_date_time_to_unix(now)) t -= 86400;
    g_date_time_unref(today);
    g_date_time_unref(now);
    return t;
}

static gboolean browser_idle(void) {
    gint64 quiet = (g_get_monotonic_time() - last_input_us) / G_USEC_PER_SEC;
    if (quiet < env_seconds("SPARROW_IDLE_SECONDS", 300)) return FALSE;
    if (B.downloads || players_running) return FALSE;
    for (GList *l = B.tabs; l; l = l->next) {
        Tab *t = l->data;
        if (t->view && webkit_web_view_is_playing_audio(t->view)) return FALSE;
    }
    return TRUE;
}

static gboolean lists_due(gint64 now) {
    gint64 last = lists_updated_at(), tried = state_time("lists-tried");
    if (last > now + 86400) last = 0;           /* the clock was wrong then: these say nothing */
    if (tried > now + 86400) tried = 0;
    if (tried && now - tried < env_seconds("SPARROW_RETRY_SECONDS", 3600)) return FALSE;
    char *mode = cfg_str("list-update", "idle");
    gboolean due = FALSE;
    if (g_str_equal(mode, "idle")) due = now - last >= env_seconds("SPARROW_UPDATE_AGE", update_days() * 86400L);
    else if (g_str_equal(mode, "time")) due = last < scheduled_before_now();
    g_free(mode);
    return due;
}

static gboolean list_schedule_tick(gpointer d) {
    if (!B.win) return G_SOURCE_CONTINUE;
    GdkDisplay *display = gdk_display_get_default();
    GdkDevice *pointer = display ? gdk_seat_get_pointer(gdk_display_get_default_seat(display)) : NULL;
    int x, y;
    if (pointer) {                       /* moving the pointer is being at the computer */
        gdk_device_get_position(pointer, NULL, &x, &y);
        if (x != pointer_x || y != pointer_y) {
            if (pointer_x >= 0) note_input();
            pointer_x = x;
            pointer_y = y;
        }
    }
    char *mode = cfg_str("list-update", "idle");
    gboolean automatic = !g_str_equal(mode, "off");
    gboolean timed = g_str_equal(mode, "time");
    g_free(mode);
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    /* The lists of dangerous sites are small and go stale within days, so they follow
     * their own, shorter clock (a day; a week on a slow connection). Checked hourly:
     * it only downloads when the files are older than that or missing. */
    static gint64 security_checked;
    if (!setup_active() && cfg_bool("block-dangerous", TRUE) &&
        now - security_checked >= env_seconds("SPARROW_RETRY_SECONDS", 3600)) {
        security_checked = now;
        refresh_security();
    }
    nv_tick(now);
    if (cache_refresh_tick(now)) return G_SOURCE_CONTINUE;
    if (!automatic || B.updating || B.ads.busy || B.annoy.busy || B.custom.busy || setup_active())
        return G_SOURCE_CONTINUE;
    if (!lists_due(now)) return G_SOURCE_CONTINUE;
    /* The chosen time is kept even if someone is working, for ten minutes; after that
     * (the computer was off) it waits for a quiet moment like the idle mode. */
    gboolean on_time = timed && now - scheduled_before_now() <= 600;
    if (!on_time && !browser_idle()) return G_SOURCE_CONTINUE;
    long free_mb = g_getenv("SPARROW_FREE_MB") ? atol(g_getenv("SPARROW_FREE_MB"))
                                                : meminfo_mb("MemAvailable:");
    if (free_mb < 700) return G_SOURCE_CONTINUE;         /* not while memory is short */
    state_set_time("lists-tried", now);
    B.quiet_update = TRUE;
    g_printerr("sparrow: updating the block lists in the background (%s)\n", timed ? "set time" : "idle");
    update_lists();
    refresh_custom_lists();
    return G_SOURCE_CONTINUE;
}

static void list_schedule_start(void) {
    note_input();
    g_timeout_add_seconds(env_seconds("SPARROW_CHECK_SECONDS", 60), list_schedule_tick, NULL);
}

/* ---------- the settings ---------- */

static GtkWidget *update_status_label;

static char *update_status_text(void) {
    gint64 last = lists_updated_at();
    char *when = NULL;
    if (last) {
        GDateTime *t = g_date_time_new_from_unix_local(last);
        when = g_date_time_format(t, "%Y-%m-%d %H:%M");
        g_date_time_unref(t);
    }
    char *mode = cfg_str("list-update", "idle"), *next;
    if (g_str_equal(mode, "off")) {
        next = g_strdup("Only when you press \"Update block lists now\".");
    } else if (g_str_equal(mode, "time")) {
        int h, m;
        update_time_of_day(&h, &m);
        next = g_strdup_printf("Every day at %02d:%02d while Sparrow is running; if it was not, "
                               "at the next quiet moment.", h, m);
    } else {
        gint64 due = last + update_days() * 86400L;
        GDateTime *t = g_date_time_new_from_unix_local(due);
        char *day = g_date_time_format(t, "%Y-%m-%d");
        g_date_time_unref(t);
        next = !last || due <= g_get_real_time() / G_USEC_PER_SEC
            ? g_strdup("At the next quiet moment.")
            : g_strdup_printf("At the first quiet moment after %s.", day);
        g_free(day);
    }
    char *s = g_strdup_printf("Last updated: %s\nNext: %s", when ? when : "never (the lists that "
                              "came with Sparrow are in use)", next);
    g_free(when);
    g_free(mode);
    g_free(next);
    return s;
}

static void update_status_refresh(void) {
    if (!update_status_label) return;
    char *s = update_status_text();
    gtk_label_set_text(GTK_LABEL(update_status_label), s);
    g_free(s);
}

static GtkWidget *update_days_row, *update_time_row;

static void update_rows_show(void) {
    char *mode = cfg_str("list-update", "idle");
    if (update_days_row) gtk_widget_set_sensitive(update_days_row, g_str_equal(mode, "idle"));
    if (update_time_row) gtk_widget_set_sensitive(update_time_row, g_str_equal(mode, "time"));
    g_free(mode);
}

static const char *const update_modes[] = { "idle", "time", "off" };
static const int update_day_choices[] = { 1, 3, 7, 14, 30 };

static void on_update_mode(GtkComboBox *c, gpointer d) {
    int i = CLAMP(gtk_combo_box_get_active(c), 0, 2);
    g_key_file_set_string(B.cfg, "browser", "list-update", update_modes[i]);
    save_config();
    update_rows_show();
    update_status_refresh();
}

static void on_update_days(GtkComboBox *c, gpointer d) {
    int i = CLAMP(gtk_combo_box_get_active(c), 0, 4);
    g_key_file_set_integer(B.cfg, "browser", "list-update-days", update_day_choices[i]);
    save_config();
    update_status_refresh();
}

static gboolean two_digits(GtkSpinButton *b, gpointer d) {
    char *s = g_strdup_printf("%02d", gtk_spin_button_get_value_as_int(b));
    gtk_entry_set_text(GTK_ENTRY(b), s);
    g_free(s);
    return TRUE;
}

static void on_update_clock(GtkSpinButton *b, gpointer key) {
    g_key_file_set_integer(B.cfg, "browser", key, gtk_spin_button_get_value_as_int(b));
    save_config();
    update_status_refresh();
}

static void updates_section(GtkWidget *box) {
    section(box, "Keeping the block lists up to date", "update updates schedule refresh idle daily");
    GtkWidget *mode = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode), "Automatically, when the browser is idle");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode), "Every day at a time I choose");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode), "Only when I press the button below");
    char *now_mode = cfg_str("list-update", "idle");
    int active = 0;
    for (int i = 0; i < 3; i++) if (g_str_equal(now_mode, update_modes[i])) active = i;
    g_free(now_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(mode), active);
    g_signal_connect(mode, "changed", G_CALLBACK(on_update_mode), NULL);
    add(box, mode);

    update_days_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(update_days_row, gtk_label_new("Update when they are older than"));
    GtkWidget *days = gtk_combo_box_text_new();
    const char *names[] = { "1 day", "3 days", "a week", "2 weeks", "a month" };
    int cur = 1;
    for (int i = 0; i < 5; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(days), names[i]);
        if (update_day_choices[i] == update_days()) cur = i;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(days), cur);
    g_signal_connect(days, "changed", G_CALLBACK(on_update_days), NULL);
    add(update_days_row, days);
    gtk_widget_set_margin_start(update_days_row, 28);
    add(box, update_days_row);

    update_time_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(update_time_row, gtk_label_new("Time of day"));
    int h, m;
    update_time_of_day(&h, &m);
    GtkWidget *hour = gtk_spin_button_new_with_range(0, 23, 1);
    GtkWidget *minute = gtk_spin_button_new_with_range(0, 59, 5);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(hour), h);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(minute), m);
    gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(hour), TRUE);
    gtk_spin_button_set_wrap(GTK_SPIN_BUTTON(minute), TRUE);
    g_signal_connect(hour, "output", G_CALLBACK(two_digits), NULL);
    g_signal_connect(minute, "output", G_CALLBACK(two_digits), NULL);
    g_signal_connect(hour, "value-changed", G_CALLBACK(on_update_clock), "list-update-hour");
    g_signal_connect(minute, "value-changed", G_CALLBACK(on_update_clock), "list-update-minute");
    add(update_time_row, hour);
    add(update_time_row, gtk_label_new(":"));
    add(update_time_row, minute);
    gtk_widget_set_margin_start(update_time_row, 28);
    add(box, update_time_row);

    update_status_label = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(update_status_label), 0);
    gtk_label_set_line_wrap(GTK_LABEL(update_status_label), TRUE);
    gtk_widget_set_margin_start(update_status_label, 28);
    gtk_widget_set_margin_top(update_status_label, 6);
    g_signal_connect(update_status_label, "destroy", G_CALLBACK(gtk_widget_destroyed), &update_status_label);
    g_signal_connect(update_days_row, "destroy", G_CALLBACK(gtk_widget_destroyed), &update_days_row);
    g_signal_connect(update_time_row, "destroy", G_CALLBACK(gtk_widget_destroyed), &update_time_row);
    add(box, update_status_label);
    add(box, note("It runs quietly in the background and waits while you type, click, scroll, "
                  "download or watch a video, or when memory is short. A failed try is repeated "
                  "after an hour. Downloads about 5 MB; the page rules are then rebuilt, which "
                  "takes a few seconds of processor time."));
    update_rows_show();
    update_status_refresh();
}
