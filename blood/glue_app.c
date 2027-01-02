/* glue_app.c - the pure request builders of app/oc_app.c, unchanged,
 * on top of the Blood library (blood/by.blood): session paths, file
 * URLs, the diff/info/mcp/list/read/permit/relist URL builders, the
 * permit decision check and model_ref. The enqueue, the network task
 * and the app state stay in C (oc_app.c, only these builders are left
 * out under OC_BLOOD).
 *
 * The glue owns every buffer: it sizes each result with a first call,
 * then calls again into a malloc'd string and copies it into the
 * caller's oc_buf or fixed buffer. The lock (ocb_lock.h) guards every
 * Blood call and is never held while a malloc or free runs;
 * blood_last_trap_code() is read under the lock after each call and a
 * trap fails the builder, as a C error does (an empty buffer). */
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "oc_rt.h"
#include "ocb.h"
#include "ocb_lock.h"

static int64_t call_str(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t),
                        const char *a, const char *b, uint8_t **outp)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
           (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return -1;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
                    (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return -1; }
    out[r] = 0;
    *outp = out;
    return r;
}

static int64_t call_str1(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                         const char *a, uint8_t **outp)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return -1;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return -1; }
    out[r] = 0;
    *outp = out;
    return r;
}

static int64_t call_str3(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t),
                         const char *a, const char *b, const char *c, uint8_t **outp)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
           (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0,
           (const uint8_t *)(c ? c : ""), c ? strlen(c) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return -1;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
                    (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0,
                    (const uint8_t *)(c ? c : ""), c ? strlen(c) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return -1; }
    out[r] = 0;
    *outp = out;
    return r;
}

static void put_result(oc_buf *q, uint8_t **outp, int64_t r)
{
    if (r < 0) { oc_buf_put(q, ""); return; }
    oc_buf_putn(q, (const char *)*outp, (size_t)r);
    free(*outp);
    *outp = NULL;
}

void session_path(char *buf, size_t n, const char *id, const char *tail)
{
    uint8_t *out = NULL;
    int64_t r = call_str(by_session_path, id, tail, &out);
    if (r >= 0) { snprintf(buf, n, "%.*s", (int)r, (const char *)out); free(out); }
    else if (n) buf[0] = 0;
}

void file_url(oc_buf *u, const char *dir, const char *rel)
{
    uint8_t *out = NULL;
    int64_t r = call_str(by_file_url, dir, rel, &out);
    put_result(u, &out, r);
}

json_t *model_ref(const char *model)
{
    uint8_t *out = NULL;
    int64_t r = call_str1(by_model_ref, model, &out);
    if (r < 0) return NULL;
    json_t *m = json_loadb((const char *)out, (size_t)r, 0, NULL);
    free(out);
    return m;
}

void app_diff_turn_url(oc_buf *q, const char *selected, const char *from)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_diff_turn_url((const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                         from && *from ? 1 : 0, (const uint8_t *)(from ? from : ""), from ? strlen(from) : 0,
                         (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { oc_buf_put(q, ""); return; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { oc_buf_put(q, ""); return; }
    ocb_enter();
    int64_t r2 = by_diff_turn_url((const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                                  from && *from ? 1 : 0, (const uint8_t *)(from ? from : ""), from ? strlen(from) : 0,
                                  out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); oc_buf_put(q, ""); return; }
    oc_buf_putn(q, (const char *)out, (size_t)r);
    free(out);
}

void app_diff_working_url(oc_buf *q, const char *dir)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str1(by_diff_working_url, dir, &out));
}

void app_info_url(oc_buf *q, const char *path, const char *dir)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str(by_info_url, path, dir, &out));
}

void app_location_url(oc_buf *q, const char *dir)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str1(by_location_url, dir, &out));
}

void app_worktree_url(oc_buf *q, const char *proj)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str1(by_worktree_url, proj, &out));
}

void app_relist_url(oc_buf *q, const char *location, const char *project, const char *search)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str3(by_relist_url, location, project, search, &out));
}

