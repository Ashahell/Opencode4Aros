/* oc_mproc.c - processes for the machine worker; see oc_mproc.h. */
#include "oc_mproc.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int err; size_t end; } run;   /* output bytes up to `end` came on stderr (err=1) or stdout */

struct oc_mproc {
    long           pid;
    unsigned char *out;
    size_t         len, cap;
    run           *runs;
    int            nruns, capruns;
    int            exited;   /* the process is gone */
    int            drained;  /* and its output is all read */
    int            code;
    char           signal[16];
    int            tofile;   /* output goes to a file the home named: only counted here */
    long           lines;
    char           outerr[80];
#ifdef __AROS__
    struct job    *job;
    void          *rfh;      /* BPTR: our read handle on the output file */
    void          *wpipe;    /* BPTR: our end of the stdin pipe */
    char           outpath[1024];
#else
    int            fd_out, fd_err, fd_in, fd_file;
#endif
};

/* output that is already in (AROS) or goes to (host) the output file */
static void count(oc_mproc *p, const unsigned char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) if (b[i] == '\n') p->lines++;
    p->len += n;
}

static int keep(oc_mproc *p, int err, const unsigned char *b, size_t n)
{
    if (!n) return 0;
    if (p->len + n > p->cap) {
        size_t c = p->cap ? p->cap : 4096;
        while (c < p->len + n) c *= 2;
        unsigned char *o = realloc(p->out, c);
        if (!o) return -1;
        p->out = o;
        p->cap = c;
    }
    memcpy(p->out + p->len, b, n);
    p->len += n;
    if (p->nruns && p->runs[p->nruns - 1].err == err) { p->runs[p->nruns - 1].end = p->len; return 0; }
    if (p->nruns == p->capruns) {
        int c = p->capruns ? p->capruns * 2 : 16;
        run *r = realloc(p->runs, (size_t)c * sizeof *r);
        if (!r) return -1;
        p->runs = r;
        p->capruns = c;
    }
    p->runs[p->nruns].err = err;
    p->runs[p->nruns++].end = p->len;
    return 0;
}

long   oc_mproc_pid(const oc_mproc *p) { return p->pid; }
int    oc_mproc_running(const oc_mproc *p) { return !(p->exited && p->drained); }
size_t oc_mproc_bytes(const oc_mproc *p) { return p->len; }
long   oc_mproc_lines(const oc_mproc *p) { return p->tofile ? p->lines : -1; }
const char *oc_mproc_outerror(const oc_mproc *p) { return p->outerr[0] ? p->outerr : NULL; }

#ifdef OC_BLOOD
/* The decisions are in Blood under OC_BLOOD (blood/bp.blood +
 * glue_mproc.c); the C side packs the runs and owns the buffers. */
int oc_mproc_code_decision(int has_signal, int code);
int oc_mproc_output_decision(const unsigned char *packed, size_t packed_len,
                             size_t total, int tofile, size_t from, size_t max,
                             int *is_err, size_t *n);
int oc_mproc_poll_decision(int wait_kind, int sig, int waited, int drained_changed,
                           int exited, int drained, int code, int fd_out, int fd_err,
                           int *changed, int *exited_out, int *drained_out, int *code_out, int *signal_out);
int oc_mproc_kill_signal(const char *name);

int oc_mproc_code(const oc_mproc *p, const char **signal)
{
    if (signal) *signal = p->signal[0] ? p->signal : NULL;
    return oc_mproc_code_decision(p->signal[0] != 0, p->code);
}

size_t oc_mproc_output(const oc_mproc *p, size_t from, size_t max, const char **stream, const unsigned char **data)
{
    if (p->tofile || from >= p->len) return 0;
    unsigned char *packed = malloc(4 + (size_t)p->nruns * 9);
    if (!packed) return 0;
    packed[0] = (unsigned char)p->nruns;
    packed[1] = (unsigned char)(p->nruns >> 8);
    packed[2] = (unsigned char)(p->nruns >> 16);
    packed[3] = (unsigned char)(p->nruns >> 24);
    for (int i = 0; i < p->nruns; i++) {
        unsigned char *q = packed + 4 + (size_t)i * 9;
        q[0] = p->runs[i].err ? 1 : 0;
        for (int k = 0; k < 8; k++) q[1 + k] = (unsigned char)(p->runs[i].end >> (8 * k));
    }
    int is_err = 0;
    size_t n = 0;
    int rc = oc_mproc_output_decision(packed, 4 + (size_t)p->nruns * 9,
                                      p->len, p->tofile, from, max, &is_err, &n);
    free(packed);
    if (rc != 0 || !n) return 0;
    *stream = is_err ? "stderr" : "stdout";
    *data = p->out + from;
    return n;
}
#else
int oc_mproc_code(const oc_mproc *p, const char **signal)
{
    if (signal) *signal = p->signal[0] ? p->signal : NULL;
    return p->signal[0] ? -1 : p->code;
}

