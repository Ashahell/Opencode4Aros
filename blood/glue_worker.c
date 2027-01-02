/* glue_worker.c - the pure decisions of worker/ocworker.c, unchanged,
 * on top of the Blood library (blood/bk.blood): the base64url padding
 * rule, the receive wait quantum, the frame step, the message
 * dispatch and the process exit/busy rules. The WebSocket transport,
 * the processes and the Noise handshake stay in C
 * (worker/ocworker.c, only the decisions are left out under
 * OC_BLOOD). Every Blood call runs under the lock (ocb_lock.h) and a
 * trap fails the decision, as a C error does. */
#include <string.h>
#include "ocb.h"
#include "ocb_lock.h"

int64_t oc_worker_b64url_padded(size_t len)
{
    int64_t r;
    ocb_enter();
    r = bk_b64url_padded((int64_t)len);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

int64_t oc_worker_b64url_trim(size_t len)
{
    int64_t r;
    ocb_enter();
    r = bk_b64url_trim((int64_t)len);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

/* quantum | timeout << 62; -1 on trap. */
int64_t oc_worker_recv_wait(int ms, size_t have, int waited)
{
    int64_t r;
    ocb_enter();
    r = bk_recv_wait((int64_t)ms, (int64_t)have, (int64_t)waited);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

/* action | have << 16 (action -3 closed, -2 pong, -1 error, 0 ignore,
 * 1 accumulate, 2 complete); -1 on trap. */
int64_t oc_worker_recv_frame(int flags, int bytesleft, size_t have, size_t got, size_t cap)
{
    int64_t r;
    ocb_enter();
    r = bk_recv_frame((int64_t)flags, (int64_t)bytesleft, (int64_t)have, (int64_t)got, (int64_t)cap);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

int oc_worker_dispatch(const char *type)
{
    if (!type) return 3;
    int64_t r;
    ocb_enter();
    r = bk_dispatch((const uint8_t *)type, strlen(type));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 2 : (int)r;
}

int oc_worker_exit_ready(int running, int exit_sent, size_t sent, size_t bytes)
{
    int64_t r;
    ocb_enter();
    r = bk_exit_ready(running ? 1 : 0, exit_sent ? 1 : 0, (int64_t)sent, (int64_t)bytes);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

int oc_worker_proc_busy(int attached, size_t sent, size_t bytes, int exit_sent)
{
    int64_t r;
    ocb_enter();
    r = bk_proc_busy(attached ? 1 : 0, (int64_t)sent, (int64_t)bytes, exit_sent ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}
