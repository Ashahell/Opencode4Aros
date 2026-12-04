/* gnutools-shim.c - printf size letters AROS's C library does not know, for the GNU tools.
 *
 * AROS stdc/posixc printf prints "%td", "%jd" and "%hhd" literally (a probe printed
 * "t=%td j=%jd z=7 ll=8 hh=%hhd"); GNU code uses them for sizes and offsets (diff -u printed
 * "@@ -%td,%td +%td,%td @@", ls printed "%*ju"). The tools are linked with -Wl,--wrap=<fn> for
 * each function below (and the __posixc_ names posixc headers use), so their calls come here; the format is copied with t and j turned
 * into l (ptrdiff_t and intmax_t are long on x86_64) and hh dropped (the char was promoted to
 * int anyway), then the real function prints it. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FMT_MAX 4096

static const char *fix(const char *f, char *buf)
{
    const char *p = strchr(f, '%');
    if (!p || strlen(f) >= FMT_MAX) return f;
    char *o = buf;
    for (p = f; *p; ) {
        if (*p != '%') { *o++ = *p++; continue; }
        *o++ = *p++;
        if (*p == '%') { *o++ = *p++; continue; }
        while (*p && strchr("0123456789$-+ #'.*", *p)) *o++ = *p++;     /* flags, width, precision */
        if (*p == 't' || *p == 'j') { *o++ = 'l'; p++; }
        else if (p[0] == 'h' && p[1] == 'h') p += 2;
        if (*p) *o++ = *p++;
    }
    *o = 0;
    return buf;
}

int __real_vfprintf(FILE *, const char *, va_list);
int __real_vsnprintf(char *, size_t, const char *, va_list);
int __real_vsprintf(char *, const char *, va_list);
int __real_vasprintf(char **, const char *, va_list);
int __real_vdprintf(int, const char *, va_list);

int __wrap_vfprintf(FILE *s, const char *f, va_list a) { char b[FMT_MAX]; return __real_vfprintf(s, fix(f, b), a); }
int __wrap_vprintf(const char *f, va_list a) { char b[FMT_MAX]; return __real_vfprintf(stdout, fix(f, b), a); }
int __wrap_vsnprintf(char *d, size_t n, const char *f, va_list a) { char b[FMT_MAX]; return __real_vsnprintf(d, n, fix(f, b), a); }
int __wrap_vsprintf(char *d, const char *f, va_list a) { char b[FMT_MAX]; return __real_vsprintf(d, fix(f, b), a); }
int __wrap_vasprintf(char **d, const char *f, va_list a) { char b[FMT_MAX]; return __real_vasprintf(d, fix(f, b), a); }
int __wrap_vdprintf(int fd, const char *f, va_list a) { char b[FMT_MAX]; return __real_vdprintf(fd, fix(f, b), a); }

/* With posixc headers, calls name the __posixc_ entries */
int __real___posixc_vfprintf(FILE *, const char *, va_list);
int __wrap___posixc_vfprintf(FILE *s, const char *f, va_list a) { char b[FMT_MAX]; return __real___posixc_vfprintf(s, fix(f, b), a); }
int __wrap___posixc_vprintf(const char *f, va_list a) { char b[FMT_MAX]; return __real___posixc_vfprintf(stdout, fix(f, b), a); }

#define VA(call) do { va_list a; va_start(a, f); int r = call; va_end(a); return r; } while (0)
int __wrap_printf(const char *f, ...) { VA(__wrap_vfprintf(stdout, f, a)); }
int __wrap_fprintf(FILE *s, const char *f, ...) { VA(__wrap_vfprintf(s, f, a)); }
int __wrap_sprintf(char *d, const char *f, ...) { VA(__wrap_vsprintf(d, f, a)); }
int __wrap_snprintf(char *d, size_t n, const char *f, ...) { VA(__wrap_vsnprintf(d, n, f, a)); }
int __wrap_asprintf(char **d, const char *f, ...) { VA(__wrap_vasprintf(d, f, a)); }
int __wrap_dprintf(int fd, const char *f, ...) { VA(__wrap_vdprintf(fd, f, a)); }
int __wrap___posixc_printf(const char *f, ...) { VA(__wrap___posixc_vfprintf(stdout, f, a)); }
int __wrap___posixc_fprintf(FILE *s, const char *f, ...) { VA(__wrap___posixc_vfprintf(s, f, a)); }

/* getrandom for gnulib's temporary file names (patch, sort, mktemp, sed -i). AROS has none and
 * gnulib's own one reads /dev/urandom, which posixc turns into volume "dev:": an "insert
 * volume" requester that stops the shell. Not for cryptography: time, task and a counter,
 * stirred with splitmix64. Configure is told getrandom exists (ac_cv_func_getrandom=yes). */
