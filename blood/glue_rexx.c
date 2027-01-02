/* glue_rexx.c - oc_rexx_run's decision of app/oc_rexx.c, unchanged,
 * on top of the Blood library (blood/bx.blood). The decision is made
 * in Blood over a bt.Store restored from the snapshot bytes
 * glue_store holds; the action itself (submit, new session, abort,
 * select) stays in C, as with bt, bf, bo, br, bv, bm, bw, be, bs, bd
 * and bu. */
#include "oc_rexx.h"
#include "ocore.h"
#include "ocb.h"
#include "ocb_lock.h"
#include "ocb_store.h"
#include <stdlib.h>
#include <string.h>
#include <jansson.h>

static int sent(int rc) { return rc == 0 ? OC_REXX_OK : OC_REXX_ERROR; }

static char *dump_json(const json_t *j)
{
    if (!j) return NULL;
    return json_dumps(j, 0);
}

int oc_rexx_run(oc_app *a, const char *name, const char *arg, oc_buf *res)
{
    if (res && res->len) { res->len = 0; if (res->p) res->p[0] = 0; }   /* a result overwrites */
    if (!name) return OC_REXX_UNKNOWN;
    const char *sel = oc_app_selected(a);
    oc_store *st = oc_core_store(oc_app_core(a));
    const uint8_t *state; size_t state_len;
    if (!ocb_store_state(st, &state, &state_len)) return OC_REXX_UNKNOWN;
    char *listed = dump_json(oc_app_listed(a));
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bx_decide(state, state_len, (const uint8_t *)(listed ? listed : ""), listed ? strlen(listed) : 0,
                  (const uint8_t *)(sel ? sel : ""), sel ? strlen(sel) : 0,
                  (const uint8_t *)oc_app_connection(a), strlen(oc_app_connection(a)),
                  (const uint8_t *)name, strlen(name),
                  (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0,
                  (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 16) { free(listed); return OC_REXX_UNKNOWN; }
    uint8_t *buf = malloc((size_t)r + 1);
    if (!buf) return OC_REXX_UNKNOWN;
    ocb_enter();
    int64_t r2 = bx_decide(state, state_len, (const uint8_t *)(listed ? listed : ""), listed ? strlen(listed) : 0,
                           (const uint8_t *)(sel ? sel : ""), sel ? strlen(sel) : 0,
                           (const uint8_t *)oc_app_connection(a), strlen(oc_app_connection(a)),
                           (const uint8_t *)name, strlen(name),
                           (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0,
                           buf, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(listed);
    if (trap != 0 || r2 != r) { free(buf); return OC_REXX_UNKNOWN; }
    uint64_t code = 0;
    for (int k = 0; k < 8; k++) code |= (uint64_t)buf[k] << (k * 8);
    size_t at = 8;
    if (at + 4 > (size_t)r) { free(buf); return OC_REXX_UNKNOWN; }
    size_t al = buf[at] | (buf[at + 1] << 8) | (buf[at + 2] << 16) | ((size_t)buf[at + 3] << 24);
    at += 4;
    if (at + al + 4 > (size_t)r) { free(buf); return OC_REXX_UNKNOWN; }
    char *darg = malloc(al + 1);
    if (!darg) { free(buf); return OC_REXX_UNKNOWN; }
    memcpy(darg, buf + at, al); darg[al] = 0;
    at += al;
    size_t rl = buf[at] | (buf[at + 1] << 8) | (buf[at + 2] << 16) | ((size_t)buf[at + 3] << 24);
    at += 4;
    if (at + rl > (size_t)r) { free(darg); free(buf); return OC_REXX_UNKNOWN; }
    char *result = malloc(rl + 1);
    if (!result) { free(darg); free(buf); return OC_REXX_UNKNOWN; }
    memcpy(result, buf + at, rl); result[rl] = 0;
    free(buf);
    int rc;
    switch ((int)code) {
    case 1: rc = sent(oc_app_submit(a, darg)); break;
    case 2: rc = sent(oc_app_new_session(a, *darg ? darg : NULL)); break;
    case 3: rc = *sel ? sent(oc_app_abort(a)) : OC_REXX_WARN; break;
    case 4: oc_app_select(a, darg); rc = OC_REXX_OK; break;
    case 5: if (res) oc_buf_put(res, result); rc = OC_REXX_OK; break;
    case 6: rc = OC_REXX_WARN; break;
    case 7: rc = OC_REXX_ERROR; break;
    default: rc = OC_REXX_UNKNOWN; break;
    }
    free(darg);
    free(result);
    return rc;
}
