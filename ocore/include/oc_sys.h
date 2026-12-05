/* oc_sys.h - the little ocore needs from the OS: a lock, a second task, waking it, and
 * waiting on curl's sockets or a wake.
 *   AROS: SignalSemaphore, CreateNewProc + startup message, Signal(), WaitSelect() with the
 *         wake signal in its mask. No libpthread (see CONTRIBUTING.md).
 *   POSIX (Linux tests): pthread mutex and thread, a pipe, curl_multi_wait() on the pipe. */
#ifndef OC_SYS_H
#define OC_SYS_H

#include <curl/curl.h>
#include <stdint.h>

typedef struct oc_lock oc_lock;
oc_lock *oc_lock_new(void);
void     oc_lock_take(oc_lock *l);
void     oc_lock_give(oc_lock *l);
void     oc_lock_free(oc_lock *l);

typedef struct oc_task oc_task;
/* Starts fn(self, arg) on its own task. fn must call oc_task_ready(self) before anything
 * may wake it, and returns to end; oc_task_join() waits for that. */
oc_task *oc_task_start(const char *name, void (*fn)(oc_task *self, void *arg), void *arg);
void     oc_task_ready(oc_task *t);
void     oc_task_join(oc_task *t);
/* How to end the task if the program exits while it runs (stop asks it to end and joins it).
 * On AROS the program's code is unloaded at exit; a task still running would run on in freed
 * memory (Phase 7, Mungwall). An exit handler stops every task not yet joined, with its stop
 * routine, or waits for it when it has none. No-op elsewhere. */
void     oc_task_on_exit(oc_task *t, void (*stop)(void *ctx), void *ctx);

#ifdef __AROS__
/* Crash reports (oc_aros_crash.c): on a CPU trap in this program's tasks, the registers and a
 * named backtrace go to the serial log and to T:<name>.crash before the system's "Program
 * failed" requester. Call once from main; tasks from oc_task_start() get it too. */
void     oc_crash_install(const char *name, const char *version);
void     oc_crash_task(void);
#endif

/* Wakes the task's oc_task_wait(); any task may call it. */
void     oc_task_wake(oc_task *t);
/* On the task itself: waits for curl socket activity, a wake, or timeout_ms. */
int      oc_task_wait(oc_task *t, CURLM *multi, long timeout_ms);
/* The same for one socket: readable (or writable when `write`), a wake, or timeout_ms. */
int      oc_task_wait_fd(oc_task *t, curl_socket_t fd, int write, long timeout_ms);

int64_t  oc_now_ms(void);           /* monotonic milliseconds */

/* 1 when the calling task can reach the network. On AROS that needs a running TCP/IP stack
 * (bsdsocket.library): without one curl would call through a NULL library base, so check
 * this before any curl transfer. The stack may be started later; this checks again each time.
 * The POSIX build always answers 1 unless OC_TEST_NO_STACK is set (tests). */
int      oc_net_up(void);
#define  OC_NET_NO_STACK "no TCP/IP stack is running (start it in Prefs/Network)"

/* Debug trace: when oc_trace_path is set, oc_trace() appends one line (with the time and
 * the calling task) to that file, opening and closing it each time so a hang leaves it
 * complete. Any task. */
extern const char *oc_trace_path;
void     oc_trace(const char *fmt, ...);

#endif
