/* glue_update.c - the pure halves of ocore/src/oc_update.c,
 * unchanged, on top of the Blood library (blood/bu.blood):
 * oc_update_cfg_set, oc_update_feed_url, oc_version_cmp,
 * oc_update_host_check, oc_update_cafile, oc_update_parse,
 * oc_update_message and the LHA byte helpers (crc16, le16, le32,
 * safe_rel). Downloads, the SHA-512 and Ed25519 verification,
 * and file I/O stay in C; jansson stays only as a syntax probe
 * so oc_update_parse keeps its "not a JSON object (%s)" error.
 *
 * The glue owns every buffer and checks blood_last_trap_code()
 * under the lock (ocb_lock.h) after every Blood call; a trap fails
 * the call, as a C error does. The lock is never held while a
 * malloc or free runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include <openssl/evp.h>
#ifdef __AROS__
#include <proto/dos.h>
#else
#include <sys/stat.h>
#endif
#include "oc_update.h"
#include "ocb.h"
#include "ocb_lock.h"

int oc_update_cfg_set(oc_update_cfg *c, const char *k, const char *v)
{
    int64_t f;
    ocb_enter();
    f = bu_cfg_field((const uint8_t *)k, strlen(k));
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || f == 0) return -1;
    if (f == 1) snprintf(c->channel, sizeof c->channel, "%s", v);
    else if (f == 2) snprintf(c->feed, sizeof c->feed, "%s", v);
    else if (f == 3) snprintf(c->ca, sizeof c->ca, "%s", v);
    else {
        int64_t r;
        ocb_enter();
        r = bu_cfg_check((const uint8_t *)v, strlen(v));
        trap = blood_last_trap_code();
        ocb_leave();
        if (trap != 0) return -1;
        c->check = r != 0;
    }
    return 0;
}

void oc_update_feed_url(const oc_update_cfg *c, const char *target, char *out, size_t cap)
{
    if (!cap) return;
    int64_t need;
    ocb_enter();
    need = bu_feed_url((const uint8_t *)c->feed, strlen(c->feed),
                       (const uint8_t *)c->channel, strlen(c->channel),
                       (const uint8_t *)target, strlen(target), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) { out[0] = 0; return; }
    char *p = malloc((size_t)need + 1);
    if (!p) { out[0] = 0; return; }
    ocb_enter();
    int64_t r = bu_feed_url((const uint8_t *)c->feed, strlen(c->feed),
                            (const uint8_t *)c->channel, strlen(c->channel),
                            (const uint8_t *)target, strlen(target), (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); out[0] = 0; return; }
    size_t n = (size_t)need < cap - 1 ? (size_t)need : cap - 1;
    memcpy(out, p, n);
    out[n] = 0;
    free(p);
}

int oc_version_cmp(const char *a, const char *b)
{
    int64_t r;
    ocb_enter();
    r = bu_version_cmp((const uint8_t *)a, strlen(a), (const uint8_t *)b, strlen(b));
    int trap = blood_last_trap_code();
    ocb_leave();
    return (trap != 0 || r == 0) ? 0 : (r < 0 ? -1 : 1);
}

int oc_update_host_check(const char *min, const char *max, const char *server)
{
    int64_t r;
    ocb_enter();
    r = bu_host_check((const uint8_t *)(min ? min : ""), min ? strlen(min) : 0,
                      (const uint8_t *)(max ? max : ""), max ? strlen(max) : 0,
                      server ? 1 : 0, (const uint8_t *)(server ? server : ""), server ? strlen(server) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

/* ---- OCUpdate argument parsing (blood/ba.blood) ---- */

static int read_u32(const uint8_t *p, size_t *at)
{
    uint32_t v = (uint32_t)p[*at] | ((uint32_t)p[*at + 1] << 8) |
                 ((uint32_t)p[*at + 2] << 16) | ((uint32_t)p[*at + 3] << 24);
    *at += 4;
    return (int32_t)v;
}

static int read_opt(const uint8_t *p, size_t *at, size_t total, char *buf, size_t bufcap)
{
    int l = read_u32(p, at);
    if (l == -1) { if (bufcap) buf[0] = 0; return 0; }
    if ((size_t)l > total - *at || (size_t)l >= bufcap) return -1;
    memcpy(buf, p + *at, (size_t)l);
    buf[l] = 0;
    *at += (size_t)l;
    return 1;
}

