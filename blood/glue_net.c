/* glue_net.c - the pure decisions of ocore/src/oc_net.c, unchanged,
 * on top of the Blood library (blood/bn.blood): the finished-job
 * error mapping, the pairing error choice and the stream flush
 * accounting. The curl transport, tasks and locks stay in C
 * (ocore/src/oc_net.c, only the decisions are left out under
 * OC_BLOOD). Every Blood call runs under the lock (ocb_lock.h) and
 * a trap fails the decision, as a C error does. */
#include <curl/curl.h>
#include "ocb.h"
#include "ocb_lock.h"
#include "oc_net.h"

int oc_net_reply_err(CURLcode rc, long status, int has_easy, int nostack)
{
    int64_t r;
    ocb_enter();
    r = bn_reply_err((int64_t)rc, (int64_t)status, has_easy ? 1 : 0, nostack ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) return OC_NET_EMAYBE;
    return (int)r;
}

int oc_net_pair_error(CURLcode rc, long status)
{
    int64_t r;
    ocb_enter();
    r = bn_pair_error((int64_t)rc, (int64_t)status);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

int64_t oc_net_flush_step(int rc, int had)
{
    int64_t r;
    ocb_enter();
    r = bn_flush_step((int64_t)rc, had ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}
