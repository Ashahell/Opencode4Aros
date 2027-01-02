/* glue_rt.c - the non-2xx error decision of oc_call in
 * ocore/src/oc_rt.c, unchanged, on top of the Blood library
 * (blood/br.blood). The C dumps the response body and keeps the
 * string pointers into its json_t; Blood decides the kind and
 * which of _tag / message are strings.
 *
 * The glue owns every buffer and checks blood_last_trap_code()
 * under the lock (ocb_lock.h) after the Blood call; a trap falls
 * back to the C's plain status decision. The lock is never held
 * while a malloc or free runs. */
#include <stdlib.h>
#include <string.h>
#include "oc_rt.h"
#include "ocb.h"
#include "ocb_lock.h"

void oc_call_error_decision(json_t *j, long status, int *kind, int *has_tag, int *has_msg)
{
    *kind = OC_ERR_STATUS;
    *has_tag = 0;
    *has_msg = 0;
    if (!j) return;
    char *text = json_dumps(j, 0);
    if (!text) return;
    int64_t r;
    ocb_enter();
    r = br_call_error_decision((const uint8_t *)text, strlen(text), (int64_t)status);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(text);
    if (trap != 0) return;
    *kind = (int)(r & 15);
    *has_tag = (r & 16) != 0;
    *has_msg = (r & 32) != 0;
}
