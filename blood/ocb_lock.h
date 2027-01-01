/* ocb_lock.h - one lock for every Blood call.
 *
 * On AROS Blood's thread-local variables are ordinary globals, so two tasks must never be
 * inside Blood at the same time (wiki/port/blood-on-aros.md). The app calls the diff on its
 * main task (app/aros/opencode.c) and the parser on the network task (ocore/src/oc_net.c),
 * so they will meet: ocb_enter() just before a Blood call, ocb_leave() just after it, on
 * every path. The lock waits; it does not fail.
 *
 * Never hold it while a callback, malloc or realloc runs: take it just before the call, read
 * blood_last_trap_code() while still holding it, then release.
 *
 * -DOCB_TEST makes it count how many tasks are inside Blood, keep the highest count and
 * sleep a moment inside now and then, so blood/locktest.c can see two tasks meet.
 * -DOCB_NO_LOCK drops the lock but keeps the counting: locktest must then see 2, which
 * proves the test can see it. */
#ifndef OCB_LOCK_H
#define OCB_LOCK_H

void ocb_enter(void);
void ocb_leave(void);
#ifdef OCB_TEST
/* The highest number of tasks seen inside Blood at once (locktest). */
int  ocb_max_inside(void);
#endif

#endif /* OCB_LOCK_H */
