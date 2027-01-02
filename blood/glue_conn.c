/* glue_conn.c - the oc_conn connection policy of ocore/include/oc_sse.h,
 * unchanged, on top of the Blood library (blood/be.blood): the policy
 * over the oc_conn struct's bytes in its x86-64 layout. The SSE byte
 * parser (bs) and the batch/merge half (bj.Doc) stay in C/Blood as
 * before; only the seven oc_conn_* functions are left out of
 * ocore/src/oc_sse.c under OC_BLOOD.
 *
 * The glue owns no buffer: it passes the caller's oc_conn by length
 * and checks blood_last_trap_code() under the lock (ocb_lock.h)
 * after every Blood call; a trap fails the policy call, as a C
 * error does. */
#include <string.h>
#include "oc_sse.h"
#include "ocb.h"
#include "ocb_lock.h"

void oc_conn_init(oc_conn *c, const oc_conn_opts *o, int64_t now)
{
    ocb_enter();
    int64_t r = be_conn_init(o ? 1 : 0,
                             (const uint8_t *)(o ? o : &(oc_conn_opts){0}), o ? sizeof *o : 0,
                             now, (uint8_t *)c, sizeof *c);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 0) memset(c, 0, sizeof *c);
}

int oc_conn_poll(oc_conn *c, int64_t now)
{
    ocb_enter();
    int64_t r = be_conn_poll((uint8_t *)c, sizeof *c, now);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? OC_ACT_NONE : (int)r;
}

void oc_conn_opened(oc_conn *c, int64_t now)
{
    ocb_enter();
    int64_t r = be_conn_opened((uint8_t *)c, sizeof *c, now);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 0) { c->open = 1; c->opened_at = c->last_activity = now; }
}

void oc_conn_activity(oc_conn *c, int64_t now)
{
    ocb_enter();
    int64_t r = be_conn_activity((uint8_t *)c, sizeof *c, now);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 0) c->last_activity = now;
}

void oc_conn_connected(oc_conn *c)
{
    ocb_enter();
    int64_t r = be_conn_connected((uint8_t *)c, sizeof *c);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 0) { c->status = OC_CONN_CONNECTED; c->attempt = 0; c->error[0] = 0; }
}

void oc_conn_closed(oc_conn *c, int64_t now, const char *why, int resolved)
{
    ocb_enter();
    int64_t r = be_conn_closed((uint8_t *)c, sizeof *c, now,
                               why ? 1 : 0, (const uint8_t *)(why ? why : ""), why ? strlen(why) : 0,
                               resolved ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 0) {
        c->open = 0;
        c->status = OC_CONN_RECONNECTING;
        c->attempt++;
        if (why) snprintf(c->error, sizeof c->error, "%s", why);
        c->next_open = resolved && !c->skip_delay ? now : now + c->o.reconnect_ms;
        c->skip_delay = resolved;
    }
}

int64_t oc_conn_deadline(const oc_conn *c)
{
    ocb_enter();
    int64_t r = be_conn_deadline((const uint8_t *)c, sizeof *c);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) return !c->open ? c->next_open : (c->status != OC_CONN_CONNECTED ? c->opened_at + c->o.connect_ms + 1 : c->last_activity + c->o.idle_ms + c->o.stall_grace_ms + 1);
    return r;
}
