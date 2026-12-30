/* For LD_PRELOAD in the broken tests. SHIM_TIME=seconds: the clock says that much more (or less).
 * SHIM_LOG=file: a line for each file opened for writing, synced to disk, renamed or deleted, to see
 * what a power cut could undo. SHIM_DIE=n (with SHIM_WHO=program, SHIM_IN=text in the path): the process
 * is killed just before its n-th change of a folder (rename, delete, new folder). cc -shared -fPIC -o broken-shim.so broken-shim.c -ldl */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define REAL(name) ((__typeof__(&name))dlsym(RTLD_NEXT, #name))

static long shift(void) { static long s; static int got; if (!got) { const char *v = getenv("SHIM_TIME"); s = v ? atol(v) : 0; got = 1; } return s; }
int clock_gettime(clockid_t c, struct timespec *t) {
    int r = syscall(SYS_clock_gettime, c, t);
    if (!r && (c == CLOCK_REALTIME || c == CLOCK_REALTIME_COARSE)) t->tv_sec += shift();
    return r;
}
time_t time(time_t *o) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); if (o) *o = t.tv_sec; return t.tv_sec; }
int gettimeofday(struct timeval *v, void *z) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); v->tv_sec = t.tv_sec; v->tv_usec = t.tv_nsec / 1000; return 0; }
/* waits until a moment of that other clock: the kernel must be told its own */
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) {
    static int (*real)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
    if (!real) real = dlvsym(RTLD_NEXT, "pthread_cond_timedwait", "GLIBC_2.3.2");
    if (!real) real = dlsym(RTLD_NEXT, "pthread_cond_timedwait");
    struct timespec u = *t, now;
    clock_gettime(CLOCK_REALTIME, &now);
    if (shift() && labs(t->tv_sec - now.tv_sec) < 90000) u.tv_sec -= shift();
    return real(c, m, &u);
}

static void say(const char *what, const char *a, const char *b) {
    const char *f = getenv("SHIM_LOG");
    if (!f) return;
    char s[4300]; int n = snprintf(s, sizeof s, "%d %s %s%s%s\n", (int)getpid(), what, a ? a : "", b ? " -> " : "", b ? b : "");
    int fd = syscall(SYS_openat, AT_FDCWD, f, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd >= 0) { if (write(fd, s, n)) {} syscall(SYS_close, fd); }
}
static const char *path_of(int fd, char *b, size_t n) {
    char p[40]; snprintf(p, sizeof p, "/proc/self/fd/%d", fd);
    ssize_t r = readlink(p, b, n - 1); b[r > 0 ? r : 0] = 0; return b;
}
static void step(const char *what, const char *a) {
    static int n; const char *die = getenv("SHIM_DIE"), *who = getenv("SHIM_WHO"), *in = getenv("SHIM_IN");
    if (!die || (who && strcmp(who, program_invocation_short_name)) || (in && !strstr(a, in))) return;
    if (++n == atoi(die)) { say("KILLED BEFORE", what, a); kill(getpid(), SIGKILL); }
}
int mkdir(const char *a, mode_t m) { step("mkdir", a); return syscall(SYS_mkdirat, AT_FDCWD, a, m); }
int rmdir(const char *a) { step("rmdir", a); return syscall(SYS_unlinkat, AT_FDCWD, a, AT_REMOVEDIR); }
int fsync(int fd) { char b[4096]; say("SYNC", path_of(fd, b, sizeof b), 0); return syscall(SYS_fsync, fd); }
int fdatasync(int fd) { char b[4096]; say("SYNC", path_of(fd, b, sizeof b), 0); return syscall(SYS_fdatasync, fd); }
int rename(const char *a, const char *b) { step("rename", a); say("RENAME", a, b); return syscall(SYS_renameat, AT_FDCWD, a, AT_FDCWD, b); }
int renameat(int x, const char *a, int y, const char *b) { step("rename", a); say("RENAME", a, b); return syscall(SYS_renameat, x, a, y, b); }
int unlink(const char *a) { step("delete", a); say("DELETE", a, 0); return syscall(SYS_unlinkat, AT_FDCWD, a, 0); }
static void opened(int fd, int flags) { if (fd >= 0 && (flags & O_ACCMODE) != O_RDONLY) { char b[4096]; path_of(fd, b, sizeof b); if (b[0] == '/' && strncmp(b, "/dev", 4) && strncmp(b, "/proc", 5)) say("WRITE", b, 0); } }
#define MODE mode_t m = 0; if (f & (O_CREAT | O_TMPFILE)) { va_list v; va_start(v, f); m = va_arg(v, mode_t); va_end(v); }
int open(const char *p, int f, ...) { MODE int fd = syscall(SYS_openat, AT_FDCWD, p, f, m); opened(fd, f); return fd; }
int open64(const char *p, int f, ...) { MODE int fd = syscall(SYS_openat, AT_FDCWD, p, f, m); opened(fd, f); return fd; }
int openat(int d, const char *p, int f, ...) { MODE int fd = syscall(SYS_openat, d, p, f, m); opened(fd, f); return fd; }
int openat64(int d, const char *p, int f, ...) { MODE int fd = syscall(SYS_openat, d, p, f, m); opened(fd, f); return fd; }