size_t oc_mproc_output(const oc_mproc *p, size_t from, size_t max, const char **stream, const unsigned char **data)
{
    if (p->tofile || from >= p->len) return 0;
    size_t start = 0;
    for (int i = 0; i < p->nruns; i++) {
        if (from < p->runs[i].end) {
            size_t n = p->runs[i].end - from;
            if (n > max) n = max;
            *stream = p->runs[i].err ? "stderr" : "stdout";
            *data = p->out + from;
            return n;
        }
        start = p->runs[i].end;
    }
    (void)start;
    return 0;
}
#endif

/* AROS Shell quoting: "..." with *" and ** inside. In Blood under
 * OC_BLOOD (blood/bp.blood + glue_mproc.c). */
#ifndef OC_BLOOD
int oc_mproc_cmdline(const char *shell, const json_t *argv, char *out, size_t n)
{
    size_t na = json_array_size(argv), w = 0;
    if (!na) return -1;
    const char *a0 = json_string_value(json_array_get(argv, 0));
    if (na == 3 && shell && a0 && !strcmp(a0, shell) && json_string_value(json_array_get(argv, 1))
        && !strcmp(json_string_value(json_array_get(argv, 1)), "-c")) {
        const char *line = json_string_value(json_array_get(argv, 2));
        if (!line || strlen(line) + 1 > n) return -1;
        strcpy(out, line);
        return 0;
    }
    out[0] = 0;
    for (size_t i = 0; i < na; i++) {
        const char *s = json_string_value(json_array_get(argv, i));
        if (!s) return -1;
        int plain = *s && !strpbrk(s, " \t\"*;<>|`\n");
        if (w + 2 > n) return -1;
        if (i) out[w++] = ' ';
        if (!plain) out[w++] = '"';
        for (; *s; s++) {
            if (w + 4 > n) return -1;
            if (!plain && (*s == '"' || *s == '*')) out[w++] = '*';
            if (!plain && *s == '\n') { out[w++] = '*'; out[w++] = 'n'; continue; }
            out[w++] = *s;
        }
        if (!plain) out[w++] = '"';
        out[w] = 0;
    }
    return 0;
}
#endif /* OC_BLOOD */

#ifndef __AROS__
/* ---------------------------------------------------------------- host: fork/exec */
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

