#!/bin/bash
# Proves that what the monkey looks for would be seen: a tiny program built like sparrow-asan makes
# each kind of fault, and `verdict` has to name them all. tests/torture/monkey-check.sh
. "$(dirname "$0")/cage.sh"
BIN=$TT/asan/sparrow-asan cage 640 480 monkey-check '
mkdir -p /tmp/c && cd /tmp/c
cat > sparrow-fault.c <<X
#include <gtk/gtk.h>
#include <stdlib.h>
static int *p; __attribute__((noinline)) static int late(void) { return p[1]; }
static gboolean fire(gpointer d) { free(d); return FALSE; }
int main(int c, char **v) {
    gtk_init(&c, &v);
    p = malloc(40); free(p); int a = late();
    int *q = malloc(4); g_idle_add(fire, q); g_idle_add(fire, q);
    while (g_main_context_iteration(NULL, FALSE));
    GtkWidget *w = gtk_window_new(0); g_object_ref_sink(w); gtk_widget_destroy(w); g_object_unref(w); g_object_unref(w); gtk_widget_show(w);
    gtk_widget_show(NULL);
    volatile int big = 2147483647; big += c;
    p = malloc(77); p = NULL;
    return (a + big) == 12345;
}
X
gcc -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fsanitize-recover=address,undefined $(pkg-config --cflags gtk+-3.0) sparrow-fault.c -o sparrow-fault $(pkg-config --libs gtk+-3.0) || exit 1
./sparrow-fault >>$P/log 2>&1; echo "ended with $?"; ASAN_OPTIONS=$ASAN_OPTIONS:max_free_fill_size=100000 ./sparrow-fault >>$P/log2 2>&1; echo "with freed memory overwritten: ended with $?"
SPARROW=$$; LINES_SHOWN=30 verdict
for want in heap-use-after-free attempting; do grep -qs "$want" $P/asan* && echo "seen: $want" || echo "MISSED: $want"; done
grep -qs "signed integer overflow" $P/ubsan* $P/log && echo "seen: overflow" || echo "MISSED: overflow"
grep -qs CRITICAL $P/log && echo "seen: critical" || echo "MISSED: critical"
'
