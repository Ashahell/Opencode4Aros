/* glue_store.c - the oc_store interface of ocore/include/oc_store.h,
 * unchanged, on top of the Blood library (blood/bt.blood).
 *
 * The store is one serialized snapshot (blood/bt.blood's Store.snapshot):
 * the C holds the state bytes, each call restores them in Blood, operates
 * and writes the new snapshot back, size-first, under the lock
 * (blood/ocb_lock.c). The hot delta run is dropped on every round trip
 * (it is flushed at the entry of every mutating call anyway).
 *
 * Readers return a fresh json_loadb copy of the value, kept in a cache
 * until the next mutation, as the C's borrowed references stay valid
 * until the next mutation; oc_store_free frees the cache.
 * oc_store_family is the one new reference, as in the C.
 *
 * A trap or a bad return leaves the state untouched (apply, complete,
 * syncs and take_request), and readers fall back to NULL / 0. */
#include "oc_store.h"
#include "ocb.h"
#include "ocb_lock.h"
#include "ocb_store.h"
#include <stdlib.h>
#include <string.h>
#include <jansson.h>

struct cache_entry {
    const void *fn;         /* the Blood export the reader called */
    char *arg;              /* string argument, or NULL for an int / no argument */
    int64_t ival;           /* int argument */
    json_t *j;
};

struct oc_store {
    unsigned char *state;
    size_t state_len;
    struct cache_entry *cache;  /* reader results, freed at the next mutation */
    size_t cache_n, cache_cap;
};

int ocb_store_state(oc_store *s, const uint8_t **p, size_t *len)
{
    if (!s || !s->state) return 0;
    *p = s->state;
    *len = s->state_len;
    return 1;
}

const char *const oc_catalog_names[OC_CAT_COUNT] = {
    "info", "vcs", "usageLimits", "agent", "command", "config", "integration", "mcpServer",
    "mcpResource", "model", "provider", "reference", "skill", "shell", "websearch",
};

/* The same reader call on the same state returns the same json_t: callers
 * iterate a result (json_object_foreach re-reads its argument each step)
 * while calling other readers, as with the C's borrowed pointers. */
static json_t *cache_get(oc_store *s, const void *fn, const char *arg, int64_t ival)
{
    for (size_t i = 0; i < s->cache_n; i++) {
        struct cache_entry *e = &s->cache[i];
        if (e->fn == fn && e->ival == ival && ((e->arg && arg && !strcmp(e->arg, arg)) || (!e->arg && !arg)))
            return e->j;
    }
    return NULL;
}

static json_t *cache_put(oc_store *s, const void *fn, const char *arg, int64_t ival, json_t *j)
{
    if (!j) return NULL;
    if (s->cache_n == s->cache_cap) {
        size_t cap = s->cache_cap ? s->cache_cap * 2 : 16;
        struct cache_entry *p = realloc(s->cache, cap * sizeof *p);
        if (!p) return j;
        s->cache = p;
        s->cache_cap = cap;
    }
    struct cache_entry *e = &s->cache[s->cache_n++];
    e->fn = fn;
    e->arg = arg ? strdup(arg) : NULL;
    e->ival = ival;
    e->j = j;
    return j;
}

static void flush_cache(oc_store *s)
{
    for (size_t i = 0; i < s->cache_n; i++) {
        json_decref(s->cache[i].j);
        free(s->cache[i].arg);
    }
    s->cache_n = 0;
}

static int replace_state(oc_store *s, const uint8_t *p, size_t len)
{
    unsigned char *q = malloc(len ? len : 1);
    if (!q) return 0;
    memcpy(q, p, len);
    free(s->state);
    s->state = q;
    s->state_len = len;
    return 1;
}

/* Sizing + filling a state-only call: (state, out). */
static int state_call(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t))
{
    flush_cache(s);
    if (!s->state) return 0;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return 0;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return 0;
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return 0; }
    int ok = replace_state(s, p, (size_t)r);
    free(p);
    return ok;
}

