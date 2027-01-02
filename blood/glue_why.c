/* glue_why.c - the oc_why_of interface of ocore/include/ocore.h,
 * unchanged, on top of the Blood library (blood/bc.blood): the
 * connection-failure decision. The core, the net task and the
 * store pump stay in C (ocore/src/ocore.c, only oc_why_of is left
 * out under OC_BLOOD).
 *
 * The glue owns no buffer: it passes the C strings by length and
 * checks blood_last_trap_code() under the lock (ocb_lock.h) after
 * the call; a trap reports no failure reason, as a C error does. */
#include <string.h>
#include "ocore.h"
#include "oc_net.h"
#include "ocb.h"
#include "ocb_lock.h"

int oc_why_of(const char *base, const oc_net_reply *r)
{
    int64_t v;
    ocb_enter();
    v = bc_why_of(base ? 1 : 0,
                  (const uint8_t *)(base ? base : ""), base ? strlen(base) : 0,
                  r ? 1 : 0,
                  r ? r->err : 0, r ? (int64_t)r->status : 0, r ? r->curl : 0,
                  (const uint8_t *)(r ? r->error : ""), r ? strlen(r->error) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) return OC_WHY_START;
    return (int)v;
}
