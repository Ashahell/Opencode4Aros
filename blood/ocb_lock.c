/* ocb_lock.c - see ocb_lock.h. One lock for every Blood call; it waits, it does not fail.
 *
 * Linux: a static pthread mutex. AROS: a struct SignalSemaphore, initialised once on first
 * use, safely when two tasks arrive together: the first task takes an atomic state 0 -> 1,
 * initialises and sets 2; a loser sees 1 or 2 and waits with Delay(1) until it is 2. No
 * pthread on AROS. */
#include "ocb_lock.h"

#ifdef __AROS__
#include <exec/semaphores.h>   /* struct SignalSemaphore */
#include <proto/exec.h>        /* InitSemaphore, ObtainSemaphore, ReleaseSemaphore */
#include <proto/dos.h>         /* Delay */

#ifndef OCB_NO_LOCK
static struct SignalSemaphore ocb_sem;
static volatile int ocb_state; /* 0 not initialised, 1 initialisation running, 2 ready */

static void ocb_init(void)
{
    int s = __atomic_load_n(&ocb_state, __ATOMIC_ACQUIRE);
    if (s == 2) return;
    if (s == 0) {
        int want = 0;          /* only the first task finds 0 and initialises */
        if (__atomic_compare_exchange_n(&ocb_state, &want, 1, 0,
                                        __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
            InitSemaphore(&ocb_sem);
            __atomic_store_n(&ocb_state, 2, __ATOMIC_RELEASE);
            return;
        }
    }
    while (__atomic_load_n(&ocb_state, __ATOMIC_ACQUIRE) != 2)
        Delay(1);              /* another task is initialising: wait, do not fail */
}
#endif /* OCB_NO_LOCK */
#else
#include <pthread.h>
#include <time.h>              /* nanosleep, for the -DOCB_TEST sleep below */

#ifndef OCB_NO_LOCK
static pthread_mutex_t ocb_mtx = PTHREAD_MUTEX_INITIALIZER;
#endif
#endif /* __AROS__ */

#ifdef OCB_TEST
static volatile int ocb_inside; /* tasks inside Blood now */
static volatile int ocb_max;    /* the highest ocb_inside ever seen */
static volatile int ocb_calls;  /* calls made, to sleep now and then */
#ifdef __AROS__
#define OCB_PAUSE 6400          /* Delay(1) is 20 ms, 100 times the Linux sleep */
#else
#define OCB_PAUSE 64
#endif
#endif

void ocb_enter(void)
{
#ifndef OCB_NO_LOCK
#ifdef __AROS__
    ocb_init();
    ObtainSemaphore(&ocb_sem);
#else
    pthread_mutex_lock(&ocb_mtx);
#endif
#endif
#ifdef OCB_TEST
    {
        int n = __atomic_add_fetch(&ocb_inside, 1, __ATOMIC_ACQ_REL);
        int top = __atomic_load_n(&ocb_max, __ATOMIC_RELAXED);
        while (n > top &&
               !__atomic_compare_exchange_n(&ocb_max, &top, n, 1,
                                            __ATOMIC_RELAXED, __ATOMIC_RELAXED))
            ;
        if (__atomic_add_fetch(&ocb_calls, 1, __ATOMIC_RELAXED) % OCB_PAUSE == 0) {
            /* sleep a moment inside, now and then, so two tasks meet (locktest) */
#ifdef __AROS__
            Delay(1);
#else
            struct timespec ts = { .tv_sec = 0, .tv_nsec = 200000 };  /* 200 us */
            nanosleep(&ts, NULL);
#endif
        }
    }
#endif
}

void ocb_leave(void)
{
#ifdef OCB_TEST
    __atomic_sub_fetch(&ocb_inside, 1, __ATOMIC_ACQ_REL);
#endif
#ifndef OCB_NO_LOCK
#ifdef __AROS__
    ReleaseSemaphore(&ocb_sem);
#else
    pthread_mutex_unlock(&ocb_mtx);
#endif
#endif
}

#ifdef OCB_TEST
int ocb_max_inside(void) { return __atomic_load_n(&ocb_max, __ATOMIC_RELAXED); }
#endif
