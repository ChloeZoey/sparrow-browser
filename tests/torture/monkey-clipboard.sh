#!/bin/bash
# At its end GTK hands copied text to the desktop's clipboard manager and waits for it, up to 10 s, with
# the main loop running: what Sparrow left behind (timers, windows that do not go with the main one) still
# works in that time, on widgets that are gone. A manager that takes WAIT milliseconds (default 7000; real
# ones take that long only on a busy computer) makes it visible.
. "$(dirname "$0")/monkey-aim.sh"
MANAGER='
cat > /tmp/clip.c <<X
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
static int quiet(Display *d, XErrorEvent *e) { return 0; }
int main(int n, char **v) {                 /* answers a request to save the clipboard, late */
    XSetErrorHandler(quiet); Display *d = XOpenDisplay(NULL); Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
    Atom sel = XInternAtom(d, "CLIPBOARD_MANAGER", False); XEvent e;
    XSetSelectionOwner(d, sel, w, CurrentTime); XFlush(d);
    for (;;) {
        XNextEvent(d, &e);
        if (e.type != SelectionRequest) continue;
        XEvent r = { 0 }; char *t = XGetAtomName(d, e.xselectionrequest.target);
        fprintf(stderr, "clipboard manager: asked for %s\n", t);
        usleep(atoi(v[1]) * 1000);
        r.xselection.type = SelectionNotify; r.xselection.requestor = e.xselectionrequest.requestor;
        r.xselection.selection = sel; r.xselection.target = e.xselectionrequest.target;
        r.xselection.property = e.xselectionrequest.property; r.xselection.time = e.xselectionrequest.time;
        XSendEvent(d, r.xselection.requestor, False, 0, &r); XFlush(d);
    }
}
X
gcc /tmp/clip.c -o /tmp/clip $(pkg-config --cflags --libs x11) && /tmp/clip '"${WAIT:-7000}"' & sleep 1.5
copy() { click 500 37; sleep .3; key ctrl+a; key ctrl+c; sleep .3; key Escape; }
'
aim clipboard "$MANAGER"'
fresh; copy; ending "copied text, nothing else"
fresh; copy; key shift+Escape; win "How Sparrow"; ending "copied text, status window open"
fresh; key ctrl+t; sleep .5; key ctrl+t; sleep .5; key ctrl+1; sleep .5; copy; click 125 126; at "$" 400 165; sleep 2; shot down; ending "copied text, a download running"
fresh http://127.0.0.1:8000/slow; copy; ending "copied text, page loading"
fresh "http://127.0.0.1:8000/title"; copy; ending "copied text, page changing its title"
fresh; copy; settings 9; ending "copied text, settings open"
kill %/tmp/clip 2>/dev/null
'
