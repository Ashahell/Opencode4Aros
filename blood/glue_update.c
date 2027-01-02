/* glue_update.c - the string decisions of ocore/src/oc_update.c,
 * unchanged, on top of the Blood library (blood/bu.blood):
 * oc_update_cfg_set, oc_update_feed_url, oc_version_cmp and
 * oc_update_host_check. Feed parsing, downloads, the signed
 * message and verification stay in C.
 *
 * The glue owns every buffer and checks blood_last_trap_code()
 * under the lock (ocb_lock.h) after every Blood call; a trap fails
 * the call, as a C error does. The lock is never held while a
 * malloc or free runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oc_update.h"
#include "ocb.h"
#include "ocb_lock.h"

int oc_update_cfg_set(oc_update_cfg *c, const char *k, const char *v)
{
    int64_t f;
    ocb_enter();
    f = bu_cfg_field((const uint8_t *)k, strlen(k));
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || f == 0) return -1;
    if (f == 1) snprintf(c->channel, sizeof c->channel, "%s", v);
    else if (f == 2) snprintf(c->feed, sizeof c->feed, "%s", v);
    else if (f == 3) snprintf(c->ca, sizeof c->ca, "%s", v);
    else {
        int64_t r;
        ocb_enter();
        r = bu_cfg_check((const uint8_t *)v, strlen(v));
        trap = blood_last_trap_code();
        ocb_leave();
        if (trap != 0) return -1;
        c->check = r != 0;
    }
    return 0;
}

void oc_update_feed_url(const oc_update_cfg *c, const char *target, char *out, size_t cap)
{
    if (!cap) return;
    int64_t need;
    ocb_enter();
    need = bu_feed_url((const uint8_t *)c->feed, strlen(c->feed),
                       (const uint8_t *)c->channel, strlen(c->channel),
                       (const uint8_t *)target, strlen(target), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) { out[0] = 0; return; }
    char *p = malloc((size_t)need + 1);
    if (!p) { out[0] = 0; return; }
    ocb_enter();
    int64_t r = bu_feed_url((const uint8_t *)c->feed, strlen(c->feed),
                            (const uint8_t *)c->channel, strlen(c->channel),
                            (const uint8_t *)target, strlen(target), (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); out[0] = 0; return; }
    size_t n = (size_t)need < cap - 1 ? (size_t)need : cap - 1;
    memcpy(out, p, n);
    out[n] = 0;
    free(p);
}

int oc_version_cmp(const char *a, const char *b)
{
    int64_t r;
    ocb_enter();
    r = bu_version_cmp((const uint8_t *)a, strlen(a), (const uint8_t *)b, strlen(b));
    int trap = blood_last_trap_code();
    ocb_leave();
    return (trap != 0 || r == 0) ? 0 : (r < 0 ? -1 : 1);
}

int oc_update_host_check(const char *min, const char *max, const char *server)
{
    int64_t r;
    ocb_enter();
    r = bu_host_check((const uint8_t *)(min ? min : ""), min ? strlen(min) : 0,
                      (const uint8_t *)(max ? max : ""), max ? strlen(max) : 0,
                      server ? 1 : 0, (const uint8_t *)(server ? server : ""), server ? strlen(server) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}
