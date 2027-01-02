/* glue.c - the parser interface of ocore/include/oc_sse.h, unchanged, on top of the Blood
 * library (spike s17).
 *
 * The batch queue (oc_evq_*, oc_event_merge) and the connection policy (oc_conn_*) stay in
 * C: ocore/src/oc_sse.c compiled under ref_sse_* names gives them, with the C parser as the
 * reference. This file only replaces the four parser functions. The oc_sse_parser struct and
 * every buffer (line, data, event, id) stay as they are; Blood only parses. The glue grows
 * the buffers (the C's doubling, from 256), runs the callbacks at the moments Blood stops
 * for them, checks blood_last_trap_code() after every call - a trap fails the stream:
 * failed = 1, return -1 - and loops.
 *
 * The stop reasons bs_step returns (bs.blood): 0 input used up, 1 an event is ready (the
 * data is prepared, the state not cleared), 2 a comment, 3 the line buffer must grow to
 * st.need, 4 the data buffer must grow to st.need (the line end is not consumed), 5 a
 * limit was broken.
 *
 * On AROS Blood's thread-locals are ordinary globals, so two tasks must never be inside it at
 * once: ocb_enter()/ocb_leave() (blood/ocb_lock.c) serialise every Blood call, and a second
 * task waits rather than failing the stream. The lock is never held while a callback, malloc
 * or realloc runs. */
#include "oc_sse.h"
#include "ocb.h"
#include "ocb_lock.h"
#include <stdlib.h>
#include <string.h>
#include <jansson.h>

#define BS_DONE           0
#define BS_EVENT          1
#define BS_COMMENT        2
#define BS_NEEDGROW_LINE  3
#define BS_NEEDGROW_DATA  4
#define BS_LIMIT          5

/* The C's grow(), unchanged: double from 256 until the need fits. */
static int grow(char **b, size_t *cap, size_t need)
{
    if (need <= *cap) return 0;
    size_t c = *cap ? *cap : 256;
    while (c < need) c *= 2;
    char *n = realloc(*b, c);
    if (!n) return -1;
    *b = n; *cap = c;
    return 0;
}

/* The state Blood keeps, mapped onto the public struct after every call. */
static void sync_state(oc_sse_parser *p, const bs_BsState *st)
{
    p->line_len = (size_t)st->line_len;
    p->data_len = (size_t)st->data_len;
    p->retry_ms = st->retry_ms;
    p->has_data = st->has_data;
    p->cr = st->cr;
}

void oc_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                 void (*on_comment)(void *), void *ctx)
{
    memset(p, 0, sizeof *p);
    p->on_event = on_event;
    p->on_comment = on_comment;
    p->ctx = ctx;
    p->retry_ms = -1;
}

int oc_sse_feed(oc_sse_parser *p, const char *buf, size_t n)
{
    if (p->failed) return -1;
    bs_BsState st;
    st.line_len = (uint64_t)p->line_len;
    st.data_len = (uint64_t)p->data_len;
    st.need = 0;
    st.retry_ms = p->retry_ms;
    st.has_data = p->has_data;
    st.cr = p->cr;
    st.pos = 0;
    size_t i = 0;
    int64_t resume = 0;
    for (;;) {
        /* One lock for every Blood call (ocb_lock.h): taken just before the call, trap code
         * read while still holding it, released before the callbacks and the grow() below
         * run - no callback, malloc or realloc under the lock. */
        ocb_enter();
        int64_t r = bs_step((const uint8_t *)buf, n, (uint64_t)i,
                            (uint8_t *)p->line, p->line_cap,
                            (uint8_t *)p->data, p->data_cap,
                            (uint8_t *)p->event, sizeof p->event,
                            (uint8_t *)p->id, sizeof p->id,
                            &st, resume);
        int trap = blood_last_trap_code();
        ocb_leave();
        resume = 0;
        if (trap != 0) {
            sync_state(p, &st);
            p->failed = 1;
            return -1;
        }
        sync_state(p, &st);
        i = (size_t)st.pos;
        if (r == BS_DONE) return 0;
        if (r == BS_EVENT) {
            /* The callbacks run before the state is cleared, as the C's dispatch does it. */
            if (p->on_event)
                p->on_event(p->ctx, p->event[0] ? p->event : "message", p->id,
                            p->data, (size_t)st.data_len);
            resume = 1; /* the callback ran: Blood finishes the dispatch and goes on */
            continue;
        }
        if (r == BS_COMMENT) {
            if (p->on_comment) p->on_comment(p->ctx);
            continue;
        }
        if (r == BS_NEEDGROW_LINE) {
            if (grow(&p->line, &p->line_cap, (size_t)st.need)) { p->failed = 1; return -1; }
            continue;
        }
        if (r == BS_NEEDGROW_DATA) {
            if (grow(&p->data, &p->data_cap, (size_t)st.need)) { p->failed = 1; return -1; }
            continue;
        }
        /* BS_LIMIT, or anything unknown: the stream broke a limit and stays broken. */
        p->failed = 1;
        return -1;
    }
}