/* Sizing + filling a state-only call with one string argument. */
static int state_call_str(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t), const char *arg)
{
    flush_cache(s);
    if (!s->state) return 0;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return 0;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return 0;
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return 0; }
    int ok = replace_state(s, p, (size_t)r);
    free(p);
    return ok;
}

/* Sizing + filling a state-only call with one integer argument. */
static int state_call_int(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, int64_t, uint8_t *, size_t), int64_t arg)
{
    flush_cache(s);
    if (!s->state) return 0;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, arg, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return 0;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return 0;
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, arg, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return 0; }
    int ok = replace_state(s, p, (size_t)r);
    free(p);
    return ok;
}

/* ---- readers ---- */

static json_t *load_json(const uint8_t *p, size_t len)
{
    if (len == 0) return NULL;   /* the Blood reader's "none" marker */
    if (len == 4 && !memcmp(p, "null", 4)) return json_null();
    return json_loadb((const char *)p, len, 0, NULL);
}

/* A reader with no argument: (state, out). */
static json_t *reader_none(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t))
{
    if (!s->state) return NULL;
    json_t *cached = cache_get(s, (const void *)fn, NULL, 0);
    if (cached) return cached;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r <= 0) return NULL;
    uint8_t *p = malloc((size_t)r + 1);
    if (!p) return NULL;
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return NULL; }
    p[r] = 0;
    json_t *j = load_json(p, (size_t)r);
    free(p);
    return cache_put(s, (const void *)fn, NULL, 0, j);
}

/* A reader with one string argument: (state, arg, out). */
static json_t *reader_str(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t), const char *arg, int cache_it)
{
    if (!s->state) return NULL;
    if (cache_it) {
        json_t *cached = cache_get(s, (const void *)fn, arg, 0);
        if (cached) return cached;
    }
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r <= 0) return NULL;
    uint8_t *p = malloc((size_t)r + 1);
    if (!p) return NULL;
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return NULL; }
    p[r] = 0;
    json_t *j = load_json(p, (size_t)r);
    free(p);
    return cache_it ? cache_put(s, (const void *)fn, arg, 0, j) : j;
}

/* A reader that also writes the state back (packed return):
 * (state, arg, out_state, out_json). */
static json_t *reader_packed_str(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t, uint8_t *, size_t), const char *arg)
{
    if (!s->state) return NULL;
    json_t *cached = cache_get(s, (const void *)fn, arg, 0);
    if (cached) return cached;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, (uint8_t *)empty, 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    size_t state_len = (size_t)(r >> 32), json_len = (size_t)(r & 0xffffffff);
    unsigned char *p = malloc(state_len ? state_len : 1);
    uint8_t *jbuf = malloc(json_len + 1);
    if (!p || !jbuf) { free(p); free(jbuf); return NULL; }
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0, p, state_len, jbuf, json_len);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); free(jbuf); return NULL; }
    jbuf[json_len] = 0;
    json_t *j = load_json(jbuf, json_len);
    free(jbuf);
    replace_state(s, p, state_len);
    free(p);
    return cache_put(s, (const void *)fn, arg, 0, j);
}

static json_t *reader_packed_int(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, int64_t, uint8_t *, size_t, uint8_t *, size_t), int64_t arg)
{
    if (!s->state) return NULL;
    json_t *cached = cache_get(s, (const void *)fn, NULL, arg);
    if (cached) return cached;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, arg, (uint8_t *)empty, 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    size_t state_len = (size_t)(r >> 32), json_len = (size_t)(r & 0xffffffff);
    unsigned char *p = malloc(state_len ? state_len : 1);
    uint8_t *jbuf = malloc(json_len + 1);
    if (!p || !jbuf) { free(p); free(jbuf); return NULL; }
    ocb_enter();
    int64_t r2 = fn(s->state, s->state_len, arg, p, state_len, jbuf, json_len);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); free(jbuf); return NULL; }
    jbuf[json_len] = 0;
    json_t *j = load_json(jbuf, json_len);
    free(jbuf);
    replace_state(s, p, state_len);
    free(p);
    return cache_put(s, (const void *)fn, NULL, arg, j);
}

