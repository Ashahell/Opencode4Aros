/* oc_sys.c - see oc_sys.h */
#include "oc_sys.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>

const char *oc_trace_path;

#ifdef __AROS__
/* ------------------------------------------------------------------ AROS */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <dos/dostags.h>
#include <exec/semaphores.h>
#include <devices/timer.h>
#include <sys/select.h>
/* curl keeps one bsdsocket base per task (lib/amigaos.c); WaitSelect must use the same */
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>

void oc_aros_tls_task_exit(void);

struct oc_lock { struct SignalSemaphore sem; };
oc_lock *oc_lock_new(void)
{
    oc_lock *l = AllocVec(sizeof *l, MEMF_PUBLIC | MEMF_CLEAR);
    if (l) InitSemaphore(&l->sem);
    return l;
}
void oc_lock_take(oc_lock *l) { ObtainSemaphore(&l->sem); }
void oc_lock_give(oc_lock *l) { ReleaseSemaphore(&l->sem); }
void oc_lock_free(oc_lock *l) { FreeVec(l); }

/* Only struct Task fields up to tc_UserData are used here: everything after them moved by
 * 128 bytes when upstream dropped tc_SpinLock (21200a1a87), so a struct Process field such
 * as pr_MsgPort is at a different offset on an SMP master kernel (the Dell) than in our ABI v1
 * SDK. The task pointer reaches the child through NP_UserData -> tc_UserData. */
struct oc_task {
    struct Message msg;             /* replied to `done` when fn has returned */
    struct oc_task *next;           /* the live list, for the exit handler */
    void (*stop)(void *);
    void *stop_ctx;
    struct MsgPort *done;
    struct Task *task;              /* the child, set by the child itself */
    void (*fn)(oc_task *, void *);
    void *arg;
    BYTE sig;                       /* the child's wake signal */
    volatile int ready;
};

static void task_entry(void)
{
    struct Task *me = FindTask(NULL);
    oc_task *t = (oc_task *)me->tc_UserData;
    t->task = me;
    oc_crash_task();                /* a crash report, when the program asked for them */
    t->fn(t, t->arg);
    if (t->sig >= 0) FreeSignal(t->sig);
    oc_aros_tls_task_exit();        /* closes this task's bsdsocket base */
    Forbid();                       /* the reply must be the last thing this code does */
    ReplyMsg(&t->msg);
}

/* Tasks started and not yet joined. Changed only by the program's own tasks; Forbid() is
   enough since the list is short and the work under it is a few pointer moves. */
static oc_task *live;
static int exit_hooked;

static void unlink_task(oc_task *t)
{
    Forbid();
    for (oc_task **p = &live; *p; p = &(*p)->next)
        if (*p == t) { *p = t->next; break; }
    Permit();
}

/* atexit: runs on exit() and on return from main, before the C library and the program's
   code go away. Stops (or waits for) every task still running. */
static void stop_live_tasks(void)
{
    for (;;) {
        Forbid();
        oc_task *t = live;
        Permit();
        if (!t) break;
        if (t->stop) t->stop(t->stop_ctx);     /* asks it to end and joins it: unlinks t */
        else oc_task_join(t);
        if (live == t) unlink_task(t);         /* a stop routine that did not join */
    }
}

void oc_task_on_exit(oc_task *t, void (*stop)(void *), void *ctx)
{
    if (!t) return;
    Forbid();
    t->stop = stop; t->stop_ctx = ctx;
    Permit();
}

oc_task *oc_task_start(const char *name, void (*fn)(oc_task *, void *), void *arg)
{
    if (!exit_hooked) { exit_hooked = 1; atexit(stop_live_tasks); }
    oc_task *t = AllocVec(sizeof *t, MEMF_PUBLIC | MEMF_CLEAR);
    if (!t) return NULL;
    t->done = CreateMsgPort();
    t->fn = fn; t->arg = arg; t->sig = -1;
    t->msg.mn_ReplyPort = t->done;
    t->msg.mn_Length = sizeof *t;
    struct Process *p = NULL;
    if (t->done)
        /* no NP_Output: the child gets its own NIL: streams. With the program's Output() it held
           the shell's handle, which the shell closes when the program ends while the child's
           process may still be closing down (freed memory under Mungwall, Phase 7) */
        p = CreateNewProcTags(NP_Entry, (IPTR)task_entry, NP_Name, (IPTR)name, NP_StackSize, 262144,
                              NP_UserData, (IPTR)t, TAG_END);
    if (!p) { if (t->done) DeleteMsgPort(t->done); FreeVec(t); return NULL; }
    Forbid();
    t->next = live; live = t;
    Permit();
    return t;
}

