/* oc_sse.c - see oc_sse.h */
#include "oc_sse.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------------ parser */
#ifndef OC_BLOOD
void oc_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                 void (*on_comment)(void *), void *ctx)
{
    memset(p, 0, sizeof *p);
    p->on_event = on_event;
    p->on_comment = on_comment;
    p->ctx = ctx;
    p->retry_ms = -1;
}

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

static void dispatch(oc_sse_parser *p)
{
    if (p->has_data && p->on_event) {
        if (p->data_len && p->data[p->data_len - 1] == '\n') p->data_len--;   /* the last data line's LF */
        p->data[p->data_len] = 0;
        p->on_event(p->ctx, p->event[0] ? p->event : "message", p->id, p->data, p->data_len);
    }
    p->data_len = 0;
    p->has_data = 0;
    p->event[0] = 0;
}

static int line(oc_sse_parser *p, char *l, size_t n)
{
    if (n == 0) { dispatch(p); return 0; }
    if (l[0] == ':') { if (p->on_comment) p->on_comment(p->ctx); return 0; }
    char *colon = memchr(l, ':', n);
    size_t fl = colon ? (size_t)(colon - l) : n;
    const char *v = colon ? colon + 1 : l + n;
    size_t vl = colon ? n - fl - 1 : 0;
    if (vl && *v == ' ') { v++; vl--; }
    if (fl == 4 && !memcmp(l, "data", 4)) {
        if (p->data_len + vl + 2 > OC_SSE_MAX_EVENT) return -1;
        if (grow(&p->data, &p->data_cap, p->data_len + vl + 2)) return -1;
        memcpy(p->data + p->data_len, v, vl);
        p->data_len += vl;
        p->data[p->data_len++] = '\n';
        p->has_data = 1;
    } else if (fl == 5 && !memcmp(l, "event", 5)) {
        snprintf(p->event, sizeof p->event, "%.*s", (int)vl, v);
    } else if (fl == 2 && !memcmp(l, "id", 2)) {
        if (!memchr(v, 0, vl)) snprintf(p->id, sizeof p->id, "%.*s", (int)vl, v);
    } else if (fl == 5 && !memcmp(l, "retry", 5)) {
        long r = 0; size_t i;
        for (i = 0; i < vl && v[i] >= '0' && v[i] <= '9' && r < 100000000; i++) r = r * 10 + (v[i] - '0');
        if (i == vl && vl) p->retry_ms = r;
    }
    return 0;
}

