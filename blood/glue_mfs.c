/* glue_mfs.c - the pure exported interface of ocore/include/oc_mfs.h,
 * unchanged, on top of the Blood library (blood/bm.blood): the POSIX
 * <-> native path mapping and base64. The file calls (oc_mfs_call and
 * friends) stay in C (ocore/src/oc_mfs.c, only the four pure functions
 * are left out under OC_BLOOD).
 *
 * The glue owns every buffer and checks blood_last_trap_code() under
 * the lock (ocb_lock.h) after every Blood call; a trap fails the
 * call, as a C error does. The lock is never held while a malloc or
 * free runs. */
#include <stdlib.h>
#include <string.h>
#include "oc_mfs.h"
#include "ocb.h"
#include "ocb_lock.h"

static int64_t call_str(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t), const char *in, char *out, size_t n)
{
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)in, strlen(in), (uint8_t *)out, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0 || (size_t)r >= n) return -1;
    out[r] = 0;
    return 0;
}

int oc_mfs_native(const oc_mfs_cfg *c, const char *posix, char *out, size_t n)
{
    if (!posix || !*posix) return -1;
    int64_t r;
    ocb_enter();
    r = bm_native(c->aros ? 1 : 0, c->home ? 1 : 0,
                  (const uint8_t *)(c->home ? c->home : ""), c->home ? strlen(c->home) : 0,
                  (const uint8_t *)posix, strlen(posix), (uint8_t *)out, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0 || (size_t)r >= n) return -1;
    out[r] = 0;
    return 0;
}

int oc_mfs_posix(const char *native, char *out, size_t n)
{
    return (int)call_str(bm_posix, native, out, n);
}

long oc_b64_encode(const unsigned char *in, size_t n, char **out)
{
    char *p = malloc(4 * ((n + 2) / 3) + 1);
    if (!p) return -1;
    int64_t r;
    ocb_enter();
    r = bm_b64_encode(in, n, (uint8_t *)p, 4 * ((n + 2) / 3) + 1);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(p); return -1; }
    p[r] = 0;
    *out = p;
    return r;
}

long oc_b64_decode(const char *in, unsigned char **out)
{
    int64_t r;
    ocb_enter();
    r = bm_b64_decode((const uint8_t *)in, strlen(in), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    unsigned char *p = malloc((size_t)r + 1);
    if (!p) return -1;
    ocb_enter();
    int64_t r2 = bm_b64_decode((const uint8_t *)in, strlen(in), p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return -1; }
    *out = p;
    return r;
}
