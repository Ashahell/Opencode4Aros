/* glue_mproc.c - the pure halves of ocore/src/oc_mproc.c, unchanged,
 * on top of the Blood library (blood/bp.blood): the AROS Shell
 * command-line quoting, the output-run slicing, the signal names and
 * the exit code. Process starting, pipes and waiting stay in C
 * (ocore/src/oc_mproc.c, only the pure decisions are left out under
 * OC_BLOOD; the C side packs the run list and owns the buffers).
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

/* The output-run slicing: the C packs its runs (u32 count, then per
 * run a u8 err flag and a u64-LE end) and Blood decides which run
 * covers `from`. Returns the byte count, or -1 when no run covers
 * it; *is_err is 1 for stderr. */
int oc_mproc_output_decision(const unsigned char *packed, size_t packed_len,
                             size_t total, int tofile, size_t from, size_t max,
                             int *is_err, size_t *n)
{
    unsigned char flag[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bp_output_at(packed, packed_len, (int64_t)total, tofile ? 1 : 0,
                     (int64_t)from, (int64_t)max, flag, sizeof flag);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    *is_err = flag[0] != 0;
    *n = (size_t)r;
    return 0;
}

/* The exit code: -1 when a signal name is set, else the code. */
int oc_mproc_code_decision(int has_signal, int code)
{
    int64_t r;
    ocb_enter();
    r = bp_exit_code(has_signal ? 1 : 0, code);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? code : (int)r;
}

/* The signal name for a host signal number, size-first. */
void oc_mproc_signame(int s, char *buf, size_t n)
{
    if (!n) return;
    const uint8_t empty[1] = { 0 };
    int64_t need;
    ocb_enter();
    need = bp_signame(s, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0 || (size_t)need >= n) { buf[0] = 0; return; }
    ocb_enter();
    int64_t r = bp_signame(s, (uint8_t *)buf, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { buf[0] = 0; return; }
    buf[r] = 0;
}
