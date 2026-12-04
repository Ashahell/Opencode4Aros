/* nativegcc-pthread.c - the pthread calls the native AROS gcc and binutils make, without libpthread,
 * and a getrusage that does not fault (see the end of the file).
 *
 * gcc and bfd keep some state in thread_local variables. AROS has no native TLS, so libgcc's
 * emulated TLS (emutls, gthr-posix) calls pthread_once, pthread_key_create,
 * pthread_get/setspecific and pthread_mutex_lock/unlock. Linking the SDK's libpthread instead
 * runs its init before main(), which calls __stdc_set_taskexit, missing from the guest's
 * stdc.library: the program faults in strlen before main (see wiki port/phase0-results).
 * These tools are single-threaded, so one slot per exec task is enough. Mutexes made with
 * PTHREAD_MUTEX_INITIALIZER hold a zeroed semaphore and are initialised on first use. */
#include <proto/exec.h>
#include <exec/semaphores.h>
#include <pthread.h>
#include <string.h>
#include <sys/resource.h>

#define NKEYS  32
#define NTASKS 16

struct slot { struct Task *task; void *val[NKEYS]; };

static struct SignalSemaphore sem;
static int ready, nkeys;
static void (*dtors[NKEYS])(void *);
static struct slot slots[NTASKS];

static void init(void)
{
    Forbid();
    if (!ready) { InitSemaphore(&sem); ready = 1; }
    Permit();
}

int pthread_once(pthread_once_t *once, void (*fn)(void))
{
    init();
    ObtainSemaphore(&sem);
    int run = !once->done;
    once->done = 1;
    ReleaseSemaphore(&sem);
    if (run) fn();
    return 0;
}

int pthread_key_create(pthread_key_t *key, void (*dtor)(void *))
{
    init();
    ObtainSemaphore(&sem);
    int k = nkeys < NKEYS ? nkeys++ : -1;
    if (k >= 0) dtors[k] = dtor;
    ReleaseSemaphore(&sem);
    if (k < 0) return 11;   /* EAGAIN */
    *key = (pthread_key_t)k;
    return 0;
}

int pthread_key_delete(pthread_key_t key) { (void)key; return 0; }

static struct slot *find(int create)
{
    struct Task *me = FindTask(NULL);
    struct slot *free_slot = NULL;
    for (int i = 0; i < NTASKS; i++) {
        if (slots[i].task == me) return &slots[i];
        if (!slots[i].task && !free_slot) free_slot = &slots[i];
    }
    if (create && free_slot) { memset(free_slot, 0, sizeof *free_slot); free_slot->task = me; }
    return create ? free_slot : NULL;
}

void *pthread_getspecific(pthread_key_t key)
{
    init();
    ObtainSemaphore(&sem);
    struct slot *s = find(0);
    void *v = s && (int)key < NKEYS ? s->val[key] : NULL;
    ReleaseSemaphore(&sem);
    return v;
}

int pthread_setspecific(pthread_key_t key, const void *val)
{
    init();
    ObtainSemaphore(&sem);
    struct slot *s = find(1);
    int rc = s && (int)key < NKEYS ? (s->val[key] = (void *)val, 0) : 12;   /* ENOMEM */
    ReleaseSemaphore(&sem);
    return rc;
}

static struct SignalSemaphore *msem(pthread_mutex_t *m)
{
    struct SignalSemaphore *s = (struct SignalSemaphore *)&m->semaphore;
    if (s->ss_Link.ln_Type != NT_SIGNALSEM) {
        Forbid();
        if (s->ss_Link.ln_Type != NT_SIGNALSEM) InitSemaphore(s);
        Permit();
    }
    return s;
}

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a)
{
    (void)a;
    memset(m, 0, sizeof *m);
    InitSemaphore((struct SignalSemaphore *)&m->semaphore);
    return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_lock(pthread_mutex_t *m) { ObtainSemaphore(msem(m)); return 0; }
int pthread_mutex_trylock(pthread_mutex_t *m) { return AttemptSemaphore(msem(m)) ? 0 : 16; }   /* EBUSY */
int pthread_mutex_unlock(pthread_mutex_t *m) { ReleaseSemaphore(msem(m)); return 0; }
pthread_t pthread_self(void) { return (pthread_t)FindTask(NULL); }

/* libstdc++ references these from its mutex, condition_variable and thread code. The tools
 * never start a thread, so waits cannot be woken and thread creation is refused. */
int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a) { (void)c; (void)a; return 0; }
int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_signal(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_broadcast(pthread_cond_t *c) { (void)c; return 0; }
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { (void)c; (void)m; return 22; }   /* EINVAL */
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{ (void)c; (void)m; (void)t; return 60; }   /* ETIMEDOUT */
int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *arg)
{ (void)t; (void)a; (void)fn; (void)arg; return 11; }   /* EAGAIN */
int pthread_detach(pthread_t t) { (void)t; return 3; }   /* ESRCH */
int pthread_join(pthread_t t, void **r) { (void)t; (void)r; return 3; }
int pthread_rwlock_rdlock(pthread_rwlock_t *l) { (void)l; return 0; }
int pthread_rwlock_wrlock(pthread_rwlock_t *l) { (void)l; return 0; }
int pthread_rwlock_unlock(pthread_rwlock_t *l) { (void)l; return 0; }

/* The guest's posixc getrusage faults (a probe calling getrusage(RUSAGE_SELF) never
 * returns); ld calls it at start for its --stats timing. Report no usage instead. */
int getrusage(int who, struct rusage *u)
{
    (void)who;
    memset(u, 0, sizeof *u);
    return 0;
}

/* An 8 MB stack whatever the shell's Stack setting. AROS startup.o does not read a __stack
 * variable (it has none), so this program entry swaps stacks itself: it runs before stdc's
 * entry (priority 0, which sets up exit()), so exit() returns here on the new stack and the
 * old stack comes back before the program ends. Run gives 128 KB, the spike agent 200000
 * bytes; coreutils wc keeps a 256 KB buffer on the stack and faulted with "Stack extends out
 * of range" without this. */
#include <aros/symbolsets.h>
#include <exec/memory.h>
#define OC_STACK (8 << 20)
int __stack = OC_STACK;
void ___startup_entries_next(struct ExecBase *);
void __ocshim_stack_entry(struct ExecBase *sysbase)
{
    struct Task *t = FindTask(NULL);
    APTR m = NULL;
    if ((IPTR)t->tc_SPUpper - (IPTR)t->tc_SPLower >= OC_STACK || !(m = AllocVec(OC_STACK, MEMF_ANY))) {
        ___startup_entries_next(sysbase);
        return;
    }
    struct StackSwapStruct s;
    s.stk_Lower = m;
    s.stk_Upper = (APTR)((IPTR)m + OC_STACK);
    s.stk_Pointer = s.stk_Upper;
    struct StackSwapArgs a = { { (IPTR)sysbase } };
    NewStackSwap(&s, (APTR)___startup_entries_next, &a);
    FreeVec(m);
}
ADD2SET(__ocshim_stack_entry, PROGRAM_ENTRIES, -5);