/* Parse argv[1..] like OCUpdate's main loop. On success fills cmd,
 * dir, host, wait, run and applies settings through
 * oc_update_cfg_set; returns 0. Returns 1 after printing the
 * "OCUpdate: ..." failure, or 2 when no command was given (the
 * caller prints the usage line). */
int oc_update_parse_args(oc_update_cfg *cfg, int argc, char **argv,
                         const char **cmd, char *dir, size_t dirn,
                         char *host, size_t hostn, int *wait, int *run)
{
    size_t need = 4;
    for (int i = 1; i < argc; i++) need += 4 + strlen(argv[i]);
    uint8_t *pack = malloc(need);
    if (!pack) return 1;
    size_t at = 0;
    pack[at++] = (uint8_t)(argc - 1); pack[at++] = 0; pack[at++] = 0; pack[at++] = 0;
    for (int i = 1; i < argc; i++) {
        size_t l = strlen(argv[i]);
        pack[at++] = (uint8_t)l; pack[at++] = (uint8_t)(l >> 8); pack[at++] = 0; pack[at++] = 0;
        memcpy(pack + at, argv[i], l); at += l;
    }
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = ba_parse_args(pack, need, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(pack);
    if (trap != 0 || r < 0) return 1;
    uint8_t *out = malloc((size_t)r);
    if (!out) return 1;
    /* re-pack and call again for the payload */
    pack = malloc(need);
    if (!pack) { free(out); return 1; }
    at = 0;
    pack[at++] = (uint8_t)(argc - 1); pack[at++] = 0; pack[at++] = 0; pack[at++] = 0;
    for (int i = 1; i < argc; i++) {
        size_t l = strlen(argv[i]);
        pack[at++] = (uint8_t)l; pack[at++] = (uint8_t)(l >> 8); pack[at++] = 0; pack[at++] = 0;
        memcpy(pack + at, argv[i], l); at += l;
    }
    ocb_enter();
    int64_t r2 = ba_parse_args(pack, need, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(pack);
    if (trap != 0 || r2 != r) { free(out); return 1; }
    size_t pos = 0;
    int flags = read_u32(out, &pos);
    *wait = (flags & 1) != 0;
    *run = (flags & 2) != 0;
    char cmdbuf[128], dirbuf[1024], hostbuf[128];
    int have_cmd = read_opt(out, &pos, (size_t)r, cmdbuf, sizeof cmdbuf);
    int have_dir = read_opt(out, &pos, (size_t)r, dirbuf, sizeof dirbuf);
    int have_host = read_opt(out, &pos, (size_t)r, hostbuf, sizeof hostbuf);
    if (have_cmd < 0 || have_dir < 0 || have_host < 0) { free(out); return 1; }
    int nset = read_u32(out, &pos);
    for (int i = 0; i < nset; i++) {
        char k[128], v[1024];
        if (read_opt(out, &pos, (size_t)r, k, sizeof k) <= 0 ||
            read_opt(out, &pos, (size_t)r, v, sizeof v) <= 0) { free(out); return 1; }
        if (oc_update_cfg_set(cfg, k, v)) {
            printf("OCUpdate: unknown setting %s\n", k);
            free(out);
            return 1;
        }
    }
    char errbuf[256];
    int have_err = read_opt(out, &pos, (size_t)r, errbuf, sizeof errbuf);
    free(out);
    if (have_err > 0) {
        if (!strcmp(errbuf, "usage")) return 2;
        printf("OCUpdate: %s\n", errbuf);
        return 1;
    }
    if (have_dir > 0) snprintf(dir, dirn, "%s", dirbuf);
    if (have_host > 0) snprintf(host, hostn, "%s", hostbuf);
    *cmd = have_cmd > 0 ? cmdbuf : NULL;
    /* cmdbuf is stack-local: copy it out through a static */
    static char static_cmd[128];
    if (have_cmd > 0) { snprintf(static_cmd, sizeof static_cmd, "%s", cmdbuf); *cmd = static_cmd; }
    return 0;
}

/* ---- the remaining pure halves (blood/bu.blood) ---- */

static int bu_fs_exists(const char *p)
{
#ifdef __AROS__
    BPTR l = Lock((CONST_STRPTR)p, SHARED_LOCK);
    if (l) UnLock(l);
    return l != BNULL;
#else
    struct stat st;
    return stat(p, &st) == 0;
#endif
}

const char *oc_update_cafile(const oc_update_cfg *c, const char *dir, char *buf, size_t cap)
{
    if (c->ca[0]) return c->ca;
    if (!cap) return NULL;
    int64_t need;
    ocb_enter();
    need = bu_join_path((const uint8_t *)dir, strlen(dir),
                        (const uint8_t *)"cacert.pem", 10, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) return NULL;
    char *p = malloc((size_t)need + 1);
    if (!p) return NULL;
    ocb_enter();
    int64_t r = bu_join_path((const uint8_t *)dir, strlen(dir),
                             (const uint8_t *)"cacert.pem", 10, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); return NULL; }
    size_t n = (size_t)need < cap - 1 ? (size_t)need : cap - 1;
    memcpy(buf, p, n);
    buf[n] = 0;
    free(p);
    return bu_fs_exists(buf) ? buf : NULL;
}

unsigned oc_update_crc16(const unsigned char *p, size_t n, unsigned crc)
{
    int64_t r;
    ocb_enter();
    r = bu_crc16(p, n, (int64_t)crc);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? crc : (unsigned)r;
}

unsigned oc_update_le16(const unsigned char *p)
{
    int64_t r;
    ocb_enter();
    r = bu_le16(p, 2);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (unsigned)r;
}

unsigned long oc_update_le32(const unsigned char *p)
{
    int64_t r;
    ocb_enter();
    r = bu_le32(p, 4);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (unsigned long)r;
}

int oc_update_safe_rel(const char *r)
{
    int64_t v;
    ocb_enter();
    v = bu_safe_rel((const uint8_t *)r, strlen(r));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : v != 0;
}

/* Unpack one u32-LE length-prefixed string into dst (cap bytes). */
static int bu_take_field(const uint8_t *p, size_t total, size_t *at, char *dst, size_t cap)
{
    if (*at + 4 > total) return -1;
    uint32_t l = (uint32_t)p[*at] | ((uint32_t)p[*at + 1] << 8) |
                 ((uint32_t)p[*at + 2] << 16) | ((uint32_t)p[*at + 3] << 24);
    *at += 4;
    if ((size_t)l >= cap || *at + l > total) return -1;
    memcpy(dst, p + *at, l);
    dst[l] = 0;
    *at += l;
    return 0;
}

int oc_update_parse(const char *json, size_t len, oc_update *u, char *err, size_t errlen)
{
    memset(u, 0, sizeof *u);
    /* Syntax probe only: keeps the C's jansson error text. */
    json_error_t je;
    json_t *o = json_loadb(json, len, 0, &je);
    if (!json_is_object(o)) {
        if (err && errlen) snprintf(err, errlen, "feed: not a JSON object (%s)", je.text);
        json_decref(o);
        return -1;
    }
    json_decref(o);
    uint8_t ebuf[256];
    memset(ebuf, 0, sizeof ebuf);
    int64_t need;
    ocb_enter();
    need = bu_parse((const uint8_t *)json, len, NULL, 0, ebuf, sizeof ebuf);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) { if (err && errlen) snprintf(err, errlen, "feed: bad feed"); return -1; }
    if (need < 0) {
        if (err && errlen) {
            size_t n = strlen((const char *)ebuf);
            if (n >= errlen) n = errlen - 1;
            memcpy(err, ebuf, n);
            err[n] = 0;
        }
        return -1;
    }
    uint8_t *packed = malloc((size_t)need);
    if (!packed) { if (err && errlen) snprintf(err, errlen, "out of memory"); return -1; }
    ocb_enter();
    int64_t r = bu_parse((const uint8_t *)json, len, packed, (size_t)need, ebuf, sizeof ebuf);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(packed); return -1; }
    size_t at = 0;
    int bad = bu_take_field(packed, (size_t)need, &at, u->channel, sizeof u->channel) ||
              bu_take_field(packed, (size_t)need, &at, u->target, sizeof u->target) ||
              bu_take_field(packed, (size_t)need, &at, u->version, sizeof u->version) ||
              bu_take_field(packed, (size_t)need, &at, u->upstream_version, sizeof u->upstream_version) ||
              bu_take_field(packed, (size_t)need, &at, u->host_min, sizeof u->host_min) ||
              bu_take_field(packed, (size_t)need, &at, u->host_max, sizeof u->host_max) ||
              bu_take_field(packed, (size_t)need, &at, u->url, sizeof u->url) ||
              bu_take_field(packed, (size_t)need, &at, u->sha512, sizeof u->sha512) ||
              bu_take_field(packed, (size_t)need, &at, u->date, sizeof u->date);
    if (!bad) {
        if (at + 4 > (size_t)need) bad = -1;
        else {
            uint32_t nl = (uint32_t)packed[at] | ((uint32_t)packed[at + 1] << 8) |
                          ((uint32_t)packed[at + 2] << 16) | ((uint32_t)packed[at + 3] << 24);
            at += 4;
            if (at + nl + 8 + 64 > (size_t)need) bad = -1;
            else {
                u->notes = malloc((size_t)nl + 1);
                if (!u->notes) bad = -1;
                else {
                    memcpy(u->notes, packed + at, nl);
                    u->notes[nl] = 0;
                    at += nl;
                    uint64_t sz = 0;
                    for (int k = 0; k < 8; k++) sz |= (uint64_t)packed[at + k] << (8 * k);
                    u->size = (unsigned long)sz;
                    memcpy(u->sig, packed + at + 8, 64);
                }
            }
        }
    }
    free(packed);
    if (bad) {
        if (err && errlen && !u->notes) snprintf(err, errlen, "out of memory");
        oc_update_clear(u);
        return -1;
    }
    return 0;
}

