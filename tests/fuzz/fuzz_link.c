/* fuzz_link.c - libFuzzer: the worker side of opencode-link-v1 on hostile input.
 * First byte picks the target: 0 message 2 (handshake + home proof), 1 a raw transport
 * frame, 2 a frame the real home sealed (tag byte and piece are fuzzer bytes), 3 the
 * welcome name (sealed by the home, so the name rules are reached). */
#include "oc_noise.h"
#include <string.h>

static oc_link W_m1, W_open;          /* worker after message 1 / after the welcome */
static oc_link_home H_open;
static uint8_t M2[OC_LINK_M2];

static void seed32(uint8_t *b, uint8_t v) { memset(b, v, 32); }

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    uint8_t s[32], m1[32], m3[OC_LINK_M3], ct[256], secret[32];
    oc_ident hid, wid; oc_x25519 hs, he, ws, we;
    seed32(s, 1); oc_ident_from_seed(&hid, s);
    seed32(s, 2); oc_ident_from_seed(&wid, s);
    seed32(s, 3); oc_x25519_from_priv(&hs, s);
    seed32(s, 4); oc_x25519_from_priv(&he, s);
    seed32(s, 5); oc_x25519_from_priv(&ws, s);
    seed32(s, 6); oc_x25519_from_priv(&we, s);
    seed32(secret, 7);
    oc_link W; oc_link_home H;
    oc_link_dial_init(&W, &wid, hid.pub, secret, &ws, &we);
    oc_link_home_init(&H, &hid, &hs, &he);
    oc_link_msg1(&W, m1);
    W_m1 = W;
    oc_link_home_msg2(&H, m1, 32, M2);
    oc_link_msg3(&W, M2, sizeof M2, m3);
    oc_link_home_msg3(&H, m3, sizeof m3);
    long n = oc_link_home_seal(&H, (const uint8_t *)"fuzz", 4, ct, sizeof ct);
    oc_link_welcome(&W, ct, (size_t)n);
    W_open = W; H_open = H;
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static uint8_t out[OC_NOISE_MAX + 64], ct[OC_NOISE_MAX + 64];
    if (size < 1) return 0;
    int mode = data[0] & 3, more;
    data++; size--;
    if (size > OC_NOISE_MAX) size = OC_NOISE_MAX;
    oc_link W; oc_link_home H;
    switch (mode) {
    case 0: {
        uint8_t m3[OC_LINK_M3], m2[OC_LINK_M2];
        W = W_m1;
        /* mostly the genuine message 2 with fuzzer bytes laid over it, plus odd lengths */
        memcpy(m2, M2, sizeof m2);
        memcpy(m2, data, size < sizeof m2 ? size : sizeof m2);
        oc_link_msg3(&W, m2, size < sizeof m2 ? size : sizeof m2, m3);
        break;
    }
    case 1:
        W = W_open;
        oc_link_open(&W, data, size, &more, out, sizeof out);
        break;
    case 2: {
        W = W_open; H = H_open;
        long n = oc_link_home_seal(&H, data, size, ct, sizeof ct);
        if (n > 0) oc_link_open(&W, ct, (size_t)n, &more, out, sizeof out);
        break;
    }
    case 3: {
        W = W_m1; H = H_open;
        /* a fresh worker that has done message 3 against the real home */
        uint8_t m3[OC_LINK_M3];
        oc_link_msg3(&W, M2, sizeof M2, m3);
        H = H_open;
        long n = oc_link_home_seal(&H, data, size, ct, sizeof ct);
        (void)n;
        break;
    }
    }
    return 0;
}