static int scalar_str(oc_store *s, int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t), const char *arg)
{
    if (!s->state) return 0;
    int64_t r;
    ocb_enter();
    r = fn(s->state, s->state_len, (const uint8_t *)(arg ? arg : ""), arg ? strlen(arg) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && r == 1;
}

/* ---- requests as JSON ---- */

static char *req_to_json(const oc_store_req *rq)
{
    json_t *o = json_object();
    json_object_set_new(o, "kind", json_integer(rq->kind));
    json_object_set_new(o, "catalog", json_integer(rq->catalog));
    json_object_set_new(o, "token", json_integer((json_int_t)rq->token));
    json_object_set_new(o, "session", json_string(rq->session));
    json_object_set_new(o, "message", json_string(rq->message));
    json_object_set_new(o, "path", json_string(rq->path));
    json_t *q = json_array();
    for (int i = 0; i < rq->nq && i < OC_STORE_QUERY; i++) {
        json_t *p = json_array();
        json_array_append_new(p, json_string(rq->qk[i] ? rq->qk[i] : ""));
        json_array_append_new(p, json_string(rq->qv[i]));
        json_array_append_new(q, p);
    }
    json_object_set_new(o, "q", q);
    char *t = json_dumps(o, 0);
    json_decref(o);
    return t;
}

/* Query keys repeat (limit, order, location[directory], ...): intern them
 * so a returned request's qk pointers stay valid after the JSON is freed,
 * as the C's literals do. */
static char *intern_key(const char *k)
{
    static char *table[64];
    static int n;
    if (!k) return "";
    for (int i = 0; i < n; i++) if (!strcmp(table[i], k)) return table[i];
    if (n < 64) {
        char *p = malloc(strlen(k) + 1);
        if (!p) return (char *)k;
        strcpy(p, k);
        table[n++] = p;
        return p;
    }
    return (char *)k;
}

static void req_from_json(json_t *o, oc_store_req *rq)
{
    memset(rq, 0, sizeof *rq);
    rq->kind = (int)json_integer_value(json_object_get(o, "kind"));
    rq->catalog = (int)json_integer_value(json_object_get(o, "catalog"));
    rq->token = (uint64_t)json_integer_value(json_object_get(o, "token"));
    const char *v;
    if ((v = json_string_value(json_object_get(o, "session")))) snprintf(rq->session, sizeof rq->session, "%s", v);
    if ((v = json_string_value(json_object_get(o, "message")))) snprintf(rq->message, sizeof rq->message, "%s", v);
    if ((v = json_string_value(json_object_get(o, "path")))) snprintf(rq->path, sizeof rq->path, "%s", v);
    rq->method = "GET";
    json_t *q = json_object_get(o, "q");
    size_t i;
    json_t *p;
    if (json_is_array(q)) {
        json_array_foreach(q, i, p) {
            if (i >= OC_STORE_QUERY) break;
            rq->qk[i] = intern_key(json_string_value(json_array_get(p, 0)));
            const char *val = json_string_value(json_array_get(p, 1));
            snprintf(rq->qv[i], sizeof rq->qv[i], "%s", val ? val : "");
            rq->nq++;
        }
    }
}

/* ---- the interface ---- */

oc_store *oc_store_new(const char *directory)
{
    oc_store *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bt_new((const uint8_t *)(directory ? directory : ""), directory ? strlen(directory) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(s); return NULL; }
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) { free(s); return NULL; }
    ocb_enter();
    int64_t r2 = bt_new((const uint8_t *)(directory ? directory : ""), directory ? strlen(directory) : 0, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); free(s); return NULL; }
    s->state = p;
    s->state_len = (size_t)r;
    return s;
}