size_t oc_update_message(const oc_update *u, char *buf, size_t cap)
{
    const char *notes = u->notes ? u->notes : "";
    unsigned char md[64];
    unsigned int mdlen = 0;
    EVP_Digest(notes, strlen(notes), md, &mdlen, EVP_sha512(), NULL);
    char nh[129];
    for (int i = 0; i < 64; i++) snprintf(nh + 2 * i, 3, "%02x", md[i]);
    nh[128] = 0;
    int64_t need;
    ocb_enter();
    need = bu_message((const uint8_t *)u->channel, strlen(u->channel),
                      (const uint8_t *)u->target, strlen(u->target),
                      (const uint8_t *)u->version, strlen(u->version),
                      (const uint8_t *)u->upstream_version, strlen(u->upstream_version),
                      (const uint8_t *)u->host_min, strlen(u->host_min),
                      (const uint8_t *)u->host_max, strlen(u->host_max),
                      (const uint8_t *)u->url, strlen(u->url),
                      (const uint8_t *)u->sha512, strlen(u->sha512),
                      (int64_t)u->size,
                      (const uint8_t *)u->date, strlen(u->date),
                      (const uint8_t *)nh, 128, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need <= 0) return 0;
    if (!cap) return (size_t)need;
    char *p = malloc((size_t)need);
    if (!p) return 0;
    ocb_enter();
    int64_t r = bu_message((const uint8_t *)u->channel, strlen(u->channel),
                           (const uint8_t *)u->target, strlen(u->target),
                           (const uint8_t *)u->version, strlen(u->version),
                           (const uint8_t *)u->upstream_version, strlen(u->upstream_version),
                           (const uint8_t *)u->host_min, strlen(u->host_min),
                           (const uint8_t *)u->host_max, strlen(u->host_max),
                           (const uint8_t *)u->url, strlen(u->url),
                           (const uint8_t *)u->sha512, strlen(u->sha512),
                           (int64_t)u->size,
                           (const uint8_t *)u->date, strlen(u->date),
                           (const uint8_t *)nh, 128, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); return 0; }
    size_t n = (size_t)need < cap - 1 ? (size_t)need : cap - 1;
    memcpy(buf, p, n);
    buf[n] = 0;
    free(p);
    return (size_t)need;
}
