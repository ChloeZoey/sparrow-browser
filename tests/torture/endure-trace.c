/* What is allocated in a stretch of time and still there at its end, with the way it was asked for.
 * LD_PRELOAD=endure-trace.so ENDURE_TRACE=dir: "touch dir/from" starts noting allocations of that
 * process, "touch dir/to" writes those still there to dir/trace.PID, biggest places first, and stops.
 * gcc -O1 -g -shared -fPIC -o endure-trace.so endure-trace.c -ldl -lpthread */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#define DEEP 28
#define SLOTS (1 << 20)
typedef struct { void *p; uint32_t size, n; void *at[DEEP]; } A;
static A *tab; static volatile int on; static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static __thread int inside;
extern void *__libc_malloc(size_t); extern void __libc_free(void *); extern void *__libc_calloc(size_t, size_t); extern void *__libc_realloc(void *, size_t); extern void *__libc_memalign(size_t, size_t);
static size_t h(void *p) { uint64_t x = (uintptr_t)p >> 4; x *= 0x9E3779B97F4A7C15ull; return x >> 44; }
static void put(void *p, size_t n) {
    if (!on || !p || inside) return;
    inside = 1; void *b[DEEP + 2]; int k = backtrace(b, DEEP + 2) - 2; if (k < 0) k = 0;
    pthread_mutex_lock(&mu);
    size_t i = h(p); for (int t = 0; t < 4096; t++, i = (i + 1) % SLOTS) if (!tab[i].p || tab[i].p == p || tab[i].p == (void *)1) { tab[i].p = p; tab[i].size = n; tab[i].n = k; memcpy(tab[i].at, b + 2, k * sizeof(void *)); break; }
    pthread_mutex_unlock(&mu); inside = 0;
}
static void drop(void *p) {
    if (!on || !p || inside) return;
    inside = 1; pthread_mutex_lock(&mu);
    size_t i = h(p); for (int t = 0; t < 4096 && tab[i].p; t++, i = (i + 1) % SLOTS) if (tab[i].p == p) { tab[i].p = (void *)1; break; }
    pthread_mutex_unlock(&mu); inside = 0;
}
void *malloc(size_t n) { void *p = __libc_malloc(n); put(p, n); return p; }
void free(void *p) { drop(p); __libc_free(p); }
void *calloc(size_t a, size_t b) { void *p = __libc_calloc(a, b); put(p, a * b); return p; }
void *realloc(void *o, size_t n) { drop(o); void *p = __libc_realloc(o, n); put(p, n); return p; }
void *memalign(size_t a, size_t n) { void *p = __libc_memalign(a, n); put(p, n); return p; }
void *aligned_alloc(size_t a, size_t n) { return memalign(a, n); }
int posix_memalign(void **o, size_t a, size_t n) { void *p = memalign(a, n); if (!p) return 12; *o = p; return 0; }
static int cmp(const void *a, const void *b) { const A *x = a, *y = b; int n = x->n < y->n ? x->n : y->n, c = memcmp(x->at, y->at, n * sizeof(void *)); return c ? c : (int)x->n - (int)y->n; }
typedef struct { A *a; size_t bytes, count; } G; static int big(const void *a, const void *b) { const G *x = a, *y = b; return x->bytes < y->bytes ? 1 : x->bytes > y->bytes ? -1 : 0; }
static void dump(const char *dir) {
    char f[512]; snprintf(f, sizeof f, "%s/trace.%d", dir, getpid()); FILE *o = fopen(f, "w"); if (!o) return;
    size_t n = 0; for (size_t i = 0; i < SLOTS; i++) if (tab[i].p > (void *)1) tab[n++] = tab[i];
    qsort(tab, n, sizeof(A), cmp); G *g = __libc_calloc(n + 1, sizeof(G)); size_t m = 0, all = 0;
    for (size_t i = 0; i < n; i++) { if (!i || cmp(&tab[i - 1], &tab[i])) g[m++].a = &tab[i]; g[m - 1].bytes += tab[i].size; g[m - 1].count++; all += tab[i].size; }
    qsort(g, m, sizeof(G), big); fprintf(o, "%zu bytes in %zu pieces, %zu places\n", all, n, m);
    for (size_t i = 0; i < m; i++) { fprintf(o, "\n%zu bytes in %zu pieces\n", g[i].bytes, g[i].count);
        for (uint32_t k = 0; k < g[i].a->n; k++) { Dl_info d; void *p = g[i].a->at[k]; if (dladdr(p, &d) && d.dli_fname) { const char *s = strrchr(d.dli_fname, '/'); fprintf(o, "   %s %s+0x%lx\n", s ? s + 1 : d.dli_fname, d.dli_sname ? d.dli_sname : "?", (unsigned long)((char *)p - (char *)(d.dli_sname ? d.dli_saddr : d.dli_fbase))); } } }
    fclose(o);
}
static void *watch(void *d) { char a[512], b[512]; snprintf(a, sizeof a, "%s/from", (char *)d); snprintf(b, sizeof b, "%s/to", (char *)d); inside = 1;
    for (;;) { usleep(100000); if (!on && access(a, F_OK) == 0) { void *x[2]; backtrace(x, 2); tab = __libc_calloc(SLOTS, sizeof(A)); __sync_synchronize(); on = 1; unlink(a); }
        if (on && access(b, F_OK) == 0) { on = 0; usleep(200000); dump(d); unlink(b); } } return 0; }
__attribute__((constructor)) static void begin(void) { char *d = getenv("ENDURE_TRACE"); char c[64] = ""; FILE *f = fopen("/proc/self/comm", "r"); if (f) { if (!fgets(c, sizeof c, f)) c[0] = 0; fclose(f); }
    if (!d || (strncmp(c, "sparrow", 7) && strncmp(c, "endure", 6))) return; pthread_t t; pthread_create(&t, 0, watch, strdup(d)); }