void oc_store_free(oc_store *s)
{
    if (!s) return;
    flush_cache(s);
    free(s->cache);
    free(s->state);
    free(s);
}

void oc_store_apply(oc_store *s, json_t *event)
{
    if (!s || !event) return;
    char *text = json_dumps(event, 0);
    if (!text) return;
    state_call_str(s, bt_apply, text);
    free(text);
}

int oc_store_take_request(oc_store *s, oc_store_req *out)
{
    if (!s || !out || !s->state) return 0;
    flush_cache(s);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bt_take_request(s->state, s->state_len, (uint8_t *)empty, 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r == -1) return 0;
    if (r < 0) return 0;
    size_t state_len = (size_t)(r >> 32), req_len = (size_t)(r & 0xffffffff);
    unsigned char *p = malloc(state_len ? state_len : 1);
    char *req = malloc(req_len + 1);
    if (!p || !req) { free(p); free(req); return 0; }
    ocb_enter();
    int64_t r2 = bt_take_request(s->state, s->state_len, p, state_len, (uint8_t *)req, req_len);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); free(req); return 0; }
    req[req_len] = 0;
    json_t *o = json_loadb(req, req_len, 0, NULL);
    free(req);
    if (!o) { free(p); return 0; }
    req_from_json(o, out);
    json_decref(o);
    replace_state(s, p, state_len);
    free(p);
    return 1;
}

void oc_store_complete(oc_store *s, const oc_store_req *rq, long status, json_t *body)
{
    if (!s || !rq) return;
    flush_cache(s);
    char *req = req_to_json(rq);
    char *text = body ? json_dumps(body, 0) : NULL;

    if (!req) { free(text); return; }
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bt_complete(s->state, s->state_len, (const uint8_t *)req, strlen(req), (int64_t)status,
                    (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap == 0 && r >= 0) {
        unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
        if (p) {
            ocb_enter();
            int64_t r2 = bt_complete(s->state, s->state_len, (const uint8_t *)req, strlen(req), (int64_t)status,
                                     (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0, p, (size_t)r);
            trap = blood_last_trap_code();
            ocb_leave();
            if (trap == 0 && r2 == r) replace_state(s, p, (size_t)r);
            free(p);
        }
    }
    free(req);
    free(text);
}

static void req_text_call(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t), const oc_store_req *rq, char *buf, size_t n)
{
    if (n) buf[0] = 0;
    char *req = req_to_json(rq);
    if (!req) return;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)req, strlen(req), (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(req); return; }
    uint8_t *p = malloc((size_t)r + 1);
    if (!p) { free(req); return; }
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)req, strlen(req), p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(req);
    if (trap != 0 || r2 != r) { free(p); return; }
    p[r] = 0;
    snprintf(buf, n, "%s", (const char *)p);
    free(p);
}

void oc_store_req_line(const oc_store_req *rq, char *buf, size_t n) { req_text_call(bt_req_line, rq, buf, n); }
void oc_store_req_url(const oc_store_req *rq, char *buf, size_t n) { req_text_call(bt_req_url, rq, buf, n); }

void oc_store_sync_session(oc_store *s, const char *session) { if (s) state_call_str(s, bt_sync_session, session); }
void oc_store_sync_messages(oc_store *s, const char *session) { if (s) state_call_str(s, bt_sync_messages, session); }
void oc_store_sync_pending(oc_store *s, const char *session) { if (s) state_call_str(s, bt_sync_pending, session); }
void oc_store_sync_permissions(oc_store *s, const char *session) { if (s) state_call_str(s, bt_sync_permissions, session); }

