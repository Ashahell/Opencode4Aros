/* oc_noise.c - Noise_XX_25519_AESGCM_SHA256 + opencode-link-v1, see oc_noise.h. */
#include "oc_noise.h"
#include <stdlib.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>

static const char PROTOCOL[] = "Noise_XX_25519_AESGCM_SHA256";

/* ---------------- primitives ---------------- */

static void sha256(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t out[32])
{
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    unsigned int len = 32;
    EVP_DigestInit_ex(c, EVP_sha256(), NULL);
    if (an) EVP_DigestUpdate(c, a, an);
    if (bn) EVP_DigestUpdate(c, b, bn);
    EVP_DigestFinal_ex(c, out, &len);
    EVP_MD_CTX_free(c);
}

/* HMAC-SHA256 from two digests: keeps us off the HMAC/EVP_MAC API churn. */
static void hmac(const uint8_t key[32], const uint8_t *d1, size_t n1, const uint8_t *d2, size_t n2,
                 uint8_t out[32])
{
    uint8_t ipad[64], opad[64], inner[32];
    memset(ipad, 0x36, 64); memset(opad, 0x5c, 64);
    for (int i = 0; i < 32; i++) { ipad[i] ^= key[i]; opad[i] ^= key[i]; }
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    unsigned int len = 32;
    EVP_DigestInit_ex(c, EVP_sha256(), NULL);
    EVP_DigestUpdate(c, ipad, 64);
    if (n1) EVP_DigestUpdate(c, d1, n1);
    if (n2) EVP_DigestUpdate(c, d2, n2);
    EVP_DigestFinal_ex(c, inner, &len);
    EVP_DigestInit_ex(c, EVP_sha256(), NULL);
    EVP_DigestUpdate(c, opad, 64);
    EVP_DigestUpdate(c, inner, 32);
    EVP_DigestFinal_ex(c, out, &len);
    EVP_MD_CTX_free(c);
    OPENSSL_cleanse(ipad, 64); OPENSSL_cleanse(opad, 64); OPENSSL_cleanse(inner, 32);
}

/* Section 4.3 HKDF, two outputs. */
static void hkdf2(const uint8_t ck[32], const uint8_t *ikm, size_t n, uint8_t o1[32], uint8_t o2[32])
{
    uint8_t tk[32], one = 1, two = 2;
    hmac(ck, ikm, n, NULL, 0, tk);
    hmac(tk, &one, 1, NULL, 0, o1);
    hmac(tk, o1, 32, &two, 1, o2);
    OPENSSL_cleanse(tk, 32);
}

int oc_x25519_from_priv(oc_x25519 *kp, const uint8_t priv[32])
{
    EVP_PKEY *k = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, priv, 32);
    size_t len = 32;
    if (!k) return -1;
    int ok = EVP_PKEY_get_raw_public_key(k, kp->pub, &len) == 1 && len == 32;
    EVP_PKEY_free(k);
    if (!ok) return -1;
    memcpy(kp->priv, priv, 32);
    return 0;
}

int oc_x25519_generate(oc_x25519 *kp)
{
    uint8_t p[32];
    if (RAND_bytes(p, 32) != 1) return -1;
    int r = oc_x25519_from_priv(kp, p);
    OPENSSL_cleanse(p, 32);
    return r;
}

static int dh(const oc_x25519 *kp, const uint8_t pub[32], uint8_t out[32])
{
    EVP_PKEY *a = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, kp->priv, 32);
    EVP_PKEY *b = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, pub, 32);
    EVP_PKEY_CTX *c = a ? EVP_PKEY_CTX_new(a, NULL) : NULL;
    size_t len = 32;
    int ok = a && b && c && EVP_PKEY_derive_init(c) == 1 && EVP_PKEY_derive_set_peer(c, b) == 1 &&
             EVP_PKEY_derive(c, out, &len) == 1 && len == 32;
    EVP_PKEY_CTX_free(c); EVP_PKEY_free(a); EVP_PKEY_free(b);
    return ok ? 0 : -1;
}