void oc_task_ready(oc_task *t)
{
    t->sig = AllocSignal(-1);
    t->ready = 1;
}

void oc_task_join(oc_task *t)
{
    if (!t) return;
    unlink_task(t);
    WaitPort(t->done);
    GetMsg(t->done);
    DeleteMsgPort(t->done);
    FreeVec(t);
}

void oc_task_wake(oc_task *t)
{
    if (t && t->ready && t->sig >= 0) Signal(t->task, 1UL << t->sig);
}

int oc_net_up(void) { return Curl_aros_SocketBase() != NULL; }

/* Without a stack there is no WaitSelect: wait for the wake signal or the time, a tick at a time. */
static int wait_no_stack(oc_task *t, long timeout_ms)
{
    ULONG mask = t->sig >= 0 ? 1UL << t->sig : 0;
    for (long left = timeout_ms; ; left -= 20) {
        if (SetSignal(0, mask) & mask) return 0;
        if (left <= 0) return 0;
        Delay(1);
    }
}

int oc_task_wait(oc_task *t, CURLM *multi, long timeout_ms)
{
    if (!oc_net_up()) return wait_no_stack(t, timeout_ms);
    fd_set r, w, e;
    int maxfd = -1;
    FD_ZERO(&r); FD_ZERO(&w); FD_ZERO(&e);
    if (multi) curl_multi_fdset(multi, &r, &w, &e, &maxfd);
    struct timeval tv;
    if (timeout_ms < 0) timeout_ms = 0;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    ULONG sigs = t->sig >= 0 ? 1UL << t->sig : 0;
    int n = WaitSelect(maxfd + 1, &r, &w, &e, &tv, &sigs);
    return n;
}

int oc_task_wait_fd(oc_task *t, curl_socket_t fd, int write, long timeout_ms)
{
    if (!oc_net_up()) return wait_no_stack(t, timeout_ms);
    fd_set r, w;
    FD_ZERO(&r); FD_ZERO(&w);
    if (fd != CURL_SOCKET_BAD) FD_SET(fd, write ? &w : &r);
    struct timeval tv;
    if (timeout_ms < 0) timeout_ms = 0;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    ULONG sigs = t->sig >= 0 ? 1UL << t->sig : 0;
    return WaitSelect(fd != CURL_SOCKET_BAD ? (int)fd + 1 : 0, &r, &w, NULL, &tv, &sigs);
}

