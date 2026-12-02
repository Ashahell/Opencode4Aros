/* test_sse.c - oc_sse: parser (every split point, CRLF/CR, multi-line data, comments,
 * retry, size limit), delta merging and batching, connection policy on a fake clock, and the
 * recorded server stream (tests/fixtures) through parser + queue + store.
 *   test_sse [CASSETTE.json] */
#include "oc_sse.h"
#include "oc_store.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int events, comments; char last[256], ev[64], id[64]; json_t *all; } sink;

static void on_ev(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    sink *s = ctx;
    s->events++;
    snprintf(s->last, sizeof s->last, "%.*s", (int)len, data);
    snprintf(s->ev, sizeof s->ev, "%s", event);
    snprintf(s->id, sizeof s->id, "%s", id);
    if (s->all) json_array_append_new(s->all, json_stringn(data, len));
}
static void on_cm(void *ctx) { ((sink *)ctx)->comments++; }

static void parser(void)
{
    const char *stream = ": heartbeat\n\ndata: {\"a\":1}\n\nevent: x\nid: 7\ndata: line1\ndata: line2\n\nretry: 1500\n\n"
                         "data:nospace\r\n\r\ndata: cr\r\rdata\n\n";
    size_t n = strlen(stream);
    for (size_t split = 0; split <= n; split++) {               /* every chunk boundary */
        oc_sse_parser p; sink s; memset(&s, 0, sizeof s);
        s.all = json_array();
        oc_sse_init(&p, on_ev, on_cm, &s);
        oc_sse_feed(&p, stream, split);
        oc_sse_feed(&p, stream + split, n - split);
        int ok = s.events == 5 && s.comments == 1 && p.retry_ms == 1500 &&
                 !strcmp(json_string_value(json_array_get(s.all, 0)), "{\"a\":1}") &&
                 !strcmp(json_string_value(json_array_get(s.all, 1)), "line1\nline2") &&
                 !strcmp(json_string_value(json_array_get(s.all, 2)), "nospace") &&
                 !strcmp(json_string_value(json_array_get(s.all, 3)), "cr") &&
                 !strcmp(json_string_value(json_array_get(s.all, 4)), "");
        CHECK(ok, "split %zu: events=%d comments=%d retry=%ld", split, s.events, s.comments, p.retry_ms);
        json_decref(s.all);
        oc_sse_free(&p);
        if (!ok) break;
    }
    /* event name and id */
    oc_sse_parser p; sink s; memset(&s, 0, sizeof s);
    oc_sse_init(&p, on_ev, on_cm, &s);
    oc_sse_feed(&p, "event: x\nid: 7\ndata: d\n\n", 24);
    CHECK(!strcmp(s.ev, "x") && !strcmp(s.id, "7"), "event/id fields");
    /* one byte at a time */
    sink t; memset(&t, 0, sizeof t);
    oc_sse_parser q; oc_sse_init(&q, on_ev, on_cm, &t);
    const char *one = "data: {\"type\":\"server.connected\"}\n\n";
    for (size_t i = 0; one[i]; i++) oc_sse_feed(&q, one + i, 1);
    CHECK(t.events == 1 && strstr(t.last, "server.connected"), "byte by byte");
    oc_sse_free(&q);
    /* the size limit fails the stream instead of growing without bound */
    char *big = malloc(1 << 20);
    memset(big, 'x', 1 << 20);
    oc_sse_feed(&p, "data: ", 6);
    int rc = 0;
    for (int i = 0; i < 5 && rc == 0; i++) rc = oc_sse_feed(&p, big, 1 << 20);
    CHECK(rc == -1 && oc_sse_feed(&p, "\n\n", 2) == -1, "oversized event fails the stream");
    oc_sse_reset(&p);
    CHECK(oc_sse_feed(&p, "data: ok\n\n", 10) == 0 && !strcmp(s.last, "ok"), "reset after failure");
    free(big);
    oc_sse_free(&p);
}

static json_t *J(const char *s) { json_t *j = json_loads(s, 0, NULL); if (!j) { printf("bad json %s\n", s); exit(2); } return j; }

static void batches(void)
{
    oc_evq q; oc_evq_init(&q, 2);
    oc_evq_push(&q, J("{\"type\":\"session.text.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"ordinal\":0,\"delta\":\"he\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.text.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"ordinal\":0,\"delta\":\"llo\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.text.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"ordinal\":1,\"delta\":\"!\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.compaction.delta\",\"data\":{\"sessionID\":\"s\",\"text\":\"a\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.compaction.delta\",\"data\":{\"sessionID\":\"s\",\"text\":\"b\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.tool.input.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"id\":\"c\",\"delta\":\"{\"}}"));
    oc_evq_push(&q, J("{\"type\":\"session.tool.input.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"id\":\"c\",\"delta\":\"}\"}}"));
    CHECK(oc_evq_flush(&q) == 0, "flush");
    oc_batch *b = oc_evq_pop(&q);
    CHECK(b && json_array_size(b->events) == 4 && q.merged == 3, "adjacent deltas merged: %zu events, %llu merged",
          b ? json_array_size(b->events) : 0, (unsigned long long)q.merged);
    CHECK(!strcmp(json_string_value(json_object_get(json_object_get(json_array_get(b->events, 0), "data"), "delta")), "hello") &&
          !strcmp(json_string_value(json_object_get(json_object_get(json_array_get(b->events, 2), "data"), "text")), "ab") &&
          !strcmp(json_string_value(json_object_get(json_object_get(json_array_get(b->events, 3), "data"), "delta")), "{}"),
          "merged text");
    oc_batch_free(b);
    /* a full queue drops the stream rather than losing deltas */
    for (int i = 0; i < 3; i++) { oc_evq_push(&q, J("{\"type\":\"x\"}")); oc_evq_flush(&q); }
    CHECK(q.overflow && q.n == 2, "overflow at the limit");
    oc_evq_clear(&q);
    CHECK(!q.overflow && q.n == 0, "cleared");
    oc_evq_free(&q);
}

