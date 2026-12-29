/* Looks at how this computer is set up and suggests changes. It only reads;
 * commands are shown for the user to run. Included by sparrow.c.
 * SPARROW_SYSROOT prefixes the /proc, /sys, /run and /dev paths for tests. */

enum { LIGHT_GOOD, LIGHT_FAIR, LIGHT_BAD };

typedef struct { int light; char *title, *detail, *command; } Check;

static char *sys_path(const char *path) {
    const char *root = g_getenv("SPARROW_SYSROOT");
    return g_strconcat(root ? root : "", path, NULL);
}

static char *sys_read(const char *path) {
    char *p = sys_path(path), *s = NULL;
    g_file_get_contents(p, &s, NULL, NULL);
    g_free(p);
    return s ? g_strstrip(s) : NULL;
}

/* What a small ARM computer or phone calls itself, such as "Raspberry Pi 4 Model B Rev 1.4";
 * NULL on a PC. */
static char *board_name(void) {
    char *m = sys_read("/proc/device-tree/model");
    if (m && (!*m || !g_utf8_validate(m, -1, NULL))) g_clear_pointer(&m, g_free);
    return m;
}

static gboolean sys_exists(const char *path) {
    char *p = sys_path(path);
    gboolean there = g_file_test(p, G_FILE_TEST_EXISTS);
    g_free(p);
    return there;
}

static gboolean process_running(const char *const *names) {
    char *proc = sys_path("/proc");
    GDir *d = g_dir_open(proc, 0, NULL);
    const char *n;
    gboolean found = FALSE;
    while (!found && d && (n = g_dir_read_name(d))) {
        if (!g_ascii_isdigit(*n)) continue;
        char *p = g_strdup_printf("/proc/%s/comm", n), *comm = sys_read(p);
        for (int i = 0; comm && names[i]; i++) found |= g_str_equal(comm, names[i]);
        g_free(comm);
        g_free(p);
    }
    if (d) g_dir_close(d);
    g_free(proc);
    return found;
}

/* Which package names this system uses. antiX, MX and other Debian relatives count as
 * Debian; Fedora's spins and relatives as Fedora; postmarketOS as Alpine, which it is built on. */
enum { PKG_UNKNOWN, PKG_DEBIAN, PKG_FEDORA, PKG_ALPINE };

static int pkg_family(void) {
    char *os = sys_read("/etc/os-release");
    char **line = g_strsplit(os ? os : "", "\n", -1);
    int family = PKG_UNKNOWN;
    for (int i = 0; line[i] && !family; i++) {
        if (!g_str_has_prefix(line[i], "ID=") && !g_str_has_prefix(line[i], "ID_LIKE=")) continue;
        char **word = g_strsplit_set(strchr(line[i], '=') + 1, " \"'", -1);
        for (int j = 0; word[j] && !family; j++) {
            if (g_str_equal(word[j], "debian") || g_str_equal(word[j], "ubuntu")) family = PKG_DEBIAN;
            else if (g_str_equal(word[j], "fedora")) family = PKG_FEDORA;
            else if (g_str_equal(word[j], "alpine") || g_str_equal(word[j], "postmarketos"))
                family = PKG_ALPINE;
        }
        g_strfreev(word);
    }
    g_strfreev(line);
    g_free(os);
    if (!family && sys_exists("/etc/debian_version")) family = PKG_DEBIAN;
    return family;
}

/* Commands below are written with sudo. postmarketOS and Alpine use doas instead, and a Debian
 * installed with a password for root has neither. */
static char *with_root_word(const char *command) {
    if (!command || sys_exists("/usr/bin/sudo") || sys_exists("/bin/sudo")) return g_strdup(command);
    gboolean doas = sys_exists("/usr/bin/doas") || sys_exists("/bin/doas");
    char **part = g_strsplit(command, "sudo ", -1);
    char *out = g_strjoinv(doas ? "doas " : "", part);
    if (!doas && part[0] && part[1]) {
        char *line = strchr(out, '\n') || strchr(out, '|') || strchr(out, '#')
            ? g_strconcat("su -    # asks for root's password; then:\n", out, NULL)
            : g_strdup_printf("su -l -c '%s'", out);
        g_free(out);
        out = line;
    }
    g_strfreev(part);
    return out;
}

