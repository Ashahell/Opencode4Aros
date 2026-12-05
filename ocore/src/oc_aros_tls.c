/* oc_aros_tls.c - minimal pthread_once / pthread_key_* for AROS builds of ocore-c.
 *
 * AROS-contrib curl keeps a per-thread bsdsocket base in pthread TLS
 * (lib/amigaos.c). ocore-c does not use pthreads: curl runs on ocore's own exec
 * network task. Linking libpthread would also run its __pthread_Init_Func, which
 * on an SDK newer than the guest's stdc.library calls a missing LVO and faults
 * before main(). These four functions are all curl needs; keys are per exec task.
 * Also supplies the mutex calls curl_share.c makes.
 * Destructors run from oc_aros_tls_task_exit() (called by ocore when a task ends).
 *
 * Also defines the program-wide SocketBase. OpenSSL's socket code refers to it; left
 * undefined, the linker takes net.lib's, whose start-up code puts up "Unable to open
 * bsdsocket.library" and quits when no TCP/IP stack runs. Here it is opened at start when a
 * stack runs and left NULL otherwise. curl does not use it: it opens a base per task
 * (Curl_aros_SocketBase), and ocore checks oc_net_up() before each transfer. */
#ifdef __AROS__
#include <proto/exec.h>
#include <exec/semaphores.h>
#include <pthread.h>
#include <stdlib.h>
#include <errno.h>
#include <aros/symbolsets.h>
#include <bsdsocket/socketbasetags.h>
#include <proto/socket.h>

struct Library *SocketBase;

static ULONG open_socketbase(void)
{
    SocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 4);
    if (SocketBase)
        SocketBaseTags(SBTM_SETVAL(SBTC_ERRNOPTR(sizeof(errno))), (IPTR)&errno, TAG_END);
    return TRUE;                    /* no stack is not an error here */
}

static void close_socketbase(void)
{
    if (SocketBase) CloseLibrary(SocketBase);
    SocketBase = NULL;
}

ADD2INIT(open_socketbase, 10);
ADD2EXIT(close_socketbase, 10);

#define OC_TLS_KEYS  8
#define OC_TLS_TASKS 16

struct slot { struct Task *task; void *val[OC_TLS_KEYS]; };

static struct SignalSemaphore tls_sem;
static int tls_ready;
static void (*dtors[OC_TLS_KEYS])(void *);
static int nkeys;
static struct slot slots[OC_TLS_TASKS];

static void tls_init(void)
{
    Forbid();
    if (!tls_ready) { InitSemaphore(&tls_sem); tls_ready = 1; }
    Permit();
}

int pthread_once(pthread_once_t *once, void (*fn)(void))
{
    tls_init();
    ObtainSemaphore(&tls_sem);
    if (*(volatile int *)once == 0) {
        *(volatile int *)once = 1;
        ReleaseSemaphore(&tls_sem);
        fn();
        return 0;
    }
    ReleaseSemaphore(&tls_sem);
    return 0;
}

int pthread_key_create(pthread_key_t *key, void (*dtor)(void *))
{
    tls_init();
    ObtainSemaphore(&tls_sem);
    if (nkeys >= OC_TLS_KEYS) { ReleaseSemaphore(&tls_sem); return 11; /* EAGAIN */ }
    dtors[nkeys] = dtor;
    *key = (pthread_key_t)nkeys++;
    ReleaseSemaphore(&tls_sem);
    return 0;
}

static struct slot *find_slot(int create)
{
    struct Task *me = FindTask(NULL);
    struct slot *freeslot = NULL;
    for (int i = 0; i < OC_TLS_TASKS; i++) {
        if (slots[i].task == me) return &slots[i];
        if (!slots[i].task && !freeslot) freeslot = &slots[i];
    }
    if (create && freeslot) { freeslot->task = me; return freeslot; }
    return NULL;
}

void *pthread_getspecific(pthread_key_t key)
{
    void *v = NULL;
    tls_init();
    ObtainSemaphore(&tls_sem);
    struct slot *s = find_slot(0);
    if (s && (int)key < OC_TLS_KEYS) v = s->val[(int)key];
    ReleaseSemaphore(&tls_sem);
    return v;
}

int pthread_setspecific(pthread_key_t key, const void *val)
{
    tls_init();
    ObtainSemaphore(&tls_sem);
    struct slot *s = find_slot(1);
    if (!s || (int)key >= OC_TLS_KEYS) { ReleaseSemaphore(&tls_sem); return 12; /* ENOMEM */ }
    s->val[(int)key] = (void *)val;
    ReleaseSemaphore(&tls_sem);
    return 0;
}

/* curl_share.c locks and cf-socket.c's cancellation point. The semaphore inside
 * pthread_mutex_t is an exec SignalSemaphore (recursive, which NORMAL tolerates). */
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *attr)
{
    (void)attr;
    m->kind = 0; m->incond = 0;
    InitSemaphore((struct SignalSemaphore *)&m->semaphore);
    return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_lock(pthread_mutex_t *m) { ObtainSemaphore((struct SignalSemaphore *)&m->semaphore); return 0; }
int pthread_mutex_unlock(pthread_mutex_t *m) { ReleaseSemaphore((struct SignalSemaphore *)&m->semaphore); return 0; }
void pthread_testcancel(void) { }

void oc_aros_tls_task_exit(void)
{
    tls_init();
    ObtainSemaphore(&tls_sem);
    struct slot *s = find_slot(0);
    if (s) {
        for (int k = 0; k < nkeys; k++)
            if (s->val[k] && dtors[k]) { void *v = s->val[k]; s->val[k] = NULL; dtors[k](v); }
        s->task = NULL;
    }
    ReleaseSemaphore(&tls_sem);
}
#endif