static void policy(void)
{
    oc_conn c; oc_conn_init(&c, NULL, 0);
    CHECK(oc_conn_poll(&c, 0) == OC_ACT_OPEN, "open at once");
    oc_conn_opened(&c, 0);
    CHECK(oc_conn_poll(&c, 1000) == OC_ACT_NONE, "waiting for server.connected");
    CHECK(oc_conn_poll(&c, 2001) == OC_ACT_DROP, "connect timeout");
    oc_conn_closed(&c, 2001, "timeout", 0);
    CHECK(c.attempt == 1 && oc_conn_poll(&c, 2500) == OC_ACT_NONE && oc_conn_poll(&c, 3001) == OC_ACT_OPEN, "reconnect delay");
    oc_conn_opened(&c, 3001);
    oc_conn_connected(&c);
    CHECK(c.attempt == 0 && c.status == OC_CONN_CONNECTED, "connected resets attempts");
    oc_conn_activity(&c, 10000);
    CHECK(oc_conn_poll(&c, 10000 + 46000) == OC_ACT_NONE, "heartbeat window + grace");
    CHECK(oc_conn_poll(&c, 10000 + 46001) == OC_ACT_DROP, "silent stream dropped");
    oc_conn_closed(&c, 60000, "idle", 1);
    CHECK(oc_conn_poll(&c, 60000) == OC_ACT_OPEN, "fresh resolution skips the delay");
    oc_conn_opened(&c, 60000);
    oc_conn_closed(&c, 60001, "again", 1);
    CHECK(oc_conn_poll(&c, 60001) == OC_ACT_NONE, "only once");
}

/* the recorded stream, cut into 7-byte chunks, through parser, queue and store */
typedef struct { oc_evq q; int bad; } pipe_t;
static void to_queue(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    pipe_t *p = ctx;
    json_t *j = json_loadb(data, len, 0, NULL);
    if (!j) { p->bad++; return; }
    oc_evq_push(&p->q, j);
}

static void recorded(const char *path)
{
    json_t *c = json_load_file(path, 0, NULL);
    CHECK(c != NULL, "load %s", path);
    if (!c) return;
    size_t i; json_t *it;
    json_array_foreach(json_object_get(c, "interactions"), i, it) {
        json_t *rs = json_object_get(it, "response");
        const char *ct = json_string_value(json_object_get(json_object_get(rs, "headers"), "content-type"));
        if (!ct || !strstr(ct, "event-stream")) continue;
        const char *body = json_string_value(json_object_get(rs, "body"));
        pipe_t p; memset(&p, 0, sizeof p);
        oc_evq_init(&p.q, 256);
        oc_sse_parser ps; oc_sse_init(&ps, to_queue, NULL, &p);
        size_t n = strlen(body);
        for (size_t k = 0; k < n; k += 7) oc_sse_feed(&ps, body + k, n - k < 7 ? n - k : 7);
        oc_evq_flush(&p.q);
        oc_store *st = oc_store_new("/home/user/project");
        oc_batch *b; size_t events = 0; json_t *ev;
        int first_connected = 0;
        while ((b = oc_evq_pop(&p.q))) {
            size_t j;
            json_array_foreach(b->events, j, ev) {
                if (!events) first_connected = !strcmp(json_string_value(json_object_get(ev, "type")), "server.connected");
                oc_store_apply(st, ev);
                events++;
            }
            oc_batch_free(b);
        }
        oc_store_req rq; int reqs = 0;
        while (oc_store_take_request(st, &rq)) { oc_store_complete(st, &rq, 0, NULL); reqs++; }
        printf("  recorded stream: %llu events (%zu after merging), %d reads asked, revision %llu\n",
               (unsigned long long)p.q.events, events, reqs, (unsigned long long)oc_store_revision(st));
        CHECK(p.bad == 0 && p.q.events == 31 && first_connected, "recorded stream: %d bad", p.bad);
        oc_store_free(st);
        oc_sse_free(&ps);
        oc_evq_free(&p.q);
    }
    json_decref(c);
}

int main(int argc, char **argv)
{
    parser();
    batches();
    policy();
    if (argc > 1) recorded(argv[1]);
    return t_done("sse");
}