#include <proto/exec.h>
#include <sys/time.h>
#include <sys/types.h>
ssize_t getrandom(void *buf, size_t n, unsigned int flags)
{
    static unsigned long long s;
    struct timeval tv;
    (void)flags;
    gettimeofday(&tv, NULL);
    s += ((unsigned long long)tv.tv_sec << 20) ^ (unsigned long long)tv.tv_usec
       ^ (unsigned long long)(IPTR)FindTask(NULL) ^ 0x9E3779B97F4A7C15ULL;
    unsigned char *o = buf;
    for (size_t i = 0; i < n; i++) {
        if (i % 8 == 0) {
            s += 0x9E3779B97F4A7C15ULL;
        }
        unsigned long long z = s + i / 8 * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        z ^= z >> 31;
        o[i] = (unsigned char)(z >> (8 * (i % 8)));
    }
    return (ssize_t)n;
}

/* No "insert volume" requesters: GNU code probes POSIX paths (/dev/urandom, /proc/...) that
 * posixc turns into volumes "dev:" and "proc:", and a requester stops the program until someone
 * clicks it (xargs waited on "proc"). This program entry turns requesters off for the program's
 * process and puts the old setting back when it ends (sh may run a tool in its own process). */
#include <aros/symbolsets.h>
#include <dos/dosextens.h>
void ___startup_entries_next(struct ExecBase *);
void __gnushim_norequesters(struct ExecBase *sysbase)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;
    ___startup_entries_next(sysbase);
    me->pr_WindowPtr = old;
}
ADD2SET(__gnushim_norequesters, PROGRAM_ENTRIES, -6);

/* Child commands for xargs and find -exec (ci/patches/findutils-4.11.0-oc-spawn.diff). Their
 * vfork() child faults at PC 0 on the Dell's SMP kernel, and xargs' close-on-exec pipe never
 * closed on AROS, so xargs waited forever. The command runs through the shell with SystemTags,
 * synchronously, like the native gcc driver's: the first word is the program (a POSIX path
 * "/VOL/x" becomes "VOL:x"), the other words are quoted, and the shell cuts lines at about 512
 * bytes, so a longer command fails with E2BIG (xargs then passes fewer arguments). The child
 * gets this process's stdout and stderr, and NIL: as stdin when nil_input is set. Returns the
 * exit code, or -1 with errno set. */
#include <dos/dostags.h>
#include <errno.h>
#include <proto/dos.h>
#define SPAWN_LINE 480
int __gnushim_spawnvp(char *const argv[], int nil_input)
{
    char line[SPAWN_LINE + 8];
    size_t n = 0;
    const char *p = argv[0];
    if (!p || !*p) { errno = ENOENT; return -1; }
    if (p[0] == '.' && p[1] == '/') p += 2;
    if (p[0] == '/') {                                   /* /VOL/rest -> VOL:rest */
        p++;
        while (*p && *p != '/' && n < SPAWN_LINE) line[n++] = *p++;
        if (n < SPAWN_LINE) line[n++] = ':';
        if (*p == '/') p++;
    }
    while (*p && n < SPAWN_LINE) line[n++] = *p++;
    for (int i = 1; argv[i]; i++) {
        if (n + 3 > SPAWN_LINE) { errno = E2BIG; return -1; }
        line[n++] = ' ';
        line[n++] = '"';
        for (const char *c = argv[i]; *c; c++) {
            if (n + 3 > SPAWN_LINE) { errno = E2BIG; return -1; }
            if (*c == '"' || *c == '*') { line[n++] = '*'; line[n++] = *c; }
            else if (*c == '\n') { line[n++] = '*'; line[n++] = 'N'; }
            else line[n++] = *c;
        }
        line[n++] = '"';
    }
    if (n >= SPAWN_LINE) { errno = E2BIG; return -1; }
    line[n] = 0;
    fflush(stdout);
    fflush(stderr);
    BPTR in = nil_input ? Open("NIL:", MODE_OLDFILE) : BNULL;
    struct Process *me = (struct Process *)FindTask(NULL);
    LONG rc = in ? SystemTags(line, SYS_Input, (IPTR)in, SYS_Error, (IPTR)me->pr_CES, TAG_END)
                 : SystemTags(line, SYS_Error, (IPTR)me->pr_CES, TAG_END);
    if (in) Close(in);
    if (rc == -1) { errno = ENOENT; return -1; }
    return (int)(rc & 0xff);
}