#ifndef OC_BLOOD
static void nonce96(uint64_t n, uint8_t iv[12])
{
    memset(iv, 0, 4);
    for (int i = 0; i < 8; i++) iv[4 + i] = (uint8_t)(n >> (56 - 8 * i));
}

#endif /* OC_BLOOD */
#ifdef OC_BLOOD
void nonce96(uint64_t n, uint8_t iv[12]);
#endif
static long gcm(int enc, const uint8_t k[32], uint64_t n, const uint8_t *ad, size_t adlen,
                const uint8_t *in, size_t inlen, uint8_t *out)
{
    uint8_t iv[12];
    int len = 0;
    long total = -1;
    nonce96(n, iv);
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    if (!c) return -1;
    if (EVP_CipherInit_ex(c, EVP_aes_256_gcm(), NULL, k, iv, enc) != 1) goto out;
    if (adlen && EVP_CipherUpdate(c, NULL, &len, ad, (int)adlen) != 1) goto out;
    if (enc) {
        long n1 = 0;
        if (inlen) { if (EVP_CipherUpdate(c, out, &len, in, (int)inlen) != 1) goto out; n1 = len; }
        if (EVP_CipherFinal_ex(c, out + n1, &len) != 1) goto out;
        n1 += len;
        if (EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, out + n1) != 1) goto out;
        total = n1 + 16;
    } else {
        long n1 = 0;
        size_t ctlen = inlen - 16;
        if (EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, 16, (void *)(in + ctlen)) != 1) goto out;
        if (ctlen) { if (EVP_CipherUpdate(c, out, &len, in, (int)ctlen) != 1) goto out; n1 = len; }
        if (EVP_CipherFinal_ex(c, out + n1, &len) != 1) goto out;  /* tag mismatch */
        total = n1 + len;
    }
out:
    EVP_CIPHER_CTX_free(c);
    return total;
}

long oc_cipher_encrypt(oc_cipher *c, const uint8_t *ad, size_t adlen,
                       const uint8_t *pt, size_t ptlen, uint8_t *out, size_t cap)
{
    if (!c->has_k) { if (cap < ptlen) return -1; if (ptlen) memmove(out, pt, ptlen); return (long)ptlen; }
    if (cap < ptlen + 16 || c->n == UINT64_MAX) return -1;
    long r = gcm(1, c->k, c->n, ad, adlen, pt, ptlen, out);
    if (r >= 0) c->n++;
    return r;
}

long oc_cipher_decrypt(oc_cipher *c, const uint8_t *ad, size_t adlen,
                       const uint8_t *ct, size_t ctlen, uint8_t *out, size_t cap)
{
    if (!c->has_k) { if (cap < ctlen) return -1; if (ctlen) memmove(out, ct, ctlen); return (long)ctlen; }
    if (ctlen < 16 || cap < ctlen - 16 || c->n == UINT64_MAX) return -1;
    long r = gcm(0, c->k, c->n, ad, adlen, ct, ctlen, out);
    if (r >= 0) c->n++;
    return r;
}

/* Section 4.2 REKEY: k = first 32 bytes of ENCRYPT(k, 2^64-1, empty, zeros). */
int oc_cipher_rekey(oc_cipher *c)
{
    uint8_t zeros[32] = {0}, out[48];
    if (gcm(1, c->k, UINT64_MAX, NULL, 0, zeros, 32, out) != 48) return -1;
    memcpy(c->k, out, 32);
    OPENSSL_cleanse(out, sizeof out);
    return 0;
}

/* ---------------- symmetric state ---------------- */

static void mix_hash(oc_noise *ns, const uint8_t *d, size_t n) { sha256(ns->h, 32, d, n, ns->h); }