oc_mproc *oc_mproc_start(const oc_mfs_cfg *c, const char *shell, const json_t *argv, const char *cwd,
                         const json_t *env, int want_stdin, const char *outfile, char *err, size_t errn)
{
    (void)shell;
    char dir[1024];
    struct stat st;
    size_t na = json_array_size(argv);
    if (!na) { snprintf(err, errn, "empty argv"); return NULL; }
    if (oc_mfs_native(c, cwd, dir, sizeof dir)) { snprintf(err, errn, "%s: path has no native form", cwd ? cwd : "?"); return NULL; }
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) { snprintf(err, errn, "%s: no such directory", cwd); return NULL; }
    int po[2], pe[2], pi[2] = { -1, -1 };
    if (pipe(po)) { snprintf(err, errn, "pipe: %s", strerror(errno)); return NULL; }
    if (pipe(pe)) { close(po[0]); close(po[1]); snprintf(err, errn, "pipe: %s", strerror(errno)); return NULL; }
    if (want_stdin && pipe(pi)) { close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); snprintf(err, errn, "pipe"); return NULL; }
    int ff = -1;
    if (outfile) {
        char path[1024];
        if (!oc_mfs_create(c, outfile, path, sizeof path, err, errn) && (ff = open(path, O_WRONLY | O_APPEND | O_CLOEXEC)) < 0)
            snprintf(err, errn, "%s: %s", outfile, strerror(errno));
        if (ff < 0) {
            close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
            if (want_stdin) { close(pi[0]); close(pi[1]); }
            return NULL;
        }
    }
    char **av = calloc(na + 1, sizeof *av);
    for (size_t i = 0; i < na; i++) av[i] = (char *)json_string_value(json_array_get(argv, i));
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        int in = want_stdin ? pi[0] : open("/dev/null", O_RDONLY);
        dup2(in, 0);
        dup2(po[1], 1);
        dup2(outfile ? po[1] : pe[1], 2);   /* one pipe keeps the order in a file */
        for (int fd = 3; fd < 256; fd++) close(fd);
        const char *k;
        json_t *v;
        json_object_foreach((json_t *)env, k, v) if (json_is_string(v)) setenv(k, json_string_value(v), 1);
        if (chdir(dir)) _exit(126);
        execvp(av[0], av);
        dprintf(2, "%s: %s\n", av[0], strerror(errno));
        _exit(127);
    }
    free(av);
    close(po[1]);
    close(pe[1]);
    if (want_stdin) close(pi[0]);
    if (pid < 0) {
        close(po[0]); close(pe[0]); if (want_stdin) close(pi[1]); if (ff >= 0) close(ff);
        snprintf(err, errn, "fork: %s", strerror(errno));
        return NULL;
    }
    oc_mproc *p = calloc(1, sizeof *p);
    p->pid = pid;
    p->fd_out = po[0];
    p->fd_err = pe[0];
    p->fd_in = want_stdin ? pi[1] : -1;
    p->fd_file = ff;
    p->tofile = outfile != NULL;
    fcntl(p->fd_out, F_SETFL, O_NONBLOCK);
    fcntl(p->fd_err, F_SETFL, O_NONBLOCK);
    if (p->fd_in >= 0) fcntl(p->fd_in, F_SETFD, FD_CLOEXEC);
    fcntl(p->fd_out, F_SETFD, FD_CLOEXEC);
    fcntl(p->fd_err, F_SETFD, FD_CLOEXEC);
    return p;
}

static void to_file(oc_mproc *p, const unsigned char *b, size_t n)
{
    while (n && !p->outerr[0]) {   /* after a failure the process runs on and its output is dropped */
        ssize_t w = write(p->fd_file, b, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) { snprintf(p->outerr, sizeof p->outerr, "%s", strerror(errno)); return; }
        count(p, b, (size_t)w);
        b += w;
        n -= (size_t)w;
    }
}

static int drain(oc_mproc *p, int *fd, int errs)
{
    unsigned char b[16384];
    int changed = 0;
    while (*fd >= 0) {
        ssize_t r = read(*fd, b, sizeof b);
        if (r > 0) { if (p->tofile) to_file(p, b, (size_t)r); else keep(p, errs, b, (size_t)r); changed = 1; continue; }
        if (r < 0 && (errno == EAGAIN || errno == EINTR)) break;
        close(*fd);
        *fd = -1;
        changed = 1;
    }
    return changed;
}

#ifdef OC_BLOOD
void oc_mproc_signame(int s, char *buf, size_t n);
static const char *signame(int s)
{
    static char b[16];
    oc_mproc_signame(s, b, sizeof b);
    return b;
}
#else
static const char *signame(int s)
{
    switch (s) {
    case SIGTERM: return "SIGTERM";
    case SIGKILL: return "SIGKILL";
    case SIGINT: return "SIGINT";
    case SIGHUP: return "SIGHUP";
    case SIGPIPE: return "SIGPIPE";
    case SIGSEGV: return "SIGSEGV";
    case SIGABRT: return "SIGABRT";
    default: return "SIGTERM";
    }
}
#endif

