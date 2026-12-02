/* test_noise.c - oc_noise against upstream's pinned vectors (packages/core/test/fixture).
 *   test_noise VECTORS.json TRANSCRIPT.json
 * 1. every Noise_XX_25519_AESGCM_SHA256 vector (snow @ 8ac60f5: cacophony + snow),
 *    handshake and transport, both directions, plus the final handshake hash;
 * 2. the pinned opencode-link-v1 transcript, byte for byte (worker AND home side);
 * 3. negative checks: tampered message 2, wrong pinned home key, bad frame tag. */
#include "oc_noise.h"
#include <jansson.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static size_t unhex(const char *s, uint8_t *out, size_t cap)
{
    size_t n = strlen(s) / 2;
    if (n > cap) return (size_t)-1;
    for (size_t i = 0; i < n; i++) { unsigned v; sscanf(s + 2 * i, "%2x", &v); out[i] = (uint8_t)v; }
    return n;
}
static void tohex(const uint8_t *b, size_t n, char *out)
{
    for (size_t i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", b[i]);
    out[2 * n] = 0;
}
static const char *S(json_t *o, const char *k) { return json_string_value(json_object_get(o, k)); }
static int eqhex(const uint8_t *b, long n, const char *want)
{
    static char h[2 * OC_NOISE_MAX + 1];
    if (n < 0) return 0;
    tohex(b, (size_t)n, h);
    return strcmp(h, want) == 0;
}

static void run_vector(json_t *v, const char *file)
{
    uint8_t pro[256], k[32], pl[4096], ct[4096], out[4096];
    oc_x25519 is, ie, rs, re;
    oc_noise I, R;
    oc_cipher is_, ir, rs_, rr;
    size_t pn;
    CHECK(!strcmp(S(v, "protocol_name"), "Noise_XX_25519_AESGCM_SHA256"), "%s name", file);
    unhex(S(v, "init_static"), k, 32); oc_x25519_from_priv(&is, k);
    unhex(S(v, "init_ephemeral"), k, 32); oc_x25519_from_priv(&ie, k);
    unhex(S(v, "resp_static"), k, 32); oc_x25519_from_priv(&rs, k);
    unhex(S(v, "resp_ephemeral"), k, 32); oc_x25519_from_priv(&re, k);
    pn = unhex(S(v, "init_prologue"), pro, sizeof pro);
    oc_noise_init(&I, 1, pro, pn, &is, &ie);
    pn = unhex(S(v, "resp_prologue"), pro, sizeof pro);
    oc_noise_init(&R, 0, pro, pn, &rs, &re);
    json_t *msgs = json_object_get(v, "messages");
    size_t i; json_t *m;
    json_array_foreach(msgs, i, m) {
        size_t n = unhex(S(m, "payload"), pl, sizeof pl);
        long c, p;
        int from_i = (i % 2 == 0);
        if (i < 3) {
            c = oc_noise_write(from_i ? &I : &R, pl, n, ct, sizeof ct);
            CHECK(eqhex(ct, c, S(m, "ciphertext")), "%s msg %zu ciphertext", file, i);
            p = oc_noise_read(from_i ? &R : &I, ct, (size_t)c, out, sizeof out);
            CHECK(p == (long)n && !memcmp(out, pl, n), "%s msg %zu read", file, i);
            CHECK(!memcmp(I.h, R.h, 32), "%s msg %zu hash agree", file, i);
            if (i == 2) {
                const char *hh = S(v, "handshake_hash");
                if (hh) CHECK(eqhex(I.h, 32, hh), "%s handshake hash", file);
                oc_noise_split(&I, &is_, &ir);
                oc_noise_split(&R, &rs_, &rr);
            }
        } else {
            c = oc_cipher_encrypt(from_i ? &is_ : &rs_, NULL, 0, pl, n, ct, sizeof ct);
            CHECK(eqhex(ct, c, S(m, "ciphertext")), "%s msg %zu transport ciphertext", file, i);
            p = oc_cipher_decrypt(from_i ? &rr : &ir, NULL, 0, ct, (size_t)c, out, sizeof out);
            CHECK(p == (long)n && !memcmp(out, pl, n), "%s msg %zu transport read", file, i);
        }
    }
    printf("vector %s: %zu messages\n", file, json_array_size(msgs));
}

static void run_transcript(json_t *t)
{
    json_t *in = json_object_get(t, "inputs"), *want = json_object_get(t, "outputs");
    uint8_t b[32], m1[32], m2[192], m3[193], ct[4096], pt[4096], secret[32];
    oc_ident hid, wid; oc_x25519 hs, he, ws, we;
    oc_link W; oc_link_home H;
    long n; int more;
    const char *prologue = S(in, "prologue");
    CHECK(!strcmp(prologue, "opencode-link-v1"), "prologue");
    unhex(S(in, "home_seed"), b, 32); oc_ident_from_seed(&hid, b);
    unhex(S(in, "worker_seed"), b, 32); oc_ident_from_seed(&wid, b);
    unhex(S(in, "home_static"), b, 32); oc_x25519_from_priv(&hs, b);
    unhex(S(in, "home_ephemeral"), b, 32); oc_x25519_from_priv(&he, b);
    unhex(S(in, "worker_static"), b, 32); oc_x25519_from_priv(&ws, b);
    unhex(S(in, "worker_ephemeral"), b, 32); oc_x25519_from_priv(&we, b);
    unhex(S(in, "secret"), secret, 32);
    CHECK(eqhex(hid.pub, 32, S(want, "home_identity")), "home_identity");
    CHECK(eqhex(wid.pub, 32, S(want, "worker_identity")), "worker_identity");

    oc_link_dial_init(&W, &wid, hid.pub, secret, &ws, &we);
    oc_link_home_init(&H, &hid, &hs, &he);
    CHECK(oc_link_msg1(&W, m1) == 32 && eqhex(m1, 32, S(want, "message_1")), "message_1");
    CHECK(oc_link_home_msg2(&H, m1, 32, m2) == 192 && eqhex(m2, 192, S(want, "message_2")), "message_2");
    CHECK(oc_link_msg3(&W, m2, 192, m3) == 193 && eqhex(m3, 193, S(want, "message_3")), "message_3");
    CHECK(oc_link_home_msg3(&H, m3, 193) == 0, "home reads message 3");
    CHECK(!memcmp(H.peer, wid.pub, 32) && H.has_secret == 1 && !memcmp(H.secret, secret, 32), "home sees id+secret");

    const char *mach = S(in, "machine");
    n = oc_link_home_seal(&H, (const uint8_t *)mach, strlen(mach), ct, sizeof ct);
    CHECK(eqhex(ct, n, S(want, "welcome")), "welcome");
    CHECK(oc_link_welcome(&W, ct, (size_t)n) == 0 && !strcmp(W.machine, mach), "worker reads welcome");

    const char *hello = S(in, "hello");
    n = oc_link_seal(&W, 0, (const uint8_t *)hello, strlen(hello), ct, sizeof ct);
    CHECK(eqhex(ct, n, S(want, "hello")), "hello frame");
    long p = oc_link_home_open(&H, ct, (size_t)n, pt, sizeof pt);
    CHECK(p == (long)strlen(hello) + 1 && pt[0] == 0 && !memcmp(pt + 1, hello, strlen(hello)), "home reads hello");

    const char *down = S(in, "to_worker");
    pt[0] = 0; memcpy(pt + 1, down, strlen(down));
    n = oc_link_home_seal(&H, pt, strlen(down) + 1, ct, sizeof ct);
    CHECK(eqhex(ct, n, S(want, "to_worker")), "to_worker frame");
    p = oc_link_open(&W, ct, (size_t)n, &more, pt, sizeof pt);
    CHECK(p == (long)strlen(down) && !more && !memcmp(pt, down, (size_t)p), "worker reads to_worker");

    const char *up = S(in, "to_home");
    n = oc_link_seal(&W, 0, (const uint8_t *)up, strlen(up), ct, sizeof ct);
    CHECK(eqhex(ct, n, S(want, "to_home")), "to_home frame");
    printf("transcript opencode-link-v1: 9 outputs checked\n");

    /* negatives */
    oc_link_dial_init(&W, &wid, hid.pub, secret, &ws, &we);
    oc_link_home_init(&H, &hid, &hs, &he);
    oc_link_msg1(&W, m1); oc_link_home_msg2(&H, m1, 32, m2);
    m2[100] ^= 1;
    CHECK(oc_link_msg3(&W, m2, 192, m3) < 0, "tampered message 2 refused");
    uint8_t other[32]; memset(other, 9, 32);
    oc_link_dial_init(&W, &wid, other, NULL, &ws, &we);
    oc_link_home_init(&H, &hid, &hs, &he);
    oc_link_msg1(&W, m1); oc_link_home_msg2(&H, m1, 32, m2);
    CHECK(oc_link_msg3(&W, m2, 192, m3) < 0, "unpinned home key refused");
    oc_link_dial_init(&W, &wid, hid.pub, NULL, NULL, NULL);   /* fresh keys, reconnect form */
    oc_link_home_init(&H, &hid, &hs, NULL);
    oc_link_msg1(&W, m1); oc_link_home_msg2(&H, m1, 32, m2);
    CHECK(oc_link_msg3(&W, m2, 192, m3) == 193 && oc_link_home_msg3(&H, m3, 193) == 0 && H.has_secret == 0,
          "fresh-key reconnect");
    pt[0] = 2; n = oc_link_home_seal(&H, pt, 5, ct, sizeof ct);
    CHECK(oc_link_open(&W, ct, (size_t)n, &more, pt, sizeof pt) < 0, "bad frame tag refused");
    oc_cipher c = {{0}, 1, 0}, d = {{0}, 1, 0};
    oc_cipher_rekey(&c); oc_cipher_rekey(&d);
    n = oc_cipher_encrypt(&c, NULL, 0, (const uint8_t *)"x", 1, ct, sizeof ct);
    CHECK(oc_cipher_decrypt(&d, NULL, 0, ct, (size_t)n, pt, sizeof pt) == 1, "rekey symmetric");
    printf("negatives: done\n");
}

int main(int argc, char **argv)
{
    json_error_t e;
    if (argc < 3) { fprintf(stderr, "usage: test_noise VECTORS TRANSCRIPT\n"); return 2; }
    json_t *v = json_load_file(argv[1], 0, &e), *t = json_load_file(argv[2], 0, &e);
    if (!v || !t) { printf("FAIL load: %s\n", e.text); return 1; }
    const char *k; json_t *arr;
    json_object_foreach(v, k, arr) {
        size_t i; json_t *x;
        json_array_foreach(arr, i, x) run_vector(x, k);
    }
    run_transcript(t);
    json_decref(v); json_decref(t);
    printf("%s noise: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
