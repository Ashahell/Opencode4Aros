/* glue_update.c - the string decisions of ocore/src/oc_update.c,
 * unchanged, on top of the Blood library (blood/bu.blood):
 * oc_update_cfg_set, oc_update_feed_url, oc_version_cmp and
 * oc_update_host_check. Feed parsing, downloads, the signed
 * message and verification stay in C.
 *
 * The glue owns every buffer and checks blood_last_trap_code()
 * under the lock (ocb_lock.h) after every Blood call; a trap fails
 * the call, as a C error does. The lock is never held while a
 * malloc or free runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
