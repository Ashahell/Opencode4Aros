/* glue_noise.c - the four file-local pure helpers of
 * ocore/src/oc_noise.c (nonce96, proof_msg, ct_eq, valid_name),
 * unchanged in signature, on top of the Blood library
 * (blood/bq.blood). The Noise handshake, X25519, AES-GCM and
 * Ed25519 stay in C (OpenSSL); only the helpers are left out of
 * oc_noise.c under OC_BLOOD.
 *
 * The glue owns no buffer: it passes the caller's buffers by
 * length and checks blood_last_trap_code() under the lock
 * (ocb_lock.h) after every Blood call; a trap fails the helper,
 * as a C error does. */
#include <string.h>
#include "ocb.h"
#include "ocb_lock.h"

void nonce96(uint64_t n, uint8_t iv[12])
{
    ocb_enter();
    int64_t r = bq_nonce96(n, iv, 12);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 12) memset(iv, 0, 12);
}

size_t proof_msg(uint8_t *buf, const char *ctx, const uint8_t st[32], const uint8_t h[32])
{
    size_t need = strlen(ctx) + 64;
    ocb_enter();
    int64_t r = bq_proof_msg((const uint8_t *)ctx, strlen(ctx), st, 32, h, 32, buf, need);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != (int64_t)need) return 0;
    return need;
}

int ct_eq(const uint8_t *a, const uint8_t *b, size_t n)
{
    ocb_enter();
    int64_t r = bq_ct_eq(a, n, b, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && r == 1;
}

int valid_name(const char *s, size_t n)
{
    ocb_enter();
    int64_t r = bq_valid_name((const uint8_t *)s, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && r == 1;
}
