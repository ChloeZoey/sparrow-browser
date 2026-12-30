/* What Sparrow needs from the system besides the libraries it is linked to, the question
 * shown when something is missing, and installing it (Debian, Fedora and Alpine families;
 * postmarketOS counts as Alpine).
 * The linked libraries are checked by tools/sparrow-launcher.sh: without them this code
 * could not run at all. Included by sparrow.c.
 *
 * For tests, SPARROW_SYSROOT makes every file and program below be looked for under that
 * folder, and SPARROW_DEPS_CHECK=1 asks even where tests otherwise silence it. */

static void restart_sparrow(int how);

/* a program, honouring the test folder; also in the system folders a desktop's PATH may
 * leave out (Alpine keeps apk in /sbin) */
static gboolean have_command(const char *name) {
    if (!g_getenv("SPARROW_SYSROOT") && have_program(name)) return TRUE;
    static const char *const dirs[] = { "/usr/bin/", "/bin/", "/usr/sbin/", "/sbin/" };
    gboolean there = FALSE;
    for (guint i = 0; !there && i < G_N_ELEMENTS(dirs); i++) {
        char *path = g_strconcat(dirs[i], name, NULL);
        there = sys_exists(path);
        g_free(path);
    }
    return there;
}

/* a file under any of the usual library folders, 64-bit, 32-bit or multiarch */
static gboolean have_lib_file(const char *rest) {
    char *base = sys_path("/usr/lib"), *base64 = sys_path("/usr/lib64");
    char *a = g_build_filename(base64, rest, NULL), *b = g_build_filename(base, rest, NULL);
    gboolean found = g_file_test(a, G_FILE_TEST_EXISTS) || g_file_test(b, G_FILE_TEST_EXISTS);
    GDir *d = found ? NULL : g_dir_open(base, 0, NULL);
    const char *n;
    while (d && !found && (n = g_dir_read_name(d))) {
        if (!strstr(n, "-linux-")) continue;
        char *p = g_build_filename(base, n, rest, NULL);
        found = g_file_test(p, G_FILE_TEST_EXISTS);
        g_free(p);
    }
    if (d) g_dir_close(d);
    g_free(a);
    g_free(b);
    g_free(base);
    g_free(base64);
    return found;
}

static gboolean dep_tls(void) {
    return have_lib_file("gio/modules/libgiognutls.so") ||
           have_lib_file("gio/modules/libgioopenssl.so");
}
static gboolean dep_certs(void) {
    return sys_exists("/etc/ssl/certs/ca-certificates.crt") ||
           sys_exists("/etc/pki/tls/certs/ca-bundle.crt") ||
           sys_exists("/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem");
}
static gboolean dep_icons(void) {
    GtkIconTheme *t = gtk_icon_theme_get_default();
    return sys_exists("/usr/share/icons/Adwaita/index.theme") ||
           (gtk_icon_theme_has_icon(t, "open-menu-symbolic") &&
            gtk_icon_theme_has_icon(t, "view-refresh-symbolic"));
}
static gboolean dep_python(void) { return have_command("python3"); }
static gboolean dep_mpv(void) { return have_command("mpv"); }
static gboolean dep_gstreamer(void) {
    return have_lib_file("gstreamer-1.0/libgstplayback.so") &&
           have_lib_file("gstreamer-1.0/libgstautodetect.so");
}

/* needed: asked at every start until it is there. Otherwise "Don't ask again" is offered.
 * The package names are the only text that ever reaches the command run as root. */
static const struct Dep {
    const char *id, *what;
    gboolean needed, restart;
    const char *debian, *fedora, *alpine;
    gboolean (*there)(void);
} deps[] = {
    { "tls", "secure (https) connections", TRUE, TRUE,
      "glib-networking", "glib-networking", "glib-networking", dep_tls },
    { "certs", "checking that sites are who they say", TRUE, TRUE,
      "ca-certificates", "ca-certificates", "ca-certificates", dep_certs },
    { "icons", "the toolbar's icons", TRUE, TRUE,
      "adwaita-icon-theme", "adwaita-icon-theme", "adwaita-icon-theme", dep_icons },
    { "python", "block list updates, data import and export, the video helper", TRUE, FALSE,
      "python3", "python3", "python3", dep_python },
    { "mpv", "playing videos in the video player", FALSE, FALSE,
      "mpv", "mpv", "mpv", dep_mpv },
    { "gstreamer", "sound and video that play inside a page", FALSE, TRUE,
      "gstreamer1.0-plugins-base gstreamer1.0-plugins-good",
      "gstreamer1-plugins-base gstreamer1-plugins-good",
      "gst-plugins-base gst-plugins-good", dep_gstreamer },
};

/* the package name(s) of deps[i] on this system */
static const char *dep_package(guint i) {
    int f = pkg_family();
    return f == PKG_FEDORA ? deps[i].fedora : f == PKG_ALPINE ? deps[i].alpine : deps[i].debian;
}

