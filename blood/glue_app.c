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