void oc_store_sync_forms(oc_store *s, const char *session)
{
    if (!s || !s->state) return;
    flush_cache(s);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bt_sync_forms(s->state, s->state_len, session ? 1 : 0, (const uint8_t *)(session ? session : ""), session ? strlen(session) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return;
    ocb_enter();
    int64_t r2 = bt_sync_forms(s->state, s->state_len, session ? 1 : 0, (const uint8_t *)(session ? session : ""), session ? strlen(session) : 0, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return; }
    replace_state(s, p, (size_t)r);
    free(p);
}

void oc_store_sync_catalog(oc_store *s, int catalog) { if (s) state_call_int(s, bt_sync_catalog, (int64_t)catalog); }
void oc_store_sync_location(oc_store *s) { if (s) state_call(s, bt_sync_location); }

json_t *oc_store_sessions(oc_store *s) { return s ? reader_none(s, bt_sessions) : NULL; }
json_t *oc_store_session(oc_store *s, const char *id) { return s ? reader_str(s, bt_session, id, 1) : NULL; }
int oc_store_missing(oc_store *s, const char *id) { return s ? scalar_str(s, bt_missing, id) : 0; }
json_t *oc_store_family(oc_store *s, const char *id) { return s ? reader_str(s, bt_family, id, 0) : NULL; }
int oc_store_running(oc_store *s, const char *id) { return s ? scalar_str(s, bt_running, id) : 0; }
json_t *oc_store_messages(oc_store *s, const char *id) { return s ? reader_packed_str(s, bt_messages, id) : NULL; }
int oc_store_more(oc_store *s, const char *id) { return s ? scalar_str(s, bt_more, id) : 0; }
int oc_store_stale(oc_store *s, const char *id) { return s ? scalar_str(s, bt_stale, id) : 0; }
json_t *oc_store_pending(oc_store *s, const char *id) { return s ? reader_str(s, bt_pending, id, 1) : NULL; }
json_t *oc_store_permissions(oc_store *s, const char *id) { return s ? reader_str(s, bt_permissions, id, 1) : NULL; }
json_t *oc_store_forms(oc_store *s, const char *owner) { return s ? reader_str(s, bt_forms, owner, 1) : NULL; }
json_t *oc_store_projects(oc_store *s) { return s ? reader_none(s, bt_projects) : NULL; }
json_t *oc_store_catalog(oc_store *s, int catalog) { return s ? reader_packed_int(s, bt_catalog, (int64_t)catalog) : NULL; }
json_t *oc_store_shells(oc_store *s) { return s ? reader_none(s, bt_shells) : NULL; }

uint64_t oc_store_revision(oc_store *s)
{
    if (!s || !s->state) return 0;
    int64_t r;
    ocb_enter();
    r = bt_revision(s->state, s->state_len);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap == 0 && r >= 0 ? (uint64_t)r : 0;
}

int oc_store_changes_since(oc_store *s, uint64_t rev,
                           void (*fn)(void *ctx, const oc_store_change *c), void *ctx)
{
    if (!s || !s->state || !fn) return -1;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bt_changes_since(s->state, s->state_len, (int64_t)rev, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r <= 0) return -1;
    uint8_t *p = malloc((size_t)r + 1);
    if (!p) return -1;
    ocb_enter();
    int64_t r2 = bt_changes_since(s->state, s->state_len, (int64_t)rev, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return -1; }
    p[r] = 0;
    json_t *o = json_loadb((const char *)p, (size_t)r, 0, NULL);
    free(p);
    if (!o) return -1;
    int old = json_is_true(json_object_get(o, "old"));
    json_t *arr = json_object_get(o, "changes");
    if (json_is_array(arr)) {
        size_t i;
        json_t *e;
        json_array_foreach(arr, i, e) {
            oc_store_change c;
            memset(&c, 0, sizeof c);
            c.rev = (uint64_t)json_integer_value(json_array_get(e, 0));
            c.what = (unsigned)json_integer_value(json_array_get(e, 1));
            const char *v = json_string_value(json_array_get(e, 2));
            if (v) snprintf(c.session, sizeof c.session, "%s", v);
            fn(ctx, &c);
        }
    }
    json_decref(o);
    return old ? -1 : 0;
}
