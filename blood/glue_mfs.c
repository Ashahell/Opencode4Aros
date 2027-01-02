/* glue_mfs.c - the pure exported interface of ocore/include/oc_mfs.h,
 * unchanged, on top of the Blood library (blood/bm.blood): the POSIX
 * <-> native path mapping, base64, and the file-call decisions
 * (mfs_kind, mfs_info, mfs_read_range, mfs_plan, ...). The syscalls
 * in oc_mfs_call stay in C.
 *
 * The glue owns every buffer and checks blood_last_trap_code() under
 * the lock (ocb_lock.h) after every Blood call; a trap fails the
 * call, as a C error does. The lock is never held while a malloc or
 * free runs. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <jansson.h>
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

/* ---- the file-call decisions (blood/bm.blood), called from
 * ocore/src/oc_mfs.c under OC_BLOOD: same signatures as the C
 * versions there, over size-first exports. */

/* Run a string export size-first into out (n bytes); 0 on success. */
#define STR_CALL(fn, ...) do { \
    int64_t r; \
    ocb_enter(); \
    r = fn(__VA_ARGS__, (uint8_t *)out, 0); \
    int trap = blood_last_trap_code(); \
    ocb_leave(); \
    if (trap != 0 || r < 0 || (size_t)r >= n) return -1; \
    ocb_enter(); \
    int64_t r2 = fn(__VA_ARGS__, (uint8_t *)out, n); \
    trap = blood_last_trap_code(); \
    ocb_leave(); \
    if (trap != 0 || r2 != r) return -1; \
    out[r] = 0; \
    return 0; \
} while (0)

static int kind_into(mode_t m, char *out, size_t n)
{
    STR_CALL(bm_kind, (int64_t)m);
}

const char *mfs_kind(mode_t m)
{
    static char buf[16];
    if (kind_into(m, buf, sizeof buf)) buf[0] = 0;
    return buf;
}

json_t *mfs_info(const struct stat *st)
{
    char *p = NULL;
    size_t cap = 128;
    for (;;) {
        free(p);
        p = malloc(cap);
        if (!p) return NULL;
        int64_t r;
        ocb_enter();
        r = bm_info((int64_t)st->st_mode, (int64_t)st->st_size, (int64_t)st->st_mtime, (uint8_t *)p, cap);
        int trap = blood_last_trap_code();
        ocb_leave();
        if (trap != 0 || r < 0) { free(p); return NULL; }
        if ((size_t)r < cap) { p[r] = 0; break; }
        cap = (size_t)r + 1;
    }
    json_t *j = json_loads(p, 0, NULL);
    free(p);
    return j;
}

static int errno_kind_into(int err, int missing_ok, char *out, size_t n)
{
    STR_CALL(bm_errno_kind, err == ENOENT || err == ENOTDIR ? 1 : 0, missing_ok ? 1 : 0);
}

const char *mfs_errno_kind(int err, int missing_ok)
{
    static char buf[16];
    if (errno_kind_into(err, missing_ok, buf, sizeof buf)) buf[0] = 0;
    return buf;
}

int mfs_read_range(json_int_t size, int has_range, json_int_t off, json_int_t len, size_t read_max, long long *off_out, long long *len_out)
{
    uint8_t buf[24];
    int64_t r;
    ocb_enter();
    r = bm_read_range(size, has_range ? 1 : 0, off, len, (int64_t)read_max, (uint8_t *)buf, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != 24) return 1;
    ocb_enter();
    int64_t r2 = bm_read_range(size, has_range ? 1 : 0, off, len, (int64_t)read_max, buf, sizeof buf);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != 24) return 1;
    int64_t st = 0, o = 0, l = 0;
    for (int k = 0; k < 8; k++) st |= (int64_t)buf[k] << (k * 8);
    for (int k = 0; k < 8; k++) o |= (int64_t)buf[8 + k] << (k * 8);
    for (int k = 0; k < 8; k++) l |= (int64_t)buf[16 + k] << (k * 8);
    if (st == 0) { *off_out = o; *len_out = l; }
    return (int)st;
}

int mfs_move_dest(const char *src, const char *dest, int dest_is_dir, char *out, size_t n)
{
    STR_CALL(bm_move_dest, (const uint8_t *)src, strlen(src), (const uint8_t *)dest, strlen(dest), dest_is_dir ? 1 : 0);
}

int mfs_parent(const char *p, char *out, size_t n)
{
    STR_CALL(bm_parent, (const uint8_t *)p, strlen(p));
}