static void mix_key(oc_noise *ns, const uint8_t ikm[32])
{
    uint8_t k[32];
    hkdf2(ns->ck, ikm, 32, ns->ck, k);
    memcpy(ns->c.k, k, 32); ns->c.has_k = 1; ns->c.n = 0;
    OPENSSL_cleanse(k, 32);
}

static long enc_hash(oc_noise *ns, const uint8_t *pt, size_t n, uint8_t *out, size_t cap)
{
    long r = oc_cipher_encrypt(&ns->c, ns->h, 32, pt, n, out, cap);
    if (r >= 0) mix_hash(ns, out, (size_t)r);
    return r;
}

static long dec_hash(oc_noise *ns, const uint8_t *ct, size_t n, uint8_t *out, size_t cap)
{
    uint8_t h[32];
    memcpy(h, ns->h, 32);
    long r = oc_cipher_decrypt(&ns->c, h, 32, ct, n, out, cap);
    if (r >= 0) mix_hash(ns, ct, n);
    return r;
}

static int mix_dh(oc_noise *ns, const oc_x25519 *kp, const uint8_t pub[32])
{
    uint8_t s[32];
    if (dh(kp, pub, s)) return -1;
    mix_key(ns, s);
    OPENSSL_cleanse(s, 32);
    return 0;
}

int oc_noise_init(oc_noise *ns, int initiator, const uint8_t *prologue, size_t plen,
                  const oc_x25519 *stat, const oc_x25519 *eph)
{
    memset(ns, 0, sizeof *ns);
    ns->initiator = initiator;
    memcpy(ns->h, PROTOCOL, sizeof PROTOCOL - 1);   /* 28 <= 32: zero padded */
    memcpy(ns->ck, ns->h, 32);
    mix_hash(ns, prologue, plen);
    ns->s = *stat;
    if (eph) ns->e = *eph; else if (oc_x25519_generate(&ns->e)) return -1;
    return 0;
}

/* XX:  -> e   <- e, ee, s, es   -> s, se */
long oc_noise_write(oc_noise *ns, const uint8_t *pl, size_t plen, uint8_t *out, size_t cap)
{
    size_t o = 0;
    long r;
    int mine = (ns->step % 2 == 0) == (ns->initiator != 0);
    if (!mine || ns->step > 2) return -1;
    if (ns->step == 0 || ns->step == 1) {               /* e */
        if (cap < 32) return -1;
        memcpy(out, ns->e.pub, 32); mix_hash(ns, out, 32); o = 32;
    }
    if (ns->step == 1) {                                  /* ee, s, es (responder) */
        if (mix_dh(ns, &ns->e, ns->re)) return -1;
        if ((r = enc_hash(ns, ns->s.pub, 32, out + o, cap - o)) < 0) return -1;
        o += (size_t)r;
        if (mix_dh(ns, &ns->s, ns->re)) return -1;
    } else if (ns->step == 2) {                           /* s, se (initiator) */
        if ((r = enc_hash(ns, ns->s.pub, 32, out, cap)) < 0) return -1;
        o += (size_t)r;
        if (mix_dh(ns, &ns->s, ns->re)) return -1;
    }
    if ((r = enc_hash(ns, pl, plen, out + o, cap - o)) < 0) return -1;
    ns->step++;
    return (long)(o + (size_t)r);
}

long oc_noise_read(oc_noise *ns, const uint8_t *m, size_t n, uint8_t *out, size_t cap)
{
    size_t o = 0;
    long r;
    int theirs = (ns->step % 2 == 0) == (ns->initiator == 0);
    if (!theirs || ns->step > 2) return -1;
    if (ns->step == 0 || ns->step == 1) {                 /* re */
        if (n < 32) return -1;
        memcpy(ns->re, m, 32); ns->has_re = 1; mix_hash(ns, m, 32); o = 32;
    }
    if (ns->step == 1) {                                  /* ee, s, es (initiator reads) */
        if (mix_dh(ns, &ns->e, ns->re)) return -1;
        if (n < o + 48) return -1;
        if (dec_hash(ns, m + o, 48, ns->rs, 32) != 32) return -1;
        ns->has_rs = 1; o += 48;
        if (mix_dh(ns, &ns->e, ns->rs)) return -1;
    } else if (ns->step == 2) {                           /* s, se (responder reads) */
        if (n < 48) return -1;
        if (dec_hash(ns, m, 48, ns->rs, 32) != 32) return -1;
        ns->has_rs = 1; o = 48;
        if (mix_dh(ns, &ns->e, ns->rs)) return -1;
    }
    if ((r = dec_hash(ns, m + o, n - o, out, cap)) < 0) return -1;
    ns->step++;
    return r;
}