/* ---------- installing ----------
 * The password is asked by the desktop's own dialog (pkexec). Where there is none, or it
 * fails, a terminal is opened with the same command; with no terminal either, the command
 * is shown. */

enum { RUN_ENDED, RUN_IN_TERMINAL, RUN_BY_HAND };

static struct {
    char *names;                    /* space separated, from the table above */
    void (*done)(int how);
    gboolean busy;
} installer;

static gboolean can_install(void) {
    if (sys_exists("/run/ostree-booted")) return FALSE;   /* image-based: needs a reboot */
    int f = pkg_family();
    return f == PKG_DEBIAN ? have_command("apt-get") : f == PKG_FEDORA ? have_command("dnf")
         : f == PKG_ALPINE && have_command("apk");
}

static void installer_end(int how) {
    installer.busy = FALSE;
    if (installer.done) installer.done(how);
}

static void install_terminal_closed(GObject *o, GAsyncResult *r, gpointer d) {
    g_subprocess_wait_finish(G_SUBPROCESS(o), r, NULL);
    g_object_unref(o);
    installer_end(RUN_IN_TERMINAL);
}

/* The script in a window of the first terminal program found; NULL: there is none */
static GSubprocess *open_terminal(const char *script) {
    /* each terminal has its own way of being given a command */
    static const char *const terminals[][2] = {
        { "x-terminal-emulator", "-e" }, { "gnome-terminal", "--" }, { "ptyxis", "--" },
        { "konsole", "-e" }, { "xfce4-terminal", "-x" }, { "mate-terminal", "-x" },
        { "qterminal", "-e" }, { "lxterminal", "-e" },
        { "kgx", "--" }, { "foot", "--" },          /* postmarketOS: Phosh, Sxmo */
        { "xterm", "-e" },
    };
    GSubprocess *p = NULL;
    for (guint i = 0; !p && i < G_N_ELEMENTS(terminals); i++)
        if (have_program(terminals[i][0]))
            p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, terminals[i][0], terminals[i][1],
                                 "sh", "-c", script, NULL);
    return p;
}

static void install_in_terminal(void) {
    char *install = pkg_family() == PKG_FEDORA ? g_strdup_printf("dnf install %s", installer.names)
        : pkg_family() == PKG_ALPINE ? g_strdup_printf("apk add %s", installer.names)
        : g_strdup_printf("apt-get update; apt-get -o DPkg::Lock::Timeout=300 install %s", installer.names);
    char *as_root = have_command("sudo") ? g_strdup_printf("sudo sh -c '%s'", install)
                  : have_command("doas") ? g_strdup_printf("doas sh -c '%s'", install)
                                         : g_strdup_printf("su -l -c '%s'", install);     /* root's own PATH, or dpkg refuses */
    char *script = g_strconcat(as_root, "; echo; echo 'Press Enter to close.'; read x", NULL);
    GSubprocess *p = open_terminal(script);
    g_free(script);
    g_free(as_root);
    g_free(install);
    if (p) {
        status("Type your password in the terminal window to install.", 20);
        g_subprocess_wait_async(p, NULL, install_terminal_closed, NULL);
    } else {
        installer_end(RUN_BY_HAND);
    }
}

static void install_pkexec_done(GObject *o, GAsyncResult *r, gpointer d) {
    g_subprocess_wait_finish(G_SUBPROCESS(o), r, NULL);
    int code = g_subprocess_get_if_exited(G_SUBPROCESS(o))
             ? g_subprocess_get_exit_status(G_SUBPROCESS(o)) : 1;
    g_object_unref(o);
    /* 126: the user dismissed the dialog. Anything else that failed, such as there being
     * no password dialog, is tried again in a terminal, where errors can be read. */
    if (code == 0 || code == 126) installer_end(RUN_ENDED);
    else install_in_terminal();
}

/* FALSE: another installation is still running */
static gboolean install_packages(const char *names, void (*done)(int how)) {
    if (installer.busy) return FALSE;
    installer.busy = TRUE;
    g_free(installer.names);
    installer.names = g_strdup(names);
    installer.done = done;
    if (!can_install()) {
        installer_end(RUN_BY_HAND);
        return TRUE;
    }
    GSubprocess *p = NULL;
    if (have_program("pkexec")) {
        char *script = pkg_family() == PKG_FEDORA ? g_strdup_printf("dnf install -y %s", names)
            : pkg_family() == PKG_ALPINE ? g_strdup_printf("apk add %s", names)
            : g_strdup_printf("export DEBIAN_FRONTEND=noninteractive; apt-get update; "
                              "apt-get -o DPkg::Lock::Timeout=300 install -y %s", names);
        p = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, NULL, "pkexec", "--disable-internal-agent",
                             "sh", "-c", script, NULL);
        g_free(script);
    }
    if (p) g_subprocess_wait_async(p, NULL, install_pkexec_done, NULL);
    else install_in_terminal();
    return TRUE;
}

