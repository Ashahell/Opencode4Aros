/* glue_ledger.c - the ledger check of the Harness² harness
 * (h2/h2_ledger.c), unchanged, on top of the Blood library
 * (blood/hl.blood): counts, duplicate labels and the message.
 * Sums, rounding and the JSON dict stay in C. Every Blood call
 * runs under the lock (ocb_lock.h) and a trap fails the check,
 * as a C error does. */
#include <stdlib.h>
#include <string.h>
#include "h2_ledger.h"
#include "ocb.h"
#include "ocb_lock.h"

#ifdef OC_BLOOD

char *h2_ledger_check(const h2_ledger *l)
{
    size_t len = 4;
    for (int i = 0; i < l->n; i++) len += 1 + 4 + strlen(l->e[i].label) + 13;
    uint8_t *packed = malloc(len);
    if (!packed) return NULL;
    size_t at = 0;
    uint32_t cnt = (uint32_t)l->n;
    memcpy(packed + at, &cnt, 4); at += 4;
    for (int i = 0; i < l->n; i++) {
        packed[at++] = (uint8_t)(l->e[i].session ? 1 : 0);
        uint32_t ll = (uint32_t)strlen(l->e[i].label);
        memcpy(packed + at, &ll, 4); at += 4;
        memcpy(packed + at, l->e[i].label, ll); at += ll;
        uint64_t bits;
        memcpy(&bits, &l->e[i].usd, 8);
        memcpy(packed + at, &bits, 8); at += 8;
        packed[at++] = (uint8_t)(l->e[i].cached ? 1 : 0);
        int32_t att = l->e[i].attempts;
        memcpy(packed + at, &att, 4); at += 4;
    }
    int64_t need;
    ocb_enter();
    need = hl_check((const uint8_t *)l->mode, strlen(l->mode),
                    (const uint8_t *)l->task_id, strlen(l->task_id),
                    (int64_t)l->k, packed, at, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || need < 0) return NULL;
    if (!need) return NULL;
    char *p = malloc((size_t)need + 1);
    if (!p) return NULL;
    packed = malloc(len);
    if (!packed) { free(p); return NULL; }
    at = 0;
    memcpy(packed + at, &cnt, 4); at += 4;
    for (int i = 0; i < l->n; i++) {
        packed[at++] = (uint8_t)(l->e[i].session ? 1 : 0);
        uint32_t ll = (uint32_t)strlen(l->e[i].label);
        memcpy(packed + at, &ll, 4); at += 4;
        memcpy(packed + at, l->e[i].label, ll); at += ll;
        uint64_t bits;
        memcpy(&bits, &l->e[i].usd, 8);
        memcpy(packed + at, &bits, 8); at += 8;
        packed[at++] = (uint8_t)(l->e[i].cached ? 1 : 0);
        int32_t att = l->e[i].attempts;
        memcpy(packed + at, &att, 4); at += 4;
    }
    ocb_enter();
    int64_t r = hl_check((const uint8_t *)l->mode, strlen(l->mode),
                         (const uint8_t *)l->task_id, strlen(l->task_id),
                         (int64_t)l->k, packed, at, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || r != need) { free(p); return NULL; }
    p[need] = 0;
    return p;
}

#endif /* OC_BLOOD */
