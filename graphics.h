/* Drawing with the graphics card, and more threads. Both are off by default: the CPU
 * settings are the lighter and safer ones on most old machines, and which is faster
 * depends on the hardware, which is why the settings test can measure all of them.
 * Included by sparrow.c early; main() decides, the rest reads B.gpu and B.threads.
 *
 * A graphics driver that crashes must not lock anyone out. A marker file is written
 * while a GPU start is on trial; if it is still there, with its writer gone, at the next
 * start, the option is switched off again. `sparrow --no-gpu` skips it for one run. */

static char *gpu_marker(void) { return g_build_filename(B.datadir, "gpu-trial", NULL); }

static void gpu_off_for_good(const char *why) {
    g_key_file_set_boolean(B.cfg, "browser", "gpu", FALSE);
    save_config();
    g_printerr("sparrow: graphics card use switched off: %s\n", why);
}

/* In main(), before the toolkit starts: did the last start with the GPU survive? */
static void gpu_check_trial(void) {
    /* A measured browser takes no part: it ends without a normal shutdown, and the next run
     * with the same profile would take that for a crash and test without the card. */
    if (g_getenv("SPARROW_BENCH_URL")) return;
    char *marker = gpu_marker(), *text = NULL;
    if (g_file_get_contents(marker, &text, NULL, NULL)) {
        int pid = atoi(text);
        char *path = g_strdup_printf("/proc/%d/comm", pid), *comm = NULL;
        gboolean running = pid > 0 && g_file_get_contents(path, &comm, NULL, NULL) &&
                           g_str_has_prefix(comm, "sparrow");     /* another window of ours */
        if (!running) {
            if (cfg_bool("gpu", FALSE)) {
                gpu_off_for_good("Sparrow did not stay running the last time it used it");
                B.gpu_fell_back = TRUE;
            }
            g_unlink(marker);
        }
        g_free(comm);
        g_free(path);
        g_free(text);
    }
    g_free(marker);
}

static void gpu_trial_end(void) {
    char *marker = gpu_marker(), *text = NULL;
    if (g_file_get_contents(marker, &text, NULL, NULL) && atoi(text) == (int)getpid())
        g_unlink(marker);
    g_free(text);
    g_free(marker);
}

static gboolean gpu_proved(gpointer d) {
    gpu_trial_end();
    return G_SOURCE_REMOVE;
}

/* Once this is the running instance. */
static void gpu_trial_begin(void) {
    if (!B.gpu || g_getenv("SPARROW_BENCH_URL")) return;
    char *marker = gpu_marker(), *text = g_strdup_printf("%d\n", (int)getpid());
    g_file_set_contents(marker, text, -1, NULL);
    g_free(text);
    g_free(marker);
    g_timeout_add_seconds(30, gpu_proved, NULL);       /* half a minute of running counts */
}

/* A page process died while the GPU was in use. Twice in one run is the driver's doing
 * often enough to stop. */
static const char *gpu_page_crashed(void) {
    static int crashes;
    if (!B.gpu || ++crashes < 2) return NULL;
    gpu_off_for_good("page processes kept crashing");
    return "Pages kept crashing while using the graphics card, so that option has been "
           "switched off. Restart Sparrow to apply it.";
}

/* VirtualBox's and VMware's 3D driver draws the pages but never shows them when the page
 * process hands finished frames to the window as shared graphics buffers: the page stays
 * blank, with nothing crashing. Copying frames through ordinary memory fixes it. */
static gboolean gpu_driver_needs_copy(void) {
    gboolean needs = FALSE;
    for (int i = 0; i < 4 && !needs; i++) {
        char *path = g_strdup_printf("/sys/class/drm/card%d/device/driver", i);
        char *to = g_file_read_link(path, NULL);
        needs = to && g_str_has_suffix(to, "/vmwgfx");
        g_free(to);
        g_free(path);
    }
    return needs;
}