int oc_noise_split(oc_noise *ns, oc_cipher *send, oc_cipher *recv)
{
    uint8_t k1[32], k2[32];
    if (ns->step != 3) return -1;
    hkdf2(ns->ck, NULL, 0, k1, k2);
    memset(send, 0, sizeof *send); memset(recv, 0, sizeof *recv);
    memcpy(send->k, ns->initiator ? k1 : k2, 32); send->has_k = 1;
    memcpy(recv->k, ns->initiator ? k2 : k1, 32); recv->has_k = 1;
    OPENSSL_cleanse(k1, 32); OPENSSL_cleanse(k2, 32);
    return 0;
}

void oc_noise_wipe(oc_noise *ns) { OPENSSL_cleanse(ns, sizeof *ns); }

/* ---------------- Ed25519 ---------------- */

int oc_ident_from_seed(oc_ident *id, const uint8_t seed[32])
{
    EVP_PKEY *k = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, seed, 32);
    size_t len = 32;
    if (!k) return -1;
    int ok = EVP_PKEY_get_raw_public_key(k, id->pub, &len) == 1 && len == 32;
    EVP_PKEY_free(k);
    if (!ok) return -1;
    memcpy(id->seed, seed, 32);
    return 0;
}

int oc_ident_generate(oc_ident *id)
{
    uint8_t s[32];
    if (RAND_bytes(s, 32) != 1) return -1;
    int r = oc_ident_from_seed(id, s);
    OPENSSL_cleanse(s, 32);
    return r;
}

int oc_ident_sign(const oc_ident *id, const uint8_t *msg, size_t len, uint8_t sig[64])
{
    EVP_PKEY *k = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, id->seed, 32);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    size_t sl = 64;
    int ok = k && c && EVP_DigestSignInit(c, NULL, NULL, NULL, k) == 1 &&
             EVP_DigestSign(c, sig, &sl, msg, len) == 1 && sl == 64;
    EVP_MD_CTX_free(c); EVP_PKEY_free(k);
    return ok ? 0 : -1;
}

int oc_ident_verify(const uint8_t pub[32], const uint8_t *msg, size_t len, const uint8_t sig[64])
{
    EVP_PKEY *k = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    int ok = k && c && EVP_DigestVerifyInit(c, NULL, NULL, NULL, k) == 1 &&
             EVP_DigestVerify(c, sig, 64, msg, len) == 1;
    EVP_MD_CTX_free(c); EVP_PKEY_free(k);
    return ok ? 0 : -1;
}

/* ---------------- machine link ---------------- */

static const char PROLOGUE[] = "opencode-link-v1";
static const char HOME_CTX[] = "opencode-link-v1/home:";
static const char MACH_CTX[] = "opencode-link-v1/machine:";

/* ctx || static || h, signed or verified. In Blood under
 * OC_BLOOD (blood/bq.blood + glue_noise.c). */
#ifndef OC_BLOOD
static size_t proof_msg(uint8_t *buf, const char *ctx, const uint8_t st[32], const uint8_t h[32])
{
    size_t n = strlen(ctx);
    memcpy(buf, ctx, n); memcpy(buf + n, st, 32); memcpy(buf + n + 32, h, 32);
    return n + 64;
}