static void show_install_command(const char *names) {
    gboolean known = pkg_family() != PKG_UNKNOWN;       /* or there is no command to offer */
    char *command = known ? pkg_command(names) : g_strdup(names);
    GtkWidget *d = gtk_message_dialog_new(front_window(), GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, known ? "Install from a terminal" : "Install it yourself");
    gtk_message_dialog_format_secondary_markup(GTK_MESSAGE_DIALOG(d), known
        ? "Open a terminal and run:\n\n<tt><b>%s</b></tt>"
        : "Use your system's package manager to install:\n\n<tt><b>%s</b></tt>", command);
    g_signal_connect(d, "response", G_CALLBACK(gtk_widget_destroy), NULL);
    gtk_widget_show_all(d);
    g_free(command);
}

/* ---------- the video player alone (first launch, Settings) ---------- */

static void (*mpv_done)(void);

static void mpv_installed(int how) {
    if (how == RUN_BY_HAND) show_install_command("mpv");
    if (have_program("mpv")) status("mpv is installed.", 6);
    if (mpv_done) mpv_done();
}

static void install_mpv(void) {
    if (!install_packages("mpv", mpv_installed)) status("Something is already being installed.", 6);
}

/* ---------- the question at start ---------- */

enum { DEPS_INSTALL = 1, DEPS_LATER, DEPS_NEVER, DEPS_AGAIN, DEPS_RESTART };

static struct {
    GtkWidget *bar, *text, *spinner, *button[DEPS_RESTART + 1];
    guint asked;                    /* bit per entry of deps[] */
    gboolean checked;
} depbar;

static char *dep_choices_path(void) { return g_build_filename(B.datadir, "dependencies.ini", NULL); }

static gboolean dep_silenced(const char *id) {
    char *path = dep_choices_path();
    GKeyFile *k = g_key_file_new();
    g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL);
    gboolean v = g_key_file_get_boolean(k, "dont-ask", id, NULL);
    g_key_file_free(k);
    g_free(path);
    return v;
}

static void dep_silence(const char *id) {
    char *path = dep_choices_path();
    GKeyFile *k = g_key_file_new();
    g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL);
    g_key_file_set_boolean(k, "dont-ask", id, TRUE);
    g_key_file_save_to_file(k, path, NULL);
    g_key_file_free(k);
    g_free(path);
}

static guint deps_missing(void) {
    guint missing = 0;
    for (guint i = 0; i < G_N_ELEMENTS(deps); i++)
        if (!deps[i].there()) missing |= 1u << i;
    return missing;
}

static char *dep_names(guint which) {
    GString *s = g_string_new(NULL);
    for (guint i = 0; i < G_N_ELEMENTS(deps); i++)
        if (which & (1u << i))
            g_string_append_printf(s, "%s%s", s->len ? " " : "",
                                   dep_package(i));
    return g_string_free(s, FALSE);
}

/* buttons: a bit per DEPS_* to show */
static void deps_show(const char *text, guint buttons) {
    gtk_label_set_text(GTK_LABEL(depbar.text), text);
    for (int i = DEPS_INSTALL; i <= DEPS_RESTART; i++)
        gtk_widget_set_visible(depbar.button[i], (buttons >> i) & 1);
    gtk_widget_set_visible(depbar.spinner, !buttons);
    if (buttons) gtk_spinner_stop(GTK_SPINNER(depbar.spinner));
    else gtk_spinner_start(GTK_SPINNER(depbar.spinner));
    gtk_widget_show(depbar.bar);
}

static void deps_ask(const char *lead) {
    GString *s = g_string_new(lead);
    gboolean needed = FALSE;
    for (guint i = 0; i < G_N_ELEMENTS(deps); i++) {
        if (!(depbar.asked & (1u << i))) continue;
        needed |= deps[i].needed;
        g_string_append_printf(s, "\n  - %s: for %s",
            dep_package(i), deps[i].what);
    }
    guint buttons = 1u << DEPS_LATER | (needed ? 0 : 1u << DEPS_NEVER);
    if (can_install()) {
        buttons |= 1u << DEPS_INSTALL;
        g_string_append(s, "\nInstalling asks for your password.");
    } else if (pkg_family() == PKG_UNKNOWN) {
        g_string_append(s, "\nInstall these with your system's package manager (names as in Debian).");
        buttons |= 1u << DEPS_AGAIN;
    } else {
        char *names = dep_names(depbar.asked), *command = pkg_command(names);
        g_string_append_printf(s, "\nTo install, run: %s", command);
        buttons |= 1u << DEPS_AGAIN;
        g_free(command);
        g_free(names);
    }
    deps_show(s->str, buttons);
    g_string_free(s, TRUE);
}