/* the command a user would type; names are separated by spaces */
static char *pkg_command(const char *names) {
    int f = pkg_family();
    char *c = g_strconcat(f == PKG_ALPINE ? "sudo apk add "
                          : f != PKG_FEDORA ? "sudo apt install "
                          : sys_exists("/run/ostree-booted") ? "sudo rpm-ostree install "
                                                             : "sudo dnf install ", names, NULL);
    char *out = with_root_word(c);
    g_free(c);
    return out;
}

static void add_check(GPtrArray *a, int light, const char *title, const char *command,
                      const char *format, ...) G_GNUC_PRINTF(5, 6);

static void add_check(GPtrArray *a, int light, const char *title, const char *command,
                      const char *format, ...) {
    Check *c = g_new0(Check, 1);
    c->light = light;
    c->title = g_strdup(title);
    c->command = with_root_word(command);
    va_list args;
    va_start(args, format);
    c->detail = g_strdup_vprintf(format, args);
    va_end(args);
    g_ptr_array_add(a, c);
}

static void check_free(gpointer p) {
    Check *c = p;
    g_free(c->title);
    g_free(c->detail);
    g_free(c->command);
    g_free(c);
}

static GPtrArray *system_checks(const char *datadir) {
    GPtrArray *a = g_ptr_array_new_with_free_func(check_free);
    gboolean systemd = sys_exists("/run/systemd/system");

    long ram = 0;
    char *mem = sys_read("/proc/meminfo");
    if (mem && strstr(mem, "MemTotal:")) ram = atol(strstr(mem, "MemTotal:") + 9) / 1024;
    g_free(mem);
    add_check(a, ram >= 1800 ? LIGHT_GOOD : ram >= 900 ? LIGHT_FAIR : LIGHT_BAD, "Memory", NULL,
        "%ld MB. %s", ram, ram >= 1800 ? "Enough for several tabs."
        : ram >= 900 ? "One or two web pages at a time; the steps below help."
                     : "Very little for the modern web. Do the steps below, and use simple view.");

    /* The engine is the system's. Where a distribution stopped updating it (32-bit Raspberry Pi
     * OS 13 has 2.48.0), pages can use holes that were closed elsewhere long ago. */
    guint engine = g_getenv("SPARROW_ENGINE_MINOR") ? (guint)atoi(g_getenv("SPARROW_ENGINE_MINOR")) /* testing */
                                                    : webkit_get_minor_version();
    if (webkit_get_major_version() == 2 && engine < 50)
        add_check(a, LIGHT_BAD, "Web engine", NULL, "WebKitGTK 2.%u.%u is old, and has known security "
            "holes that newer versions closed. Install your system's updates. If there is none for "
            "this, avoid banking and unknown sites here%s", engine, webkit_get_micro_version(),
            sizeof(void *) == 4 ? ", or use a 64-bit system if the processor can: they are still "
                                  "updated." : ".");
    else
        add_check(a, LIGHT_GOOD, "Web engine", NULL, "WebKitGTK 2.%u.%u.", engine,
                  webkit_get_micro_version());

    /* cores: Sparrow already runs each page, the network and video as separate
     * programs, so the cores are used without asking */
    int cores = g_getenv("SPARROW_CORES") ? atoi(g_getenv("SPARROW_CORES")) /* testing */
                                          : (int)g_get_num_processors();
    if (cores <= 1)
        add_check(a, LIGHT_BAD, "Processor cores", NULL,
            "One core: drawing, page scripts and video wait for one another. Use few tabs, "
            "the simple view, and slow-connection mode if the network is slow too.");
    else
        add_check(a, cores == 2 ? LIGHT_FAIR : LIGHT_GOOD, "Processor cores", NULL,
        "%d cores. Pages, the network and video each run as their own program, so they "
        "share the cores without any setting. Settings, Speed and memory has optional extra threads "
        "and graphics card drawing (try them with the test above), and can prepare block "
        "lists on several cores.", cores);

    /* swap, and compressed swap in memory (zram) */
    char *swaps = sys_read("/proc/swaps");
    long disk = 0, zram = 0;
    char **line = g_strsplit(swaps ? swaps : "", "\n", -1);
    for (int i = 1; line[0] && line[i]; i++) {
        char dev[256], type[32];
        long kb;
        if (sscanf(line[i], "%255s %31s %ld", dev, type, &kb) == 3) {
            if (strstr(dev, "zram")) zram += kb / 1024;
            else disk += kb / 1024;
        }
    }
    g_strfreev(line);
    g_free(swaps);
    gboolean fedora = pkg_family() == PKG_FEDORA, alpine = pkg_family() == PKG_ALPINE;
    gboolean known = pkg_family() != PKG_UNKNOWN;
    /* Fedora: the package without "-defaults" sets up nothing. Alpine: as installed it would also
     * put an empty /tmp over the one in use. Debian 12: without PERCENT it takes 256 MB. */
    const char *zcmd = !known ? NULL
        : fedora ? "sudo dnf install zram-generator-defaults    # then restart the computer"
        : alpine ? "sudo apk add zram-init\nsudo sed -i 's/^num_devices=.*/num_devices=1/' /etc/conf.d/zram-init\n"
                   "sudo rc-update add zram-init\nsudo rc-service zram-init start"
        : systemd ? "sudo apt install zram-tools\necho PERCENT=50 | sudo tee -a /etc/default/zramswap\n"
                    "sudo systemctl restart zramswap"
        : "sudo apt install zram-tools\necho PERCENT=50 | sudo tee -a /etc/default/zramswap\n"
          "# this system has no systemd: add this line to /etc/rc.local, before \"exit 0\"\n"
          "/usr/sbin/zramswap start";
    if (zram)
        add_check(a, LIGHT_GOOD, "Compressed swap (zram)", NULL,
                  "On, %ld MB. Disk swap besides it: %ld MB.", zram, disk);
    else if (ram >= 3500)
        add_check(a, LIGHT_GOOD, "Compressed swap (zram)", NULL,
                  "Off, which is fine with this much memory.");
    else
        add_check(a, disk || ram >= 1800 ? LIGHT_FAIR : LIGHT_BAD, "Compressed swap (zram)", zcmd,
                  "Off%s. zram keeps rarely used memory compressed, which on a small machine "
                  "matters more than any browser setting.",
                  disk ? "; there is only slower disk swap" : ", and there is no swap at all");

    char *sw = sys_read("/proc/sys/vm/swappiness");
    int swappiness = sw ? atoi(sw) : 60;
    g_free(sw);
    if (zram && swappiness < 60)
        add_check(a, LIGHT_FAIR, "Swappiness", "echo vm.swappiness=100 | sudo tee "
            "/etc/sysctl.d/99-swappiness.conf\nsudo sysctl -p /etc/sysctl.d/99-swappiness.conf",
            "%d. With zram a higher value makes better use of it.", swappiness);
    else
        add_check(a, LIGHT_GOOD, "Swappiness", NULL, "%d.", swappiness);

    char *mounts = sys_read("/proc/mounts");
    gboolean tmp_in_ram = mounts && (strstr(mounts, " /tmp tmpfs "));
    g_free(mounts);
    if (tmp_in_ram && ram < 1800)
        add_check(a, LIGHT_FAIR, "/tmp held in memory",
            systemd ? "sudo systemctl mask tmp.mount    # then restart the computer"
                    : "# in /etc/fstab or /etc/default/tmpfs, stop mounting /tmp as tmpfs",
            "Large files in /tmp use up memory.");
    else
        add_check(a, LIGHT_GOOD, "/tmp", NULL,
                  tmp_in_ram ? "Held in memory; fine with this much." : "On disk.");

    static const char *const oom[] = { "earlyoom", "systemd-oomd", "nohang", NULL };
    if (process_running(oom) || ram >= 3500)
        add_check(a, LIGHT_GOOD, "Out-of-memory protection", NULL,
                  ram >= 3500 && !process_running(oom) ? "Not needed with this much memory."
                                                       : "Running.");
    else
        add_check(a, LIGHT_FAIR, "Out-of-memory protection",
            !known ? NULL : fedora ? "sudo dnf install earlyoom\nsudo systemctl enable --now earlyoom"
            : alpine ? "sudo apk add earlyoom\nsudo rc-update add earlyoom\nsudo rc-service earlyoom start"
                     : "sudo apt install earlyoom",
            "Nothing stops the computer freezing when memory runs out. earlyoom ends the "
            "largest program just before that, usually a web page.");

    char *gov = sys_read("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");
    char *drv = sys_read("/sys/devices/system/cpu/cpu0/cpufreq/scaling_driver");
    char *can = sys_read("/sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors");
    if (gov && g_str_equal(gov, "powersave") && !(drv && strstr(drv, "pstate"))) {
        const char *better = !can || strstr(can, "schedutil") ? "schedutil"
                           : strstr(can, "ondemand") ? "ondemand" : "performance";
        char *command = g_strdup_printf("echo %s | sudo tee "
            "/sys/devices/system/cpu/cpu*/cpufreq/scaling_governor", better);
        add_check(a, LIGHT_FAIR, "Processor speed setting", command,
            "Set to \"powersave\", which keeps this processor slow. (The command lasts until restart.)");
        g_free(command);
    } else
        add_check(a, LIGHT_GOOD, "Processor speed setting", NULL, "%s%s",
                  gov ? gov : "Not adjustable here", gov ? "." : ".");
    g_free(gov);
    g_free(drv);
    g_free(can);

    if (!sys_exists("/dev/dri"))
        add_check(a, LIGHT_FAIR, "3D graphics", NULL, "No graphics acceleration found. Pages are "
            "drawn by the processor anyway; for video, turn on Settings, Video, Light video "
            "output.");
    else
        add_check(a, LIGHT_GOOD, "3D graphics", NULL, "A graphics device is present. If video "
            "stutters anyway, try Settings, Video, Light video output.");

    GdkScreen *screen = gdk_screen_get_default();
    if (screen && gdk_screen_is_composited(screen) && ram < 1800)
        add_check(a, LIGHT_FAIR, "Desktop effects", NULL, "A compositor is running. Turning off "
            "desktop effects saves memory and processor time.");
    else
        add_check(a, LIGHT_GOOD, "Desktop effects", NULL,
                  screen && gdk_screen_is_composited(screen) ? "On; fine with this much memory."
                                                             : "Off.");

    struct statvfs vfs;
    if (statvfs(datadir, &vfs) == 0) {
        long free_mb = (long)((double)vfs.f_bavail * vfs.f_frsize / 1048576);
        add_check(a, free_mb >= 2000 ? LIGHT_GOOD : free_mb >= 500 ? LIGHT_FAIR : LIGHT_BAD,
            "Free disk space", free_mb >= 2000 ? NULL : fedora ? "sudo dnf clean all"
                : pkg_family() == PKG_DEBIAN ? "sudo apt clean"
                : alpine && sys_exists("/etc/apk/cache") ? "sudo apk cache clean" : NULL, "%ld MB free.%s", free_mb,
            free_mb < 2000 ? " Updates, caches and swap need room." : "");
    }

    char *mpv = g_find_program_in_path("mpv");
    char *own = g_build_filename(datadir, "yt-dlp", NULL);
    gboolean helper = g_file_test(own, G_FILE_TEST_IS_EXECUTABLE);
    if (mpv && helper)
        add_check(a, LIGHT_GOOD, "Video playback", NULL, "mpv and the video helper are installed.");
    else {
        char *command = mpv || pkg_family() == PKG_UNKNOWN ? NULL : pkg_command("mpv");
        add_check(a, LIGHT_FAIR, "Video playback", command,
            "%s Settings, Video can install the missing part.",
            mpv ? "The video helper is missing." : "mpv is missing.");
        g_free(command);
    }
    g_free(mpv);
    g_free(own);
    return a;
}