static int ct_eq(const uint8_t *a, const uint8_t *b, size_t n) { return CRYPTO_memcmp(a, b, n) == 0; }
#endif /* OC_BLOOD */
#ifdef OC_BLOOD
void nonce96(uint64_t n, uint8_t iv[12]);
size_t proof_msg(uint8_t *buf, const char *ctx, const uint8_t st[32], const uint8_t h[32]);
int ct_eq(const uint8_t *a, const uint8_t *b, size_t n);
int valid_name(const char *s, size_t n);
#endif

int oc_link_dial_init(oc_link *l, const oc_ident *id, const uint8_t home[32], const uint8_t *secret,
                      const oc_x25519 *stat, const oc_x25519 *eph)
{
    oc_x25519 s;
    memset(l, 0, sizeof *l);
    l->id = *id;
    memcpy(l->home, home, 32);
    if (secret) { memcpy(l->secret, secret, 32); l->has_secret = 1; }
    if (stat) s = *stat; else if (oc_x25519_generate(&s)) return -1;
    int r = oc_noise_init(&l->ns, 1, (const uint8_t *)PROLOGUE, sizeof PROLOGUE - 1, &s, eph);
    OPENSSL_cleanse(&s, sizeof s);
    return r;
}

long oc_link_msg1(oc_link *l, uint8_t out[OC_LINK_M1])
{
    return oc_noise_write(&l->ns, NULL, 0, out, OC_LINK_M1) == OC_LINK_M1 ? OC_LINK_M1 : -1;
}

long oc_link_msg3(oc_link *l, const uint8_t *m2, size_t m2len, uint8_t out[OC_LINK_M3])
{
    uint8_t h1[32], pl[96], buf[128], p3[32 + 64 + 1 + 32];
    if (m2len != OC_LINK_M2) return -1;
    memcpy(h1, l->ns.h, 32);
    if (oc_noise_read(&l->ns, m2, m2len, pl, sizeof pl) != 96) return -1;
    if (!ct_eq(pl, l->home, 32)) return -1;
    size_t n = proof_msg(buf, HOME_CTX, l->ns.rs, h1);
    if (oc_ident_verify(l->home, buf, n, pl + 32)) return -1;
    n = proof_msg(buf, MACH_CTX, l->ns.s.pub, l->ns.h);
    memcpy(p3, l->id.pub, 32);
    if (oc_ident_sign(&l->id, buf, n, p3 + 32)) return -1;
    p3[96] = (uint8_t)(l->has_secret ? 1 : 0);
    memcpy(p3 + 97, l->secret, 32);                       /* zeros on reconnect */
    long r = oc_noise_write(&l->ns, p3, sizeof p3, out, OC_LINK_M3);
    OPENSSL_cleanse(p3, sizeof p3);
    if (r != OC_LINK_M3 || oc_noise_split(&l->ns, &l->send, &l->recv)) return -1;
    oc_noise_wipe(&l->ns);
    return r;
}

static int counted(oc_cipher *c, uint32_t *ctr)
{
    return (++*ctr % OC_LINK_REKEY == 0) ? oc_cipher_rekey(c) : 0;
}