void oc_sse_reset(oc_sse_parser *p)
{
    p->line_len = p->data_len = 0;
    p->has_data = p->cr = p->failed = 0;
    p->event[0] = 0;
}

void oc_sse_free(oc_sse_parser *p)
{
    free(p->line); free(p->data);
    p->line = p->data = NULL;
    p->line_cap = p->data_cap = 0;
}

/* ---- oc_evq_* (blood/be.blood): the queue is serialized state
 * bytes; the C struct keeps a stats cache. Each call sizes first,
 * then fills. ---- */

static int64_t evq_stat(const uint8_t *s, int k)
{
    int64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (int64_t)s[k * 8 + i] << (8 * i);
    return v;
}

static void evq_apply_stats(oc_evq *q, const uint8_t *stats)
{
    q->n = (int)evq_stat(stats, 0);
    q->overflow = evq_stat(stats, 1) != 0;
    q->merged = (uint64_t)evq_stat(stats, 2);
    q->events = (uint64_t)evq_stat(stats, 3);
    q->blood_has_cur = evq_stat(stats, 4) != 0 && evq_stat(stats, 5) > 0;
}

static int evq_replace_state(oc_evq *q, const uint8_t *state, size_t len)
{
    unsigned char *p = malloc(len ? len : 1);
    if (!p) return 0;
    memcpy(p, state, len);
    free(q->blood_state);
    q->blood_state = p;
    q->blood_state_len = len;
    return 1;
}

void oc_evq_init(oc_evq *q, int limit)
{
    memset(q, 0, sizeof *q);
    q->limit = limit > 0 ? limit : 256;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_evq_new((int64_t)q->limit, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return;
    ocb_enter();
    int64_t r2 = be_evq_new((int64_t)q->limit, p, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return; }
    q->blood_state = p;
    q->blood_state_len = (size_t)r;
}

void oc_evq_push(oc_evq *q, json_t *ev)
{
    if (!ev) return;
    if (!q->blood_state) { json_decref(ev); return; }
    char *text = json_dumps(ev, 0);
    json_decref(ev);
    if (!text) return;
    uint8_t stats[48], flags[1] = { 0 };
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_evq_push(q->blood_state, q->blood_state_len,
                    (const uint8_t *)text, strlen(text),
                    (uint8_t *)empty, 0, stats, sizeof stats, flags, sizeof flags);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(text); return; }
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) { free(text); return; }
    ocb_enter();
    int64_t r2 = be_evq_push(q->blood_state, q->blood_state_len,
                             (const uint8_t *)text, strlen(text),
                             p, (size_t)r, stats, sizeof stats, flags, sizeof flags);
    trap = blood_last_trap_code();
    ocb_leave();
    free(text);
    if (trap != 0 || r2 != r) { free(p); return; }
    evq_apply_stats(q, stats);
    evq_replace_state(q, p, (size_t)r);
    free(p);
}