#ifdef OC_BLOOD
int oc_mproc_poll(oc_mproc *p)
{
    int changed = drain(p, &p->fd_out, 0) | drain(p, &p->fd_err, 1);
    int wait_kind = 0, sig = 0, code = 0;
    if (!p->exited) {
        int status;
        if (waitpid((pid_t)p->pid, &status, WNOHANG) == (pid_t)p->pid) {
            if (WIFSIGNALED(status)) { wait_kind = 1; sig = WTERMSIG(status); }
            else { wait_kind = 2; code = WEXITSTATUS(status); }
        }
    }
    int ex = p->exited, dr = p->drained, c = p->code, s = -1, ch = changed;
    if (oc_mproc_poll_decision(wait_kind, sig, code, changed, p->exited, p->drained,
                               p->code, p->fd_out, p->fd_err, &ch, &ex, &dr, &c, &s) == 0) {
        p->exited = ex;
        p->drained = dr;
        p->code = c;
        if (s >= 0) snprintf(p->signal, sizeof p->signal, "%s", signame(s));
        changed = ch;
    }
    return changed;
}
#else
int oc_mproc_poll(oc_mproc *p)
{
    int changed = drain(p, &p->fd_out, 0) | drain(p, &p->fd_err, 1);
    if (!p->exited) {
        int status;
        if (waitpid((pid_t)p->pid, &status, WNOHANG) == (pid_t)p->pid) {
            p->exited = 1;
            if (WIFSIGNALED(status)) snprintf(p->signal, sizeof p->signal, "%s", signame(WTERMSIG(status)));
            else p->code = WEXITSTATUS(status);
            changed = 1;
        }
    }
    if (p->exited && !p->drained && p->fd_out < 0 && p->fd_err < 0) { p->drained = 1; changed = 1; }
    return changed;
}
#endif