#ifndef OC_BLOOD
static int valid_name(const char *s, size_t n)
{
    if (n < 2 || n > 63 || s[0] < 'a' || s[0] > 'z') return 0;
    for (size_t i = 1; i < n; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-')) return 0;
    return !(n == 5 && !memcmp(s, "local", 5));
}

#endif /* OC_BLOOD */

int oc_link_welcome(oc_link *l, const uint8_t *msg, size_t len)
{
    uint8_t name[80];
    if (len > sizeof name + 16) return -1;
    long n = oc_cipher_decrypt(&l->recv, NULL, 0, msg, len, name, sizeof name);
    if (n < 0 || counted(&l->recv, &l->received)) return -1;
    if (!valid_name((const char *)name, (size_t)n)) return -1;
    memcpy(l->machine, name, (size_t)n); l->machine[n] = 0;
    return 0;
}

long oc_link_seal(oc_link *l, int more, const uint8_t *piece, size_t n, uint8_t *out, size_t cap)
{
    uint8_t *fr;                            /* a full frame is larger than an AROS task's stack */
    if (n > OC_NOISE_MAX - 1 - 16 || !(fr = malloc(n + 1))) return -1;
    fr[0] = (uint8_t)(more ? 1 : 0);
    memcpy(fr + 1, piece, n);
    long r = oc_cipher_encrypt(&l->send, NULL, 0, fr, n + 1, out, cap);
    free(fr);
    if (r < 0 || counted(&l->send, &l->sent)) return -1;
    return r;
}

long oc_link_open(oc_link *l, const uint8_t *ct, size_t n, int *more, uint8_t *out, size_t cap)
{
    uint8_t *fr;
    if (n < 17 || n > OC_NOISE_MAX || !(fr = malloc(n))) return -1;
    long r = oc_cipher_decrypt(&l->recv, NULL, 0, ct, n, fr, n), len = -1;
    if (r >= 1 && !counted(&l->recv, &l->received) && fr[0] <= 1 && (size_t)(r - 1) <= cap
        && (fr[0] == 0 || r - 1 == 65518)) {
        len = r - 1;
        *more = fr[0];
        memcpy(out, fr + 1, (size_t)len);
    }
    free(fr);
    return len;
}

/* ---- home side (tests only) ---- */

int oc_link_home_init(oc_link_home *h, const oc_ident *id, const oc_x25519 *stat, const oc_x25519 *eph)
{
    memset(h, 0, sizeof *h);
    h->id = *id;
    return oc_noise_init(&h->ns, 0, (const uint8_t *)PROLOGUE, sizeof PROLOGUE - 1, stat, eph);
}

long oc_link_home_msg2(oc_link_home *h, const uint8_t *m1, size_t len, uint8_t out[OC_LINK_M2])
{
    uint8_t tmp[1], buf[128], pl[96];
    if (len != OC_LINK_M1 || oc_noise_read(&h->ns, m1, len, tmp, sizeof tmp) != 0) return -1;
    memcpy(h->h1, h->ns.h, 32);
    size_t n = proof_msg(buf, HOME_CTX, h->ns.s.pub, h->h1);
    memcpy(pl, h->id.pub, 32);
    if (oc_ident_sign(&h->id, buf, n, pl + 32)) return -1;
    return oc_noise_write(&h->ns, pl, sizeof pl, out, OC_LINK_M2) == OC_LINK_M2 ? OC_LINK_M2 : -1;
}

int oc_link_home_msg3(oc_link_home *h, const uint8_t *m3, size_t len)
{
    uint8_t h2[32], pl[129], buf[128];
    if (len != OC_LINK_M3) return -1;
    memcpy(h2, h->ns.h, 32);
    if (oc_noise_read(&h->ns, m3, len, pl, sizeof pl) != 129) return -1;
    size_t n = proof_msg(buf, MACH_CTX, h->ns.rs, h2);
    if (oc_ident_verify(pl, buf, n, pl + 32)) return -1;
    memcpy(h->peer, pl, 32);
    h->has_secret = pl[96];
    memcpy(h->secret, pl + 97, 32);
    if (oc_noise_split(&h->ns, &h->send, &h->recv)) return -1;
    oc_noise_wipe(&h->ns);
    return 0;
}

long oc_link_home_seal(oc_link_home *h, const uint8_t *pt, size_t n, uint8_t *out, size_t cap)
{
    long r = oc_cipher_encrypt(&h->send, NULL, 0, pt, n, out, cap);
    return (r < 0 || counted(&h->send, &h->sent)) ? -1 : r;
}

long oc_link_home_open(oc_link_home *h, const uint8_t *ct, size_t n, uint8_t *out, size_t cap)
{
    long r = oc_cipher_decrypt(&h->recv, NULL, 0, ct, n, out, cap);
    return (r < 0 || counted(&h->recv, &h->received)) ? -1 : r;
}
