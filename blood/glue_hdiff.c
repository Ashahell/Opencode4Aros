/* glue_hdiff.c - the unified diff of the Harness² harness
 * (h2/h2_diff.c), unchanged, on top of the Blood library
 * (blood/hd.blood): splitlines, SequenceMatcher opcodes and
 * grouped unified output. The h2_sb buffer stays in C. Every
 * Blood call runs under the lock (ocb_lock.h) and a trap
 * fails the diff, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include "h2_diff.h"
#include "h2_util.h"
#include "ocb.h"
#include "ocb_lock.h"

#ifdef OC_BLOOD

void h2_unified_diff(h2_sb *o, const char *atext, const char *btext, const char *fromfile, const char *tofile)
{
    int64_t need;
    ocb_enter();
    need = hd_diff((const uint8_t *)atext, strlen(atext),
                   (const uint8_t *)btext, strlen(btext),
                   (const uint8_t *)fromfile, strlen(fromfile),
                   (const uint8_t *)tofile, strlen(tofile), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) return;
    char *p = malloc((size_t)need + 1);
    if (!p) return;
    ocb_enter();
    int64_t r = hd_diff((const uint8_t *)atext, strlen(atext),
                        (const uint8_t *)btext, strlen(btext),
                        (const uint8_t *)fromfile, strlen(fromfile),
                        (const uint8_t *)tofile, strlen(tofile), (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); return; }
    h2_sb_putn(o, p, (size_t)need);
    free(p);
}

#endif /* OC_BLOOD */