static void deps_recheck(int how) {
    guint before = depbar.asked;
    depbar.asked &= deps_missing();
    if (!depbar.asked) {
        gboolean restart = FALSE;
        for (guint i = 0; i < G_N_ELEMENTS(deps); i++)
            if (before & (1u << i)) restart |= deps[i].restart;
        deps_show(restart ? "Installed. Restart Sparrow to start using it."
                          : "Installed. Nothing is missing now.",
                  1u << DEPS_LATER | (restart ? 1u << DEPS_RESTART : 0));
        return;
    }
    if ((how == RUN_BY_HAND || how == RUN_IN_TERMINAL) && pkg_family() != PKG_UNKNOWN) {
        char *names = dep_names(depbar.asked), *command = pkg_command(names);
        char *text = g_strdup_printf(how == RUN_IN_TERMINAL
            ? "When the terminal has finished, press Check again. The command is: %s"
            : "No password dialog or terminal was found. Open a terminal, run: %s\nthen press Check again.",
            command);
        deps_show(text, 1u << DEPS_AGAIN | 1u << DEPS_LATER);
        g_free(text);
        g_free(command);
        g_free(names);
    } else {
        deps_ask("Still missing:");
    }
}

static void on_deps_button(GtkButton *b, gpointer response) {
    switch (GPOINTER_TO_INT(response)) {
    case DEPS_INSTALL: {
        char *names = dep_names(depbar.asked);
        deps_show("Installing. This can take some minutes on a slow computer or connection.", 0);
        if (!install_packages(names, deps_recheck)) deps_ask("Something else is being installed. Missing:");
        g_free(names);
        break;
    }
    case DEPS_NEVER:
        for (guint i = 0; i < G_N_ELEMENTS(deps); i++)
            if (depbar.asked & (1u << i)) dep_silence(deps[i].id);
        /* fall through */
    case DEPS_LATER:
        gtk_widget_hide(depbar.bar);
        break;
    case DEPS_AGAIN:
        deps_recheck(RUN_ENDED);
        break;
    case DEPS_RESTART:
        restart_sparrow(AFTER_RESTART);
        break;
    }
}

static GtkWidget *deps_bar_new(void) {
    static const char *const labels[] = { NULL, "Install", "Not now", "Don't ask again",
                                          "Check again", "Restart Sparrow" };
    depbar.bar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(depbar.bar), GTK_MESSAGE_WARNING);
    /* text above, buttons below: a long line must never widen the window */
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_add(GTK_CONTAINER(gtk_info_bar_get_content_area(GTK_INFO_BAR(depbar.bar))), box);
    depbar.text = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(depbar.text), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(depbar.text), 60);
    gtk_label_set_selectable(GTK_LABEL(depbar.text), TRUE);
    gtk_label_set_xalign(GTK_LABEL(depbar.text), 0);
    gtk_box_pack_start(GTK_BOX(box), depbar.text, FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    depbar.spinner = gtk_spinner_new();
    gtk_box_pack_start(GTK_BOX(row), depbar.spinner, FALSE, FALSE, 0);
    for (int i = DEPS_INSTALL; i <= DEPS_RESTART; i++) {
        depbar.button[i] = gtk_button_new_with_label(labels[i]);
        gtk_widget_set_can_focus(depbar.button[i], TRUE);
        g_signal_connect(depbar.button[i], "clicked", G_CALLBACK(on_deps_button), GINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(row), depbar.button[i], FALSE, FALSE, 0);
    }
    gtk_widget_show_all(box);
    gtk_widget_show(gtk_info_bar_get_content_area(GTK_INFO_BAR(depbar.bar)));
    gtk_widget_set_no_show_all(depbar.bar, TRUE);
    return depbar.bar;
}

/* Once per run, after the window is up and any first launch is over. */
static gboolean deps_check(gpointer d) {
    if (!B.win || depbar.checked || setup_active()) return G_SOURCE_REMOVE;
    if (!g_getenv("SPARROW_DEPS_CHECK") &&
        (g_getenv("SPARROW_SKIP_SETUP") || g_getenv("SPARROW_BENCH_URL"))) return G_SOURCE_REMOVE;
    depbar.checked = TRUE;
    guint missing = deps_missing();
    for (guint i = 0; i < G_N_ELEMENTS(deps); i++)
        if ((missing & (1u << i)) && !deps[i].needed &&
            (dep_silenced(deps[i].id) ||
             /* the first launch has just asked about the player and was declined */
             (g_str_equal(deps[i].id, "mpv") && have_state("video-skipped"))))
            missing &= ~(1u << i);
    depbar.asked = missing;
    if (missing) deps_ask("Sparrow is missing some parts of this system:");
    return G_SOURCE_REMOVE;
}