int oc_evq_flush(oc_evq *q)
{
    if (!q->blood_state) return -1;
    uint8_t stats[48], flags[1] = { 0 };
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_evq_flush(q->blood_state, q->blood_state_len,
                     (uint8_t *)empty, 0, stats, sizeof stats, flags, sizeof flags);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return -1;
    ocb_enter();
    int64_t r2 = be_evq_flush(q->blood_state, q->blood_state_len,
                              p, (size_t)r, stats, sizeof stats, flags, sizeof flags);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return -1; }
    evq_apply_stats(q, stats);
    evq_replace_state(q, p, (size_t)r);
    free(p);
    return flags[0] ? -1 : 0;
}

oc_batch *oc_evq_pop(oc_evq *q)
{
    if (!q->blood_state) return NULL;
    uint8_t stats[48];
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_evq_pop(q->blood_state, q->blood_state_len,
                   (uint8_t *)empty, 0, stats, sizeof stats,
                   (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r == -1) return NULL;
    if (r < 0) return NULL;
    size_t state_len = (size_t)(r >> 32);
    size_t batch_len = (size_t)(r & 0xffffffff);
    unsigned char *p = malloc(state_len ? state_len : 1);
    char *batch = malloc(batch_len + 1);
    if (!p || !batch) { free(p); free(batch); return NULL; }
    ocb_enter();
    int64_t r2 = be_evq_pop(q->blood_state, q->blood_state_len,
                            p, state_len, stats, sizeof stats,
                            (uint8_t *)batch, batch_len);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); free(batch); return NULL; }
    batch[batch_len] = 0;
    json_t *events = json_loadb(batch, batch_len, 0, NULL);
    free(batch);
    if (!events) { free(p); return NULL; }
    oc_batch *b = calloc(1, sizeof *b);
    if (!b) { json_decref(events); free(p); return NULL; }
    b->events = events;
    evq_apply_stats(q, stats);
    evq_replace_state(q, p, state_len);
    free(p);
    return b;
}

void oc_batch_free(oc_batch *b) { if (b) { json_decref(b->events); free(b); } }

void oc_evq_clear(oc_evq *q)
{
    if (!q->blood_state) { q->overflow = 0; q->blood_has_cur = 0; return; }
    uint8_t stats[48];
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_evq_clear(q->blood_state, q->blood_state_len,
                     (uint8_t *)empty, 0, stats, sizeof stats);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return;
    unsigned char *p = malloc((size_t)r ? (size_t)r : 1);
    if (!p) return;
    ocb_enter();
    int64_t r2 = be_evq_clear(q->blood_state, q->blood_state_len,
                              p, (size_t)r, stats, sizeof stats);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(p); return; }
    evq_apply_stats(q, stats);
    evq_replace_state(q, p, (size_t)r);
    free(p);
}

void oc_evq_free(oc_evq *q)
{
    oc_evq_clear(q);
    free(q->blood_state);
    q->blood_state = NULL;
    q->blood_state_len = 0;
}

int oc_evq_has_cur(const oc_evq *q) { return q->blood_has_cur; }

/* ---- oc_event_merge (blood/be.blood) ---- */

int oc_event_merge(json_t *prev, json_t *next)
{
    char *p = prev ? json_dumps(prev, 0) : NULL;
    char *n = next ? json_dumps(next, 0) : NULL;
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = be_merge((const uint8_t *)(p ? p : ""), p ? strlen(p) : 0,
                 (const uint8_t *)(n ? n : ""), n ? strlen(n) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r == 0) { free(p); free(n); return 0; }
    if (r < 0) { free(p); free(n); return 0; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(p); free(n); return 0; }
    ocb_enter();
    int64_t r2 = be_merge((const uint8_t *)(p ? p : ""), p ? strlen(p) : 0,
                          (const uint8_t *)(n ? n : ""), n ? strlen(n) : 0, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(p); free(n);
    if (trap != 0 || r2 != 1) { free(out); return 0; }
    out[r] = 0;
    json_t *fresh = json_loadb(out, (size_t)r, 0, NULL);
    free(out);
    if (!fresh || !json_is_object(fresh)) { json_decref(fresh); return 0; }
    json_object_clear(prev);
    const char *key; json_t *v;
    json_object_foreach(fresh, key, v) json_object_set_new(prev, key, json_incref(v));
    json_decref(fresh);
    return 1;
}
