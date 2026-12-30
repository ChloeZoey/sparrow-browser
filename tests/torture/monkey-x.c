/* Helper of monkey.py: looks at the windows of the virtual screen, so that the driver need not start
 * a program for each look. Reads commands from its input:
 *   list        one line per visible Sparrow window, lowest first: id x y width height kind title
 *               (kind: w window, m menu or other window without a frame), then "."
 *   ping MS     asks each of Sparrow's windows for a sign of life (the desktop's _NET_WM_PING, which GTK
 *               answers from its main loop): "alive N" in milliseconds, "HANG", or "none" without a window */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Display *d;
static Atom ping, protocols, state, name_atom, utf8;

static int ignore(Display *x, XErrorEvent *e) { (void)x; (void)e; return 0; }
static long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

/* the window itself, or the one inside a window manager's frame */
static Window client(Window w, int deep) {
    XClassHint c = { 0 };
    if (XGetClassHint(d, w, &c)) {
        int ours = c.res_name && !strcasecmp(c.res_name, "sparrow");
        if (c.res_name) XFree(c.res_name);
        if (c.res_class) XFree(c.res_class);
        return ours ? w : None;
    }
    Window r, p, *kid = NULL, found = None;
    unsigned n = 0;
    if (deep && XQueryTree(d, w, &r, &p, &kid, &n))
        for (unsigned i = 0; i < n && !found; i++) found = client(kid[i], deep - 1);
    if (kid) XFree(kid);
    return found;
}

static int windows(Window *out, int most, int print) {
    Window root = DefaultRootWindow(d), r, p, *kid = NULL;
    unsigned n = 0;
    int got = 0;
    if (!XQueryTree(d, root, &r, &p, &kid, &n)) return 0;
    for (unsigned i = 0; i < n && got < most; i++) {
        XWindowAttributes a;
        if (!XGetWindowAttributes(d, kid[i], &a) || a.map_state != IsViewable) continue;
        Window w = client(kid[i], 2), child;
        if (!w || !XGetWindowAttributes(d, w, &a) || a.map_state != IsViewable || a.width < 3) continue;
        int x, y;
        XTranslateCoordinates(d, w, root, 0, 0, &x, &y, &child);
        out[got++] = w;
        if (!print) continue;
        Atom type; int fmt; unsigned long len = 0, left; unsigned char *s = NULL;
        XGetWindowProperty(d, w, name_atom, 0, 60, False, utf8, &type, &fmt, &len, &left, &s);
        for (unsigned long k = 0; s && k < len; k++) if (s[k] < 32) s[k] = ' ';
        printf("%lu %d %d %d %d %c %s\n", w, x, y, a.width, a.height, a.override_redirect ? 'm' : 'w', s ? (char *)s : "");
        if (s) XFree(s);
    }
    if (kid) XFree(kid);
    return got;
}

static void do_ping(long limit) {
    Window w[64], root = DefaultRootWindow(d);
    int n = windows(w, 64, 0), sent = 0;
    long start = now();
    static long serial;
    serial++;
    for (int i = 0; i < n; i++) {
        XWindowAttributes a;
        if (!XGetWindowAttributes(d, w[i], &a) || a.override_redirect) continue;
        XEvent e = { 0 };
        e.xclient.type = ClientMessage; e.xclient.window = w[i]; e.xclient.message_type = protocols;
        e.xclient.format = 32; e.xclient.data.l[0] = ping; e.xclient.data.l[1] = serial; e.xclient.data.l[2] = w[i];
        XSendEvent(d, w[i], False, NoEventMask, &e);
        sent++;
    }
    XFlush(d);
    if (!sent) { puts("none"); return; }
    while (now() - start < limit) {                 /* one answer is enough: they have one main loop */
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == ping && e.xclient.data.l[1] == serial) {
                printf("alive %ld\n", now() - start);
                return;
            }
        }
        struct pollfd f = { ConnectionNumber(d), POLLIN, 0 };
        poll(&f, 1, 50);
    }
    puts("HANG");
    (void)root;
}

int main(void) {
    char line[200];
    Window w[64];
    if (!(d = XOpenDisplay(NULL))) return 1;
    XSetErrorHandler(ignore);
    ping = XInternAtom(d, "_NET_WM_PING", False);
    protocols = XInternAtom(d, "WM_PROTOCOLS", False);
    state = XInternAtom(d, "WM_STATE", False);
    name_atom = XInternAtom(d, "_NET_WM_NAME", False);
    utf8 = XInternAtom(d, "UTF8_STRING", False);
    XSelectInput(d, DefaultRootWindow(d), SubstructureNotifyMask);
    (void)state;
    while (fgets(line, sizeof line, stdin)) {
        if (!strncmp(line, "list", 4)) { windows(w, 64, 1); puts("."); }
        else if (!strncmp(line, "ping", 4)) do_ping(atol(line + 4));
        fflush(stdout);
    }
    return 0;
}