int64_t oc_now_ms(void)
{
    /* dos DateStamp is 1/50 s; enough for 10 ms flushes and second-scale timeouts would not
       be, so use the timer device's GetUpTime when available */
    static struct Device *TimerBase_;
    static struct timerequest tr;
    if (!TimerBase_) {
        Forbid();
        if (!TimerBase_ && !OpenDevice((CONST_STRPTR)"timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0))
            TimerBase_ = tr.tr_node.io_Device;
        Permit();
    }
    if (TimerBase_) {
        struct Library *TimerBase = (struct Library *)TimerBase_;
        struct timeval tv;
        GetUpTime(&tv);
        return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
    }
    struct DateStamp ds;
    DateStamp(&ds);
    return ((int64_t)ds.ds_Days * 86400 + ds.ds_Minute * 60) * 1000 + ds.ds_Tick * 20;
}

void oc_trace(const char *fmt, ...)
{
    static struct SignalSemaphore sem; static volatile int init;
    if (!oc_trace_path) return;
    Forbid();
    if (!init) { InitSemaphore(&sem); init = 1; }
    Permit();
    char line[256];
    int n = snprintf(line, sizeof line, "%lld %p ", (long long)oc_now_ms(), (void *)FindTask(NULL));
    va_list ap; va_start(ap, fmt);
    n += vsnprintf(line + n, sizeof line - n - 1, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof line - 2) n = sizeof line - 2;
    line[n++] = '\n';
    ObtainSemaphore(&sem);
    BPTR f = Open((CONST_STRPTR)oc_trace_path, MODE_READWRITE);
    if (f) { Seek(f, 0, OFFSET_END); Write(f, line, n); Close(f); }
    ReleaseSemaphore(&sem);
}

#else
/* ------------------------------------------------------------------ POSIX */
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>

struct oc_lock { pthread_mutex_t m; };
oc_lock *oc_lock_new(void) { oc_lock *l = calloc(1, sizeof *l); if (l) pthread_mutex_init(&l->m, NULL); return l; }
void oc_lock_take(oc_lock *l) { pthread_mutex_lock(&l->m); }
void oc_lock_give(oc_lock *l) { pthread_mutex_unlock(&l->m); }
void oc_lock_free(oc_lock *l) { if (l) { pthread_mutex_destroy(&l->m); free(l); } }

struct oc_task { pthread_t th; void (*fn)(oc_task *, void *); void *arg; int pipe[2]; };

static void *thread_entry(void *p) { oc_task *t = p; t->fn(t, t->arg); return NULL; }

oc_task *oc_task_start(const char *name, void (*fn)(oc_task *, void *), void *arg)
{
    (void)name;
    oc_task *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->fn = fn; t->arg = arg;
    if (pipe(t->pipe)) { free(t); return NULL; }
    fcntl(t->pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(t->pipe[1], F_SETFL, O_NONBLOCK);
    if (pthread_create(&t->th, NULL, thread_entry, t)) { close(t->pipe[0]); close(t->pipe[1]); free(t); return NULL; }
    return t;
}

void oc_task_ready(oc_task *t) { (void)t; }
void oc_task_on_exit(oc_task *t, void (*stop)(void *), void *ctx) { (void)t; (void)stop; (void)ctx; }

void oc_task_join(oc_task *t)
{
    if (!t) return;
    pthread_join(t->th, NULL);
    close(t->pipe[0]); close(t->pipe[1]);
    free(t);
}

int oc_net_up(void) { return getenv("OC_TEST_NO_STACK") == NULL; }

void oc_task_wake(oc_task *t) { if (t) { char c = 1; ssize_t r = write(t->pipe[1], &c, 1); (void)r; } }

int oc_task_wait(oc_task *t, CURLM *multi, long timeout_ms)
{
    struct curl_waitfd wfd = { t->pipe[0], CURL_WAIT_POLLIN, 0 };
    int n = 0;
    curl_multi_wait(multi, &wfd, 1, timeout_ms < 0 ? 0 : (int)timeout_ms, &n);
    if (wfd.revents) { char buf[64]; while (read(t->pipe[0], buf, sizeof buf) > 0) {} }
    return n;
}

int oc_task_wait_fd(oc_task *t, curl_socket_t fd, int write, long timeout_ms)
{
    struct pollfd p[2] = { { t->pipe[0], POLLIN, 0 }, { fd, (short)(write ? POLLOUT : POLLIN), 0 } };
    int n = poll(p, fd != CURL_SOCKET_BAD ? 2 : 1, timeout_ms < 0 ? 0 : (int)timeout_ms);
    if (p[0].revents) { char buf[64]; while (read(t->pipe[0], buf, sizeof buf) > 0) {} }
    return n;
}

void oc_trace(const char *fmt, ...)
{
    static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    if (!oc_trace_path) return;
    pthread_mutex_lock(&m);
    FILE *f = fopen(oc_trace_path, "a");
    if (f) {
        fprintf(f, "%lld %lx ", (long long)oc_now_ms(), (unsigned long)pthread_self());
        va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
        fputc('\n', f); fclose(f);
    }
    pthread_mutex_unlock(&m);
}

int64_t oc_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
#endif
