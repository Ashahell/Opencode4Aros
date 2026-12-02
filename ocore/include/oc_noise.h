/* oc_noise.h - Noise_XX_25519_AESGCM_SHA256 and the OpenCode machine-link
 * handshake (opencode-link-v1, wire protocol 3), on OpenSSL libcrypto.
 *
 * Mirrors packages/core/src/machine/{noise,link,frames}.ts @ 2.4.3.
 * All buffers are caller-owned; nothing here allocates except OpenSSL internals. */
#ifndef OC_NOISE_H
#define OC_NOISE_H
#include <stddef.h>
#include <stdint.h>

#define OC_NOISE_KEY  32
#define OC_NOISE_TAG  16
#define OC_NOISE_HASH 32
#define OC_NOISE_MAX  65535

typedef struct { uint8_t priv[32], pub[32]; } oc_x25519;

typedef struct {
    uint8_t  k[32];
    int      has_k;
    uint64_t n;
} oc_cipher;

typedef struct {
    int       initiator;
    int       step;          /* message index 0..3 */
    uint8_t   h[32], ck[32];
    oc_cipher c;
    oc_x25519 s, e;
    uint8_t   rs[32], re[32];
    int       has_rs, has_re;
} oc_noise;

/* Key pairs: from a 32-byte private key, or fresh random. 0 on success. */
int oc_x25519_from_priv(oc_x25519 *kp, const uint8_t priv[32]);
int oc_x25519_generate(oc_x25519 *kp);

/* `eph` may be NULL (fresh ephemeral). */
int oc_noise_init(oc_noise *ns, int initiator, const uint8_t *prologue, size_t plen,
                  const oc_x25519 *stat, const oc_x25519 *eph);
/* Section 5.3 WriteMessage / ReadMessage for the next XX message. Return the
 * output length, or -1 on any failure (the handshake is then dead). */
long oc_noise_write(oc_noise *ns, const uint8_t *payload, size_t plen, uint8_t *out, size_t cap);
long oc_noise_read(oc_noise *ns, const uint8_t *msg, size_t mlen, uint8_t *out, size_t cap);
/* After message 3: the two transport ciphers (send/recv from this side's view). */
int oc_noise_split(oc_noise *ns, oc_cipher *send, oc_cipher *recv);
void oc_noise_wipe(oc_noise *ns);

/* Transport messages (empty AD). Return length or -1. */
long oc_cipher_encrypt(oc_cipher *c, const uint8_t *ad, size_t adlen,
                       const uint8_t *pt, size_t ptlen, uint8_t *out, size_t cap);
long oc_cipher_decrypt(oc_cipher *c, const uint8_t *ad, size_t adlen,
                       const uint8_t *ct, size_t ctlen, uint8_t *out, size_t cap);
int oc_cipher_rekey(oc_cipher *c);

/* Ed25519 identity (deterministic signatures). */
typedef struct { uint8_t seed[32], pub[32]; } oc_ident;
int oc_ident_from_seed(oc_ident *id, const uint8_t seed[32]);
int oc_ident_generate(oc_ident *id);
int oc_ident_sign(const oc_ident *id, const uint8_t *msg, size_t len, uint8_t sig[64]);
int oc_ident_verify(const uint8_t pub[32], const uint8_t *msg, size_t len, const uint8_t sig[64]);

/* ---- machine link (worker = initiator) ---- */
#define OC_LINK_M1 32
#define OC_LINK_M2 192
#define OC_LINK_M3 193
#define OC_LINK_REKEY (1u << 20)

typedef struct {
    oc_noise  ns;
    oc_ident  id;
    uint8_t   home[32];      /* pinned home identity */
    uint8_t   secret[32];
    int       has_secret;
    oc_cipher send, recv;
    uint32_t  sent, received; /* rekey counters, welcome included */
    char      machine[64];
} oc_link;

/* Worker side. `stat`/`eph` NULL in production (fresh keys). */
int  oc_link_dial_init(oc_link *l, const oc_ident *id, const uint8_t home[32],
                       const uint8_t *secret /*32 or NULL*/,
                       const oc_x25519 *stat, const oc_x25519 *eph);
long oc_link_msg1(oc_link *l, uint8_t out[OC_LINK_M1]);
/* Reads message 2 (checks the home's proof against the pinned key), writes message 3. */
long oc_link_msg3(oc_link *l, const uint8_t *m2, size_t m2len, uint8_t out[OC_LINK_M3]);
/* Reads the welcome (machine name) into l->machine. 0 on success. */
int  oc_link_welcome(oc_link *l, const uint8_t *msg, size_t len);
/* One frame: tag byte (0 final / 1 more) + piece. Return ciphertext length or -1. */
long oc_link_seal(oc_link *l, int more, const uint8_t *piece, size_t n, uint8_t *out, size_t cap);
/* Opens one frame; *more gets the tag. Returns piece length (in out) or -1. */
long oc_link_open(oc_link *l, const uint8_t *ct, size_t n, int *more, uint8_t *out, size_t cap);

/* Home side, for tests (the C client never serves). */
typedef struct {
    oc_noise  ns;
    oc_ident  id;
    uint8_t   h1[32];
    uint8_t   peer[32], secret[32];
    int       has_secret;
    oc_cipher send, recv;
    uint32_t  sent, received;
} oc_link_home;
int  oc_link_home_init(oc_link_home *h, const oc_ident *id, const oc_x25519 *stat, const oc_x25519 *eph);
long oc_link_home_msg2(oc_link_home *h, const uint8_t *m1, size_t len, uint8_t out[OC_LINK_M2]);
int  oc_link_home_msg3(oc_link_home *h, const uint8_t *m3, size_t len);
long oc_link_home_seal(oc_link_home *h, const uint8_t *pt, size_t n, uint8_t *out, size_t cap);
long oc_link_home_open(oc_link_home *h, const uint8_t *ct, size_t n, uint8_t *out, size_t cap);
#endif