int oc_mproc_stdin(oc_mproc *p, const unsigned char *data, size_t n)
{
    if (p->fd_in < 0) return -1;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(p->fd_in, data + off, n - off);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

int oc_mproc_stdin_close(oc_mproc *p)
{
    if (p->fd_in < 0) return -1;
    close(p->fd_in);
    p->fd_in = -1;
    return 0;
}

#ifdef OC_BLOOD
int oc_mproc_kill(oc_mproc *p, const char *signal)
{
    if (p->exited) return 0;
    int which = oc_mproc_kill_signal(signal);
    int s = which == 1 ? SIGKILL : which == 2 ? SIGINT : SIGTERM;
    return kill(-(pid_t)p->pid, s) && kill((pid_t)p->pid, s) ? -1 : 0;
}
#else
int oc_mproc_kill(oc_mproc *p, const char *signal)
{
    if (p->exited) return 0;
    int s = !strcmp(signal, "SIGKILL") ? SIGKILL : !strcmp(signal, "SIGINT") ? SIGINT : SIGTERM;
    return kill(-(pid_t)p->pid, s) && kill((pid_t)p->pid, s) ? -1 : 0;
}
#endif

void oc_mproc_free(oc_mproc *p)
{
    if (!p) return;
    if (!p->exited) {
        kill(-(pid_t)p->pid, SIGKILL);
        waitpid((pid_t)p->pid, NULL, 0);
    }
    if (p->fd_out >= 0) close(p->fd_out);
    if (p->fd_err >= 0) close(p->fd_err);
    if (p->fd_in >= 0) close(p->fd_in);
    if (p->fd_file >= 0) close(p->fd_file);
    free(p->out);
    free(p->runs);
    free(p);
}

#else
/* ---------------------------------------------------------------- AROS: SystemTags in a runner process */
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <proto/exec.h>

struct job {
    char          *cmd;
    BPTR           dir;          /* a lock the runner hands to the shell */
    char           outpath[1024], pipepath[64];
    int            want_stdin;
    char         **env;          /* name, value, name, value, ..., NULL: the runner calls dos.library only */
    BPTR           outfh;        /* the shell's output: how a kill finds the shell process */
    volatile LONG  rc;
    volatile int   started, done;
};

static long next_pid = 1;

static void free_job(struct job *j)
{
    for (char **e = j->env; e && *e; e++) free(*e);
    free(j->env);
    free(j->cmd);
    free(j);
}

/* The GNU tools (ci/gnutools-build.sh) live in Developer:bin, which the default path lists after
 * C: and SYS:System: "find" then ran SYS:System/Find, a window that waits for a click, and
 * "sort", "date", "dir", "touch" ran the AROS commands. The runner has its own CLI (a copy of the
 * worker's path) and puts Developer:bin first, as "Path Developer:bin HEAD" would; the shell
 * SystemTags starts copies that path. Shell built-ins (Echo, Cut, CD, If...) still come first. */
static void gnu_path_first(void)
{
    struct CommandLineInterface *cli = Cli();
    if (!cli) return;
    BPTR lk = Lock((CONST_STRPTR)"Developer:bin", SHARED_LOCK);
    if (!lk) return;
    BPTR *pe = AllocVec(2 * sizeof(BPTR), MEMF_ANY);   /* { next, lock }, freed with the CLI */
    if (!pe) { UnLock(lk); return; }
    pe[0] = cli->cli_CommandDir;
    pe[1] = lk;
    cli->cli_CommandDir = MKBADDR(pe);
}

static void runner(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    struct job *j = (struct job *)me->pr_Task.tc_UserData;
    gnu_path_first();
    for (char **e = j->env; e && e[0] && e[1]; e += 2) SetVar((CONST_STRPTR)e[0], (CONST_STRPTR)e[1], -1, GVF_LOCAL_ONLY);
    BPTR out = Open((CONST_STRPTR)j->outpath, MODE_READWRITE);
    BPTR in = Open((CONST_STRPTR)(j->want_stdin ? j->pipepath : "NIL:"), MODE_OLDFILE);
    LONG rc = -1;
    if (out && in) {
        j->outfh = out;
        j->started = 1;
        rc = SystemTags((CONST_STRPTR)j->cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Error, (IPTR)out,
                        NP_CurrentDir, (IPTR)j->dir, NP_StackSize, 65536, TAG_END);
        if (rc == -1) UnLock(j->dir);   /* not started: the lock was not handed over */
    } else {
        j->started = 1;
        UnLock(j->dir);
    }
    if (in) Close(in);
    if (out) Close(out);
    j->rc = rc;
    j->done = 1;   /* last: the worker may free the job from here on */
}

oc_mproc *oc_mproc_start(const oc_mfs_cfg *c, const char *shell, const json_t *argv, const char *cwd,
                         const json_t *env, int want_stdin, const char *outfile, char *err, size_t errn)
{
    char dir[1024], line[8192];
    if (oc_mfs_native(c, cwd, dir, sizeof dir)) { snprintf(err, errn, "%s: path has no native form", cwd ? cwd : "?"); return NULL; }
    if (oc_mproc_cmdline(shell, argv, line, sizeof line)) { snprintf(err, errn, "command line too long or empty"); return NULL; }
    BPTR lk = Lock((CONST_STRPTR)dir, SHARED_LOCK);
    if (!lk) { snprintf(err, errn, "%s: no such directory", cwd); return NULL; }
    oc_mproc *p = calloc(1, sizeof *p);
    struct job *j = calloc(1, sizeof *j);
    if (!p || !j) { UnLock(lk); free(p); free(j); snprintf(err, errn, "out of memory"); return NULL; }
    p->pid = next_pid++;
    if (outfile) {
        if (oc_mfs_create(c, outfile, p->outpath, sizeof p->outpath, err, errn)) { UnLock(lk); free(p); free(j); return NULL; }
        p->tofile = 1;
    } else {
        snprintf(p->outpath, sizeof p->outpath, "T:ocworker-%lx-%ld.out", (unsigned long)(IPTR)FindTask(NULL), p->pid);
        DeleteFile((CONST_STRPTR)p->outpath);
    }
    snprintf(j->outpath, sizeof j->outpath, "%s", p->outpath);
    snprintf(j->pipepath, sizeof j->pipepath, "PIPE:ocworker-%lx-%ld", (unsigned long)(IPTR)FindTask(NULL), p->pid);
    j->cmd = strdup(line);
    j->dir = lk;
    j->want_stdin = want_stdin;
    j->env = calloc(2 * json_object_size(env) + 2, sizeof *j->env);
    if (j->env) {
        const char *k;
        json_t *v;
        int n = 0;
        json_object_foreach((json_t *)env, k, v)
            if (json_is_string(v)) { j->env[n++] = strdup(k); j->env[n++] = strdup(json_string_value(v)); }
    }
    if (want_stdin) p->wpipe = (void *)(IPTR)Open((CONST_STRPTR)j->pipepath, MODE_NEWFILE);
    struct Process *pr = CreateNewProcTags(NP_Entry, (IPTR)runner, NP_Name, (IPTR)"ocworker runner",
                                           NP_StackSize, 32768, NP_UserData, (IPTR)j, NP_Cli, TRUE,
                                           NP_Input, (IPTR)BNULL, NP_Output, (IPTR)BNULL, NP_CloseInput, FALSE,
                                           NP_CloseOutput, FALSE, TAG_END);
    if (!pr) {
        UnLock(lk);
        if (p->wpipe) Close((BPTR)(IPTR)p->wpipe);
        DeleteFile((CONST_STRPTR)p->outpath);
        free_job(j);
        free(p);
        snprintf(err, errn, "could not start a process");
        return NULL;
    }
    p->job = j;
    for (int i = 0; i < 250 && !j->started; i++) Delay(1);
    return p;
}

int oc_mproc_poll(oc_mproc *p)
{
    struct job *j = p->job;
    int changed = 0, done = j ? j->done : 1;
    /* the home's output file is counted once the shell has closed it: on a FAT disk a handle opened while the
     * file is empty never sees what is written later */
    if (!p->rfh && (done || !p->tofile)) p->rfh = (void *)(IPTR)Open((CONST_STRPTR)p->outpath, MODE_OLDFILE);
    if (p->rfh) {
        unsigned char b[16384];
        LONG r;
        Seek((BPTR)(IPTR)p->rfh, (LONG)p->len, OFFSET_BEGINNING);
        while ((r = Read((BPTR)(IPTR)p->rfh, b, sizeof b)) > 0) { if (p->tofile) count(p, b, (size_t)r); else keep(p, 0, b, (size_t)r); changed = 1; }
    }
    if (done && !p->exited) {
        p->exited = 1;
        p->code = j ? (int)j->rc : -1;
        changed = 1;
    }
    if (p->exited && !p->drained) {
        /* the runner closed the file before it said done: what is read now is everything */
        p->drained = 1;
        changed = 1;
        if (p->rfh) { Close((BPTR)(IPTR)p->rfh); p->rfh = NULL; }
        else if (p->tofile) snprintf(p->outerr, sizeof p->outerr, "the output file could not be read back");
        if (!p->tofile) DeleteFile((CONST_STRPTR)p->outpath);
        if (j) { free_job(j); p->job = NULL; }
    }
    return changed;
}

int oc_mproc_stdin(oc_mproc *p, const unsigned char *data, size_t n)
{
    if (!p->wpipe) return -1;
    return Write((BPTR)(IPTR)p->wpipe, (APTR)data, (LONG)n) == (LONG)n ? 0 : -1;
}

int oc_mproc_stdin_close(oc_mproc *p)
{
    if (!p->wpipe) return -1;
    Close((BPTR)(IPTR)p->wpipe);
    p->wpipe = NULL;
    return 0;
}

/* Ctrl-C (and Ctrl-D for scripts) to the shell process whose output is the job's file */
int oc_mproc_kill(oc_mproc *p, const char *signal)
{
    (void)signal;
    struct job *j = p->job;
    int hit = 0;
    if (!j || j->done || !j->outfh) return 0;
    Forbid();
    LONG max = MaxCli();
    for (LONG i = 1; i <= max; i++) {
        struct Process *pr = FindCliProc((ULONG)i);
        if (pr && pr->pr_COS == j->outfh) { Signal(&pr->pr_Task, SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D); hit = 1; }
    }
    Permit();
    return hit ? 0 : -1;
}

void oc_mproc_free(oc_mproc *p)
{
    if (!p) return;
    if (p->wpipe) { Close((BPTR)(IPTR)p->wpipe); p->wpipe = NULL; }
    /* the runner's code lives in this program: wait for it to finish before anything is freed */
    for (int i = 0; p->job && !p->job->done && i < 500; i++) {
        if (i % 50 == 0) oc_mproc_kill(p, "SIGKILL");
        Delay(5);
    }
    if (p->job && p->job->done) oc_mproc_poll(p);
    if (p->rfh) Close((BPTR)(IPTR)p->rfh);
    if (!p->job && !p->tofile) DeleteFile((CONST_STRPTR)p->outpath);
    free(p->out);
    free(p->runs);
    free(p);   /* a job still running after 25 s is left to its runner (leaked, never freed under it) */
}
#endif
