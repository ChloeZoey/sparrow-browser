/* A page that needs more memory than the computer has left. Without swap the system then drops
 * parts of all programs and reads them back from the disk, over and over: on 256 MB one news page
 * kept everything, this window too, from answering for five minutes before the system ended it.
 * So the page is paused (its process is stopped, nothing is lost), the computer answers again,
 * and the user decides. Included by sparrow.c. */

static struct { int pid, bad, guard; GtkWidget *page, *bar; } Pause;        /* page: of the paused tab */

/* How much of the last ten seconds every program waited for memory, in percent; -1: not known. */
static double memory_wait(void) {
    char *s = NULL;
    const char *full = g_file_get_contents("/proc/pressure/memory", &s, NULL, NULL) ? strstr(s, "full avg10=") : NULL;
    double wait = full ? g_ascii_strtod(full + strlen("full avg10="), NULL) : -1;
    g_free(s);
    return wait;
}

static gboolean memory_exhausted(void) {
    long avail = meminfo_mb("MemAvailable:"), total = total_ram_mb();
    double wait = memory_wait();
    const char *test = g_getenv("SPARROW_TEST_PRESSURE");       /* a file with both, for the tests */
    char *s = NULL;
    if (test && g_file_get_contents(test, &s, NULL, NULL)) sscanf(s, "%ld %lf", &avail, &wait);
    g_free(s);
    /* from recordings at 192 to 320 MB: what a stuck computer shows for minutes */
    return avail >= 0 && ((avail < CLAMP(total / 8, 20, 128) && wait >= 8) || wait >= 40);
}

/* Page numbers start anew in every Sparrow, so another one's processes must not count. */
static gboolean started_here(int pid) {
    for (int i = 0; i < 8 && pid > 1; i++) {        /* in the sandbox, some steps down */
        char *path = g_strdup_printf("/proc/%d/status", pid), *s = NULL;
        const char *up = g_file_get_contents(path, &s, NULL, NULL) ? strstr(s, "\nPPid:") : NULL;
        pid = up ? atoi(up + strlen("\nPPid:")) : 0;
        g_free(s);
        g_free(path);
        if (pid == getpid()) return TRUE;
    }
    return FALSE;
}

/* The process that holds the mark of this page (images-ext.c), or 0. */
static int page_process(Tab *t) {
    char *mark = g_strdup_printf("/memfd:sparrow-page-%" G_GUINT64_FORMAT " ", webkit_web_view_get_page_id(t->view));
    GDir *d = g_dir_open("/proc", 0, NULL);
    const char *n;
    int found = 0;
    while (d && !found && (n = g_dir_read_name(d))) {
        int pid = atoi(n);
        char *comm = NULL, *path = g_strdup_printf("/proc/%d/comm", pid);
        gboolean page = pid > 0 && g_file_get_contents(path, &comm, NULL, NULL) &&
                        g_str_has_prefix(comm, "WebKitWebProces") && started_here(pid);
        g_free(comm);
        g_free(path);
        if (!page) continue;
        path = g_strdup_printf("/proc/%d/fd", pid);
        GDir *files = g_dir_open(path, 0, NULL);
        const char *f;
        while (files && !found && (f = g_dir_read_name(files))) {
            char *link = g_build_filename(path, f, NULL), *to = g_file_read_link(link, NULL);
            if (to && g_str_has_prefix(to, mark)) found = pid;
            g_free(to);
            g_free(link);
        }
        if (files) g_dir_close(files);
        g_free(path);
    }
    if (d) g_dir_close(d);
    g_free(mark);
    return found;
}

/* A stopped process does not notice when Sparrow is killed or crashes: it would stay in memory for
 * good. So a small shell waits at a pipe; if that closes without a word, it ends the page. */
static gboolean guard_start(int pid) {
    char *number = g_strdup_printf("%d", pid);
    char *argv[] = { "/bin/sh", "-c", "read word || kill -KILL \"$0\"", number, NULL };
    gboolean ok = g_spawn_async_with_pipes("/", argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                                           NULL, NULL, NULL, &Pause.guard, NULL, NULL, NULL);
    g_free(number);
    return ok;
}

static void guard_end(void) {
    void (*was)(int) = signal(SIGPIPE, SIG_IGN);        /* should the shell be gone */
    if (write(Pause.guard, "x\n", 2) != 2) g_printerr("sparrow: the guard of the paused page is gone\n");
    signal(SIGPIPE, was);
    close(Pause.guard);
}

static gboolean paused(Tab *t) { return Pause.pid && t && t->page == Pause.page; }

/* sig: SIGCONT to go on, SIGKILL to end it, 0 if it has ended already. */
static void pause_end(Tab *t, int sig) {
    if (!paused(t)) return;
    guard_end();
    if (sig) kill(Pause.pid, sig);
    if (Pause.bar) gtk_widget_destroy(Pause.bar);
    Pause.pid = Pause.bad = 0;
    Pause.bar = Pause.page = NULL;
}

static void on_pause_button(GtkButton *b, gpointer stop) {
    Tab *t = Pause.page ? tab_of_page(Pause.page) : NULL;
    if (!t) return;
    if (stop) t->too_heavy = TRUE;      /* on_terminated() says why */
    else t->let_run = TRUE;             /* not asked again for this page */
    pause_end(t, stop ? SIGKILL : SIGCONT);
}

static void pause_page(Tab *t, int pid) {
    if (!guard_start(pid)) return;
    if (kill(pid, SIGSTOP) != 0) {
        guard_end();
        return;
    }
    Pause.pid = pid;
    Pause.page = t->page;
    Pause.bar = gtk_info_bar_new();
    g_signal_connect(Pause.bar, "destroy", G_CALLBACK(gtk_widget_destroyed), &Pause.bar);
    gtk_info_bar_set_message_type(GTK_INFO_BAR(Pause.bar), GTK_MESSAGE_WARNING);
    GtkWidget *label = gtk_label_new("This page is paused: it needs more memory than this computer has left, "
                                     "and was slowing everything down.");
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 60);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4), *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *stop = gtk_button_new_with_label("Stop this page"), *go = gtk_button_new_with_label("Let it go on");
    g_signal_connect(stop, "clicked", G_CALLBACK(on_pause_button), GINT_TO_POINTER(1));
    g_signal_connect(go, "clicked", G_CALLBACK(on_pause_button), NULL);
    gtk_box_pack_start(GTK_BOX(row), stop, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), go, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gtk_info_bar_get_content_area(GTK_INFO_BAR(Pause.bar))), col, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(t->page), Pause.bar, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(t->page), Pause.bar, 0);
    gtk_widget_show_all(Pause.bar);
    g_printerr("sparrow: paused a page, memory is short\n");
}

/* Every five seconds, after background tabs have been unloaded. */
static void pause_watch(void) {
    Tab *t = current_tab();
    if (Pause.pid || !t || !t->view || t->let_run || !is_web(t->uri) || !pause_wanted()) {
        Pause.bad = 0;
        return;
    }
    if (!memory_exhausted()) {
        Pause.bad = MAX(0, Pause.bad - 1);
        return;
    }
    if (++Pause.bad < 6) return;        /* half a minute: a shorter squeeze passes by itself */
    int pid = page_process(t);
    Pause.bad = 0;
    if (pid) pause_page(t, pid);
}