void app_mcp_url(oc_buf *q, const char *server, int connect, const char *dir)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_mcp_url((const uint8_t *)(server ? server : ""), server ? strlen(server) : 0,
                   connect ? 1 : 0, (const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                   (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { oc_buf_put(q, ""); return; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { oc_buf_put(q, ""); return; }
    ocb_enter();
    int64_t r2 = by_mcp_url((const uint8_t *)(server ? server : ""), server ? strlen(server) : 0,
                            connect ? 1 : 0, (const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                            out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); oc_buf_put(q, ""); return; }
    oc_buf_putn(q, (const char *)out, (size_t)r);
    free(out);
}

void app_list_dir_url(oc_buf *q, const char *dir, const char *path)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_list_dir_url((const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                        path && *path ? 1 : 0, (const uint8_t *)(path ? path : ""), path ? strlen(path) : 0,
                        (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { oc_buf_put(q, ""); return; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { oc_buf_put(q, ""); return; }
    ocb_enter();
    int64_t r2 = by_list_dir_url((const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                                 path && *path ? 1 : 0, (const uint8_t *)(path ? path : ""), path ? strlen(path) : 0,
                                 out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); oc_buf_put(q, ""); return; }
    oc_buf_putn(q, (const char *)out, (size_t)r);
    free(out);
}

void app_read_file_url(oc_buf *q, const char *dir, const char *path)
{
    uint8_t *out = NULL;
    put_result(q, &out, call_str(by_read_file_url, dir, path, &out));
}

void app_permit_url(char *path, size_t n, const char *selected, const char *request)
{
    uint8_t *out = NULL;
    int64_t r = call_str(by_permit_url, selected, request, &out);
    if (r >= 0) { snprintf(path, n, "%.*s", (int)r, (const char *)out); free(out); }
    else if (n) path[0] = 0;
}

int app_permit_decision_ok(const char *decision)
{
    ocb_enter();
    int64_t r = by_permit_ok((const uint8_t *)(decision ? decision : ""), decision ? strlen(decision) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && r != 0;
}

/* ---- reply handling (blood/bb.blood) ---- */

#include "oc_net.h"

static const char *call_str_out(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                                const char *s, size_t len, char *buf, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(s ? s : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { if (n) buf[0] = 0; return buf; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { if (n) buf[0] = 0; return buf; }
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(s ? s : ""), len, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); if (n) buf[0] = 0; return buf; }
    out[r] = 0;
    snprintf(buf, n, "%s", (const char *)out);
    free(out);
    return buf;
}

static int unpack2(const uint8_t *p, size_t len, char *a, size_t an, char *b, size_t bn)
{
    if (len < 4) return 0;
    size_t al = p[0] | (p[1] << 8) | (p[2] << 16) | ((size_t)p[3] << 24);
    if (4 + al + 4 > len) return 0;
    const uint8_t *q = p + 4 + al;
    size_t bl = q[0] | (q[1] << 8) | (q[2] << 16) | ((size_t)q[3] << 24);
    if (4 + bl > len - (4 + al)) return 0;
    snprintf(a, an, "%.*s", (int)al, (const char *)(p + 4));
    snprintf(b, bn, "%.*s", (int)bl, (const char *)(q + 4));
    return 1;
}

static int call_packed(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                       const char *s, size_t len, char *a, size_t an, char *b, size_t bn)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(s ? s : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return 0;
    uint8_t *out = malloc((size_t)r);
    if (!out) return 0;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(s ? s : ""), len, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return 0; }
    int ok = unpack2(out, (size_t)r, a, an, b, bn);
    free(out);
    return ok;
}

int app_reply_ok(const oc_net_reply *r)
{
    ocb_enter();
    int64_t v = bb_ok(r ? r->err : 1, r ? (int64_t)r->status : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && v != 0;
}

const char *app_kind_name(int kind, char *buf, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bb_kind_name((int64_t)kind, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { if (n) buf[0] = 0; return buf; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { if (n) buf[0] = 0; return buf; }
    ocb_enter();
    int64_t r2 = bb_kind_name((int64_t)kind, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); if (n) buf[0] = 0; return buf; }
    out[r] = 0;
    snprintf(buf, n, "%s", (const char *)out);
    free(out);
    return buf;
}

const char *app_reply_error(const oc_net_reply *r, char *buf, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t len;
    ocb_enter();
    len = bb_reply_error(r ? r->err : 1, r ? (int64_t)r->status : 0,
                         r && r->len ? 1 : 0, (const uint8_t *)(r && r->body ? r->body : ""),
                         r && r->len ? r->len : 0,
                         (const uint8_t *)(r ? r->error : ""), r ? strlen(r->error) : 0,
                         (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || len < 0) { if (n) buf[0] = 0; return buf; }
    uint8_t *out = malloc((size_t)len + 1);
    if (!out) { if (n) buf[0] = 0; return buf; }
    ocb_enter();
    int64_t r2 = bb_reply_error(r ? r->err : 1, r ? (int64_t)r->status : 0,
                                r && r->len ? 1 : 0, (const uint8_t *)(r && r->body ? r->body : ""),
                                r && r->len ? r->len : 0,
                                (const uint8_t *)(r ? r->error : ""), r ? strlen(r->error) : 0,
                                out, (size_t)len);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != len) { free(out); if (n) buf[0] = 0; return buf; }
    out[len] = 0;
    snprintf(buf, n, "%s", (const char *)out);
    free(out);
    return buf;
}

int app_def_model(const char *body, size_t len, char *ref, size_t rn, char *name, size_t nn)
{
    return call_packed(bb_def_model, body, len, ref, rn, name, nn);
}

int app_server_version(const char *body, size_t len, char *buf, size_t n)
{
    call_str_out(bb_server_version, body, len, buf, n);
    return n && buf[0] != 0;
}

json_t *app_info_data(const char *body, size_t len)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bb_info_data((const uint8_t *)(body ? body : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r == -2) return NULL;
    if (r == -1) return json_null();
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = bb_info_data((const uint8_t *)(body ? body : ""), len, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    json_t *j = json_loadb((const char *)out, (size_t)r, 0, NULL);
    free(out);
    return j;
}

int app_projects_entry(const char *body, size_t len, char *dir, size_t dn, char *pid, size_t pn)
{
    return call_packed(bb_projects_entry, body, len, dir, dn, pid, pn);
}

/* ---- tab state (blood/bz.blood) ---- */

static uint8_t *pack_tabs_json(const json_t *tabs, size_t *outlen)
{
    size_t n = json_array_size(tabs), cap = 4 + n * 8, len = 0;
    uint8_t *p = malloc(cap + 1);
    if (!p) return NULL;
    p[0] = n & 255; p[1] = (n >> 8) & 255; p[2] = (n >> 16) & 255; p[3] = (n >> 24) & 255;
    len = 4;
    size_t i; json_t *v;
    json_array_foreach(tabs, i, v) {
        const char *s = json_string_value(v);
        size_t sl = s ? strlen(s) : 0;
        if (len + 4 + sl > cap) { cap = (cap + 4 + sl) * 2; uint8_t *np = realloc(p, cap + 1); if (!np) { free(p); return NULL; } p = np; }
        p[len] = sl & 255; p[len + 1] = (sl >> 8) & 255; p[len + 2] = (sl >> 16) & 255; p[len + 3] = (sl >> 24) & 255;
        len += 4;
        if (sl) memcpy(p + len, s, sl);
        len += sl;
    }
    *outlen = len;
    return p;
}

static void unpack_tabs_json(const uint8_t *p, size_t len, json_t *tabs)
{
    json_array_clear(tabs);
    if (len < 4) return;
    size_t n = p[0] | (p[1] << 8) | (p[2] << 16) | ((size_t)p[3] << 24), at = 4;
    for (size_t i = 0; i < n && at + 4 <= len; i++) {
        size_t sl = p[at] | (p[at + 1] << 8) | (p[at + 2] << 16) | ((size_t)p[at + 3] << 24);
        at += 4;
        if (at + sl > len) break;
        char *s = malloc(sl + 1);
        if (!s) break;
        memcpy(s, p + at, sl); s[sl] = 0;
        json_array_append_new(tabs, json_string(s));
        free(s);
        at += sl;
    }
}

static int64_t call_packed_in(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t),
                              const uint8_t *tabs, size_t tlen, const char *a, const char *b, uint8_t **outp)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(tabs, tlen, (const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
           (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return -1;
    ocb_enter();
    int64_t r2 = fn(tabs, tlen, (const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
                    (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return -1; }
    out[r] = 0;
    *outp = out;
    return r;
}

int app_tab_index(const json_t *tabs, const char *id)
{
    size_t tlen = 0;
    uint8_t *tp = pack_tabs_json(tabs, &tlen);
    if (!tp) return -1;
    ocb_enter();
    int64_t v = bz_tab_index(tp, tlen, (const uint8_t *)(id ? id : ""), id ? strlen(id) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(tp);
    return trap == 0 ? (int)v : -1;
}

void app_open_tab(json_t *tabs, const char *selected, const char *id)
{
    size_t tlen = 0;
    uint8_t *tp = pack_tabs_json(tabs, &tlen);
    if (!tp) return;
    uint8_t *out = NULL;
    int64_t r = call_packed_in(bz_open_tab, tp, tlen, selected, id, &out);
    free(tp);
    if (r >= 0 && out) { unpack_tabs_json(out, (size_t)r, tabs); free(out); }
}

const char *app_tab_next(const json_t *tabs, const char *selected, int dir, char *buf, size_t n)
{
    size_t tlen = 0;
    uint8_t *tp = pack_tabs_json(tabs, &tlen);
    if (!tp) return NULL;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bz_tab_next(tp, tlen, (const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                    (int64_t)dir, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(tp); return NULL; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { free(tp); return NULL; }
    ocb_enter();
    int64_t r2 = bz_tab_next(tp, tlen, (const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                             (int64_t)dir, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(tp);
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    snprintf(buf, n, "%s", (const char *)out);
    free(out);
    return buf;
}

int app_close_tab(json_t *tabs, const char *selected, const char *session, char *next, size_t n)
{
    size_t tlen = 0;
    uint8_t *tp = pack_tabs_json(tabs, &tlen);
    if (!tp) return 0;
    const uint8_t empty[1] = { 0 };
    int64_t pick;
    ocb_enter();
    pick = bz_close_next(tp, tlen, (const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                         (const uint8_t *)(session ? session : ""), session ? strlen(session) : 0,
                         (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) { free(tp); return 0; }
    if (pick == -2) {
        /* not found (keep everything) or not the selected tab (drop it, keep the selection) */
        int removed = 0;
        if (session && app_tab_index(tabs, session) >= 0) {
            uint8_t *out = NULL;
            int64_t r = call_packed_in(bz_close_tab, tp, tlen, selected, session, &out);
            if (r >= 0 && out) { unpack_tabs_json(out, (size_t)r, tabs); free(out); removed = 1; }
        }
        free(tp);
        return removed ? 2 : 0;
    }
    if (pick == -1) {
        uint8_t *out = NULL;
        int64_t r = call_packed_in(bz_close_tab, tp, tlen, selected, session, &out);
        free(tp);
        if (r >= 0 && out) { unpack_tabs_json(out, (size_t)r, tabs); free(out); }
        return -1;
    }
    uint8_t *out = malloc((size_t)pick + 1);
    if (!out) { free(tp); return 0; }
    ocb_enter();
    int64_t r2 = bz_close_next(tp, tlen, (const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                               (const uint8_t *)(session ? session : ""), session ? strlen(session) : 0,
                               out, (size_t)pick);
    trap = blood_last_trap_code();
    ocb_leave();
    free(tp);
    if (trap != 0 || r2 != pick) { free(out); return 0; }
    out[pick] = 0;
    snprintf(next, n, "%s", (const char *)out);
    free(out);
    /* rebuild the list without the closed tab */
    size_t tlen2 = 0;
    uint8_t *tp2 = pack_tabs_json(tabs, &tlen2);
    if (!tp2) return 1;
    uint8_t *out2 = NULL;
    int64_t r3 = call_packed_in(bz_close_tab, tp2, tlen2, selected, session, &out2);
    free(tp2);
    if (r3 >= 0 && out2) { unpack_tabs_json(out2, (size_t)r3, tabs); free(out2); }
    return 1;
}

const char *app_connection_word(int auth_failed, int stream, char *buf, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bz_connection_word(auth_failed ? 1 : 0, (int64_t)stream, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { if (n) buf[0] = 0; return buf; }
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) { if (n) buf[0] = 0; return buf; }
    ocb_enter();
    int64_t r2 = bz_connection_word(auth_failed ? 1 : 0, (int64_t)stream, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); if (n) buf[0] = 0; return buf; }
    out[r] = 0;
    snprintf(buf, n, "%s", (const char *)out);
    free(out);
    return buf;
}

unsigned app_classify(const json_t *tabs, const char *selected, const char *session, unsigned what, int alerted)
{
    size_t tlen = 0;
    uint8_t *tp = pack_tabs_json(tabs, &tlen);
    if (!tp) return 0;
    ocb_enter();
    uint64_t v = bz_classify(tp, tlen, (const uint8_t *)(selected ? selected : ""), selected ? strlen(selected) : 0,
                             (const uint8_t *)(session ? session : ""), session ? strlen(session) : 0,
                             (uint64_t)what, alerted ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(tp);
    return trap == 0 ? (unsigned)v : 0;
}

size_t app_pending_forms(const json_t *forms)
{
    if (!forms) return 0;
    char *dump = json_dumps(forms, 0);
    if (!dump) return 0;
    ocb_enter();
    int64_t v = bz_pending_forms((const uint8_t *)dump, strlen(dump));
    int trap = blood_last_trap_code();
    ocb_leave();
    free(dump);
    return trap == 0 && v > 0 ? (size_t)v : 0;
}

/* ---- watch_session (blood/bz.blood) ---- */

int app_watch(const char *perms, size_t len, int has_prev, int prev_run,
              uint64_t prev_perms, uint64_t prev_forms, int quiet, unsigned what,
              int running, uint64_t pending, int *out_run, uint64_t *out_perms,
              uint64_t *out_forms, char (*alerts)[2][300], int max_alerts)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bz_watch((const uint8_t *)(perms ? perms : ""), len, has_prev ? 1 : 0, prev_run ? 1 : 0,
                 prev_perms, prev_forms, quiet ? 1 : 0, (uint64_t)what, running ? 1 : 0,
                 pending, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    uint8_t *out = malloc((size_t)r);
    if (!out) return -1;
    ocb_enter();
    int64_t r2 = bz_watch((const uint8_t *)(perms ? perms : ""), len, has_prev ? 1 : 0, prev_run ? 1 : 0,
                          prev_perms, prev_forms, quiet ? 1 : 0, (uint64_t)what, running ? 1 : 0,
                          pending, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return -1; }
    size_t at = 0;
    if (at + 4 > (size_t)r) { free(out); return -1; }
    size_t n = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    int count = 0;
    for (size_t i = 0; i < n && count < max_alerts; i++) {
        if (at + 4 > (size_t)r) break;
        size_t kl = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
        at += 4;
        if (at + kl > (size_t)r) break;
        memcpy(alerts[count][0], out + at, kl < 299 ? kl : 299);
        alerts[count][0][kl < 299 ? kl : 299] = 0;
        at += kl;
        if (at + 4 > (size_t)r) break;
        size_t tl = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
        at += 4;
        if (at + tl > (size_t)r) break;
        memcpy(alerts[count][1], out + at, tl < 299 ? tl : 299);
        alerts[count][1][tl < 299 ? tl : 299] = 0;
        at += tl;
        count++;
    }
    if (at + 12 > (size_t)r) { free(out); return -1; }
    *out_run = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    *out_perms = out[at + 4] | (out[at + 5] << 8) | (out[at + 6] << 16) | ((size_t)out[at + 7] << 24);
    *out_forms = out[at + 8] | (out[at + 9] << 8) | (out[at + 10] << 16) | ((size_t)out[at + 11] << 24);
    free(out);
    return count;
}

/* ---- JSON body builders (blood/by.blood): Blood builds the body
 * as JSON text, the glue loads it back. A trap or a bad return
 * gives NULL and the caller falls back to a minimal body. ---- */

static json_t *json_from_blood(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                               const char *s, size_t len)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(s ? s : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(s ? s : ""), len, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    json_t *j = json_loadb((const char *)out, (size_t)r, 0, NULL);
    free(out);
    return j;
}

json_t *app_create_body(const char *title, const char *agent, const char *model, const char *location)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_create_body(title ? 1 : 0, (const uint8_t *)(title ? title : ""), title ? strlen(title) : 0,
                       (const uint8_t *)(agent ? agent : ""), agent ? strlen(agent) : 0,
                       (const uint8_t *)(model ? model : ""), model ? strlen(model) : 0,
                       (const uint8_t *)(location ? location : ""), location ? strlen(location) : 0,
                       (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = by_create_body(title ? 1 : 0, (const uint8_t *)(title ? title : ""), title ? strlen(title) : 0,
                                (const uint8_t *)(agent ? agent : ""), agent ? strlen(agent) : 0,
                                (const uint8_t *)(model ? model : ""), model ? strlen(model) : 0,
                                (const uint8_t *)(location ? location : ""), location ? strlen(location) : 0,
                                out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    json_t *j = json_loadb((const char *)out, (size_t)r, 0, NULL);
    free(out);
    return j;
}

json_t *app_revert_body(const char *message)
{
    return json_from_blood(by_revert_body, message, message ? strlen(message) : 0);
}

json_t *app_permit_body(const char *decision)
{
    return json_from_blood(by_permit_body, decision, decision ? strlen(decision) : 0);
}

json_t *app_agent_body(const char *agent)
{
    return json_from_blood(by_agent_body, agent, agent ? strlen(agent) : 0);
}

json_t *app_prompt_body(const char *text, const char *dir,
                        const uint8_t *picked, size_t picked_len,
                        const char *attached, size_t attached_len)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_prompt_body((const uint8_t *)(text ? text : ""), text ? strlen(text) : 0,
                       dir ? 1 : 0, (const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                       picked, picked_len, (const uint8_t *)(attached ? attached : ""), attached_len,
                       (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    uint8_t *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = by_prompt_body((const uint8_t *)(text ? text : ""), text ? strlen(text) : 0,
                                dir ? 1 : 0, (const uint8_t *)(dir ? dir : ""), dir ? strlen(dir) : 0,
                                picked, picked_len, (const uint8_t *)(attached ? attached : ""), attached_len,
                                out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    json_t *j = json_loadb((const char *)out, (size_t)r, 0, NULL);
    free(out);
    return j;
}

/* The last user message's id, malloc'd, or NULL. */
char *app_last_turn_dup(const char *messages, size_t len)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = by_last_turn((const uint8_t *)(messages ? messages : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    char *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = by_last_turn((const uint8_t *)(messages ? messages : ""), len, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    return out;
}

/* done()'s quiet-failure set and enqueue()'s generation-counter
 * choice, from blood/by.blood. */
int app_done_quiet(int kind, int ok)
{
    int64_t r;
    ocb_enter();
    r = by_done_quiet((int64_t)kind, ok ? 1 : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

int app_done_gen(int kind)
{
    int64_t r;
    ocb_enter();
    r = by_done_gen((int64_t)kind);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : (int)r;
}