int oc_sse_feed(oc_sse_parser *p, const char *buf, size_t n)
{
    if (p->failed) return -1;
    for (size_t i = 0; i < n; i++) {
        char c = buf[i];
        if (p->cr) { p->cr = 0; if (c == '\n') continue; }      /* CRLF */
        if (c == '\r' || c == '\n') {
            if (c == '\r') p->cr = 1;
            if (line(p, p->line, p->line_len)) { p->failed = 1; return -1; }
            p->line_len = 0;
            continue;
        }
        if (p->line_len + 2 > OC_SSE_MAX_EVENT || grow(&p->line, &p->line_cap, p->line_len + 2)) { p->failed = 1; return -1; }
        p->line[p->line_len++] = c;
    }
    return 0;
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
#endif /* OC_BLOOD */

/* ------------------------------------------------------------------ batches */
#ifndef OC_BLOOD
static const char *js(json_t *o, const char *k) { return json_string_value(json_object_get(o, k)); }
static int same(json_t *a, json_t *b, const char *k)
{
    json_t *x = json_object_get(a, k), *y = json_object_get(b, k);
    return x && y && json_equal(x, y);
}


#ifndef OC_BLOOD
int oc_event_merge(json_t *prev, json_t *next)
{
    const char *t = js(prev, "type"), *u = js(next, "type");
    if (!t || !u || strcmp(t, u)) return 0;
    json_t *a = json_object_get(prev, "data"), *b = json_object_get(next, "data");
    const char *field;
    if (!strcmp(t, "session.text.delta") || !strcmp(t, "session.reasoning.delta")) {
        if (!same(a, b, "sessionID") || !same(a, b, "assistantMessageID") || !same(a, b, "ordinal")) return 0;
        field = "delta";
    } else if (!strcmp(t, "session.tool.input.delta")) {
        if (!same(a, b, "sessionID") || !same(a, b, "assistantMessageID") || !same(a, b, "id")) return 0;
        field = "delta";
    } else if (!strcmp(t, "session.compaction.delta")) {
        if (!same(a, b, "sessionID")) return 0;
        field = "text";
    } else return 0;
    const char *x = js(a, field), *y = js(b, field);
    if (!x || !y) return 0;
    size_t lx = strlen(x), ly = strlen(y);
    char *m = malloc(lx + ly + 1);
    if (!m) return 0;
    memcpy(m, x, lx); memcpy(m + lx, y, ly + 1);
    json_object_set_new(a, field, json_stringn(m, lx + ly));
    free(m);
    return 1;
}

#endif /* OC_BLOOD */
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
void oc_evq_init(oc_evq *q, int limit)
{
    memset(q, 0, sizeof *q);
    q->limit = limit > 0 ? limit : 256;
}

void oc_evq_push(oc_evq *q, json_t *ev)
{
    q->events++;
    if (!q->cur) q->cur = json_array();
    size_t n = json_array_size(q->cur);
    if (n && oc_event_merge(json_array_get(q->cur, n - 1), ev)) { q->merged++; json_decref(ev); return; }
    json_array_append_new(q->cur, ev);
}

int oc_evq_flush(oc_evq *q)
{
    if (!q->cur || !json_array_size(q->cur)) return 0;
    if (q->n >= q->limit) { q->overflow = 1; return -1; }
    oc_batch *b = calloc(1, sizeof *b);
    if (!b) { q->overflow = 1; return -1; }
    b->events = q->cur;
    q->cur = NULL;
    if (q->tail) q->tail->next = b; else q->head = b;
    q->tail = b;
    q->n++;
    return 0;
}

oc_batch *oc_evq_pop(oc_evq *q)
{
    oc_batch *b = q->head;
    if (!b) return NULL;
    q->head = b->next;
    if (!q->head) q->tail = NULL;
    b->next = NULL;
    q->n--;
    return b;
}

void oc_batch_free(oc_batch *b) { if (b) { json_decref(b->events); free(b); } }

void oc_evq_clear(oc_evq *q)
{
    oc_batch *b;
    while ((b = oc_evq_pop(q))) oc_batch_free(b);
    json_decref(q->cur);
    q->cur = NULL;
    q->overflow = 0;
}

void oc_evq_free(oc_evq *q) { oc_evq_clear(q); }

int oc_evq_has_cur(const oc_evq *q) { return q->cur && json_array_size(q->cur); }
#endif /* OC_BLOOD */

/* ------------------------------------------------------------------ connection policy */
const oc_conn_opts oc_conn_defaults = { 10, 45000, 2000, 1000, 1000 };

/* The oc_conn policy is in Blood under OC_BLOOD
 * (blood/be.blood + glue_conn.c); oc_conn_defaults stays. */
#ifndef OC_BLOOD
void oc_conn_init(oc_conn *c, const oc_conn_opts *o, int64_t now)
{
    memset(c, 0, sizeof *c);
    c->o = o ? *o : oc_conn_defaults;
    c->status = OC_CONN_CONNECTING;
    c->next_open = now;
}

int oc_conn_poll(oc_conn *c, int64_t now)
{
    if (!c->open) return now >= c->next_open ? OC_ACT_OPEN : OC_ACT_NONE;
    if (c->status != OC_CONN_CONNECTED) {
        /* opened, but no server.connected yet */
        if (now - c->opened_at > c->o.connect_ms && now - c->last_activity > c->o.connect_ms) {
            snprintf(c->error, sizeof c->error, "no server.connected within %ld ms", c->o.connect_ms);
            return OC_ACT_DROP;
        }
        return OC_ACT_NONE;
    }
    if (now - c->last_activity > c->o.idle_ms + c->o.stall_grace_ms) {
        snprintf(c->error, sizeof c->error, "stream silent for %ld ms", (long)(now - c->last_activity));
        return OC_ACT_DROP;
    }
    return OC_ACT_NONE;
}

void oc_conn_opened(oc_conn *c, int64_t now) { c->open = 1; c->opened_at = c->last_activity = now; }
void oc_conn_activity(oc_conn *c, int64_t now) { c->last_activity = now; }

void oc_conn_connected(oc_conn *c)
{
    c->status = OC_CONN_CONNECTED;
    c->attempt = 0;
    c->error[0] = 0;
}

void oc_conn_closed(oc_conn *c, int64_t now, const char *why, int resolved)
{
    c->open = 0;
    c->status = OC_CONN_RECONNECTING;
    c->attempt++;
    if (why) snprintf(c->error, sizeof c->error, "%s", why);
    /* a freshly resolved server is tried at once, once */
    c->next_open = resolved && !c->skip_delay ? now : now + c->o.reconnect_ms;
    c->skip_delay = resolved;
}

int64_t oc_conn_deadline(const oc_conn *c)
{
    if (!c->open) return c->next_open;
    if (c->status != OC_CONN_CONNECTED) return c->opened_at + c->o.connect_ms + 1;
    return c->last_activity + c->o.idle_ms + c->o.stall_grace_ms + 1;
}
#endif /* OC_BLOOD */