/* The engine's variables for each choice. Called from main() with set_engine_env(). */
static void graphics_environment(void (*set)(const char *, const char *)) {
    if (B.gpu && cfg_bool("gpu-copy", gpu_driver_needs_copy()))
        set("WEBKIT_DMABUF_RENDERER_FORCE_SHM", "1");
    if (!B.gpu) {
        /* Old GPUs and drivers are where accelerated paths break; draw on the CPU. */
        set("WEBKIT_DISABLE_COMPOSITING_MODE", "1");
        set("WEBKIT_DISABLE_DMABUF_RENDERER", "1");
        set("WEBKIT_SKIA_ENABLE_CPU_RENDERING", "1");
        /* Nothing here draws with OpenGL, but the toolkit still loads the Mesa driver
         * stack (and its LLVM compiler) into the window process: 17 MB measured. Turn
         * the toolkit's GL off and hide the EGL driver list. */
        set("GDK_GL", "disable");
        /* The page processes inherit this, and older engines cannot start one without an
         * EGL driver: with WebKitGTK 2.50 (Debian 12) every page crashed. Seen to work with
         * 2.54, so only from there on. The engine found at run time decides, not the one
         * compiled against. */
        if (webkit_get_major_version() > 2 || webkit_get_minor_version() >= 54)
            set("__EGL_VENDOR_LIBRARY_FILENAMES", "/nonexistent");
    }
    if (B.threads) {
        /* Threads that paint a page: one fewer than the cores, at most eight (the
         * engine's own choice is about half the cores). They are used only when drawing
         * with the graphics card, and by engines from 2.44 on; older ones ignore them. */
        static char n[8];
        g_snprintf(n, sizeof n, "%d", CLAMP((int)g_get_num_processors() - 1, 1, 8));
        set("WEBKIT_SKIA_CPU_PAINTING_THREADS", n);
        if (B.gpu) set("WEBKIT_SKIA_GPU_PAINTING_THREADS", n);
    } else {
        /* Skip the most memory-hungry JavaScript compiler tier. Measured with the tier
         * on, two cores gave a slightly lower Speedometer score (it competes for the
         * same cores) and four cores no difference. */
        set("JSC_useFTLJIT", "false");
    }
}

/* ---------- is the graphics card really in use? ---------- */

/* Whether any of Sparrow's page processes has a graphics device open. A driver that
 * draws in software (llvmpipe) opens none, so this tells "on" from "really working". */
static const char *gpu_device_in_use(void) {
    static char found[32];
    found[0] = 0;
    GDir *proc = g_dir_open("/proc", 0, NULL);
    const char *n;
    while (!found[0] && proc && (n = g_dir_read_name(proc))) {
        if (!g_ascii_isdigit(*n)) continue;
        char *comm = NULL, *path = g_build_filename("/proc", n, "comm", NULL);
        gboolean page = g_file_get_contents(path, &comm, NULL, NULL) &&
                        g_str_has_prefix(comm, "WebKitWebProces");
        g_free(comm);
        g_free(path);
        if (!page) continue;
        /* only our own: walk up the parents to this process */
        int up = atoi(n);
        for (int depth = 0; up > 1 && up != getpid() && depth < 8; depth++) {
            char *s = NULL, *stat = g_strdup_printf("/proc/%d/stat", up);
            int parent = 0;
            if (g_file_get_contents(stat, &s, NULL, NULL)) {
                char *p = strrchr(s, ')');
                if (p) sscanf(p + 2, "%*c %d", &parent);
            }
            g_free(s);
            g_free(stat);
            up = parent;
        }
        if (up != getpid()) continue;
        char *fds = g_build_filename("/proc", n, "fd", NULL);
        GDir *d = g_dir_open(fds, 0, NULL);
        const char *f;
        while (!found[0] && d && (f = g_dir_read_name(d))) {
            char *link = g_build_filename(fds, f, NULL), *to = g_file_read_link(link, NULL);
            if (to && g_str_has_prefix(to, "/dev/dri/")) g_strlcpy(found, to + 9, sizeof found);
            g_free(to);
            g_free(link);
        }
        if (d) g_dir_close(d);
        g_free(fds);
    }
    if (proc) g_dir_close(proc);
    return found[0] ? found : NULL;
}

/* One line for the performance window. */
static char *graphics_line(void) {
    const char *threads = B.threads ? "extra painting and script threads on"
                                    : "standard threads";
    if (!B.gpu)
        return g_strdup_printf("Graphics card: off, the processor draws pages. Threads: %s.", threads);
    const char *dev = gpu_device_in_use();
    const char *copy = g_strcmp0(g_getenv("WEBKIT_DMABUF_RENDERER_FORCE_SHM"), "1") == 0
        ? " Finished frames are copied through memory." : "";
    return dev ? g_strdup_printf("Graphics card: in use (a page process has %s open).%s Threads: %s.",
                                 dev, copy, threads)
               : g_strdup_printf("Graphics card: switched on, but no page process has a graphics "
                                 "device open, so drawing is probably still in software. Threads: %s.",
                                 threads);
}
