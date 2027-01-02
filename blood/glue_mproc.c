/* glue_mproc.c - the oc_mproc_cmdline interface of ocore/include/oc_mproc.h,
 * unchanged, on top of the Blood library (blood/bp.blood): the AROS Shell
 * command-line quoting. Process starting, pipes and waiting stay in C
 * (ocore/src/oc_mproc.c, only oc_mproc_cmdline is left out under OC_BLOOD).
 *
 * The glue owns every buffer: it packs the C's json array into the
 * u32-LE length-prefixed buffer bp_cmdline expects and checks
 * blood_last_trap_code() under the lock (ocb_lock.h) after the call; a
 * trap fails the line, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "ocb.h"
#include "ocb_lock.h"

int oc_mproc_cmdline(const char *shell, const json_t *argv, char *out, size_t n)
{
    if (!argv || !json_is_array(argv)) return -1;
    size_t na = json_array_size(argv);
    if (!na) return -1;
    /* pack the array: every element must be a string, as in the C */
    size_t sz = 0, cap = 0;
    unsigned char *q = NULL;
    for (size_t i = 0; i < na; i++) {
        const char *s = json_string_value(json_array_get(argv, i));
        if (!s) { free(q); return -1; }
        size_t need = 4 + strlen(s);
        if (sz + need > cap) {
            size_t nc = (sz + need) * 2 + 64;
            unsigned char *np = realloc(q, nc);
            if (!np) { free(q); return -1; }
            q = np; cap = nc;
        }
        unsigned char *p = q + sz;
        size_t l = strlen(s);
        p[0] = (unsigned char)l; p[1] = (unsigned char)(l >> 8);
        p[2] = (unsigned char)(l >> 16); p[3] = (unsigned char)(l >> 24);
        memcpy(p + 4, s, l);
        sz += need;
    }
    int64_t r;
    ocb_enter();
    r = bp_cmdline(shell ? 1 : 0, (const uint8_t *)(shell ? shell : ""), shell ? strlen(shell) : 0,
                   q, sz, (uint8_t *)out, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(q);
    if (trap != 0 || r < 0 || (size_t)r >= n) return -1;
    out[r] = 0;
    return 0;
}