static int join_into(const char *dir, const char *name, char *out, size_t n)
{
    STR_CALL(bm_join, (const uint8_t *)dir, strlen(dir), (const uint8_t *)name, strlen(name));
}

void mfs_join(const char *dir, const char *name, char *out, size_t n)
{
    static char buf[2048];
    if (join_into(dir, name, buf, sizeof buf)) buf[0] = 0;
    snprintf(out, n, "%s", buf);
}

static int base_name_into(const char *p, char *out, size_t n)
{
    STR_CALL(bm_base_name, (const uint8_t *)p, strlen(p));
}

const char *mfs_base_name(const char *p)
{
    static char buf[2048];
    if (base_name_into(p, buf, sizeof buf)) buf[0] = 0;
    return buf;
}

static uint32_t rd_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int64_t rd_i64(const uint8_t *p)
{
    int64_t v = 0;
    for (int k = 0; k < 8; k++) v |= (int64_t)p[k] << (k * 8);
    return v;
}

static char *rd_str(const uint8_t **at, size_t *left)
{
    if (*left < 4) return NULL;
    uint32_t l = rd_u32(*at);
    *at += 4; *left -= 4;
    if (l > *left) return NULL;
    char *s = malloc((size_t)l + 1);
    if (!s) return NULL;
    memcpy(s, *at, l); s[l] = 0;
    *at += l; *left -= l;
    return s;
}

int mfs_plan(const oc_mfs_cfg *c, const json_t *call, mfs_plan_t *pl)
{
    memset(pl, 0, sizeof *pl);
    char *text = json_dumps(call, 0);
    if (!text) return -1;
    uint8_t *buf = NULL;
    int64_t r;
    ocb_enter();
    r = bm_plan(c->aros ? 1 : 0, c->home ? 1 : 0, (const uint8_t *)(c->home ? c->home : ""), c->home ? strlen(c->home) : 0,
                (const uint8_t *)text, strlen(text), (uint8_t *)buf, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(text);
    if (trap != 0 || r < 0) return -1;
    buf = malloc((size_t)r ? (size_t)r : 1);
    if (!buf) return -1;
    text = json_dumps(call, 0);
    if (!text) { free(buf); return -1; }
    ocb_enter();
    int64_t r2 = bm_plan(c->aros ? 1 : 0, c->home ? 1 : 0, (const uint8_t *)(c->home ? c->home : ""), c->home ? strlen(c->home) : 0,
                         (const uint8_t *)text, strlen(text), buf, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(text);
    if (trap != 0 || r2 != r) { free(buf); return -1; }
    const uint8_t *at = buf;
    size_t left = (size_t)r;
    if (left < 24) { free(buf); return -1; }
    pl->req = rd_i64(at); at += 8; left -= 8;
    pl->code = (int)rd_i64(at); at += 8; left -= 8;
    pl->err = (int)rd_i64(at); at += 8; left -= 8;
    pl->path = rd_str(&at, &left);
    pl->native = rd_str(&at, &left);
    pl->dest = rd_str(&at, &left);
    pl->from = rd_str(&at, &left);
    if (!pl->path || !pl->native || !pl->dest || !pl->from || left < 1) { mfs_plan_free(pl); free(buf); return -1; }
    pl->has_range = *at != 0; at++; left--;
    if (left < 16) { mfs_plan_free(pl); free(buf); return -1; }
    pl->offset = rd_i64(at); at += 8; left -= 8;
    pl->length = rd_i64(at); at += 8; left -= 8;
    pl->bytes = rd_str(&at, &left);
    free(buf);
    if (!pl->bytes) { mfs_plan_free(pl); return -1; }
    return 0;
}

void mfs_plan_free(mfs_plan_t *pl)
{
    free(pl->path); free(pl->native); free(pl->dest); free(pl->from); free(pl->bytes);
    pl->path = pl->native = pl->dest = pl->from = pl->bytes = NULL;
}

long oc_b64_decode(const char *in, unsigned char **out)
{
    size_t n = strlen(in);
    *out = NULL;
    if (n % 4) return -1;
    *out = malloc(n / 4 * 3 + 1);
    if (!*out) return -1;
    if (!n) return 0;
    int r;
    ocb_enter();
    r = (int)bm_b64_decode((const uint8_t *)in, n, (uint8_t *)*out, n / 4 * 3 + 1);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(*out); *out = NULL; return -1; }
    return r;
}
