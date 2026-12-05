/* test_big.c - large transcripts (Phase 7): the store and the transcript view with 1000 and
 * 10000 messages and parts. Checks the results and that 10x the work takes well under 100x
 * the time (nothing quadratic). Prints the times; the AROS build runs the same program.
 *   test_big [N]     N defaults to 10000 (the small run is N/10) */
#include "oc_store.h"
#include "oc_view.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>

static double now_ms(void)
{
    return (double)clock() * 1000.0 / CLOCKS_PER_SEC;
}

static void ev(oc_store *s, const char *fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    json_error_t je;
    json_t *e = json_loads(buf, 0, &je);
    if (!e) { CHECK(0, "bad event %s: %s", buf, je.text); return; }
    oc_store_apply(s, e);
    json_decref(e);
}

/* A session whose first page is empty, so the transcript exists and events build it. */
static oc_store *empty_session(void)
{
    oc_store *s = oc_store_new("/w");
    ev(s, "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_b\",\"info\":{\"id\":\"ses_b\",\"title\":\"big\",\"time\":{\"created\":1,\"updated\":1}}}}");
    oc_store_sync_messages(s, "ses_b");
    oc_store_req rq;
    while (oc_store_take_request(s, &rq)) {
        json_t *b = json_loads(rq.kind == OC_READ_MESSAGES ? "{\"data\":[]}" : "{}", 0, NULL);
        oc_store_complete(s, &rq, 200, b);
        json_decref(b);
    }
    return s;
}

/* n assistant messages, each one step with one text part of 3 deltas. Returns ms. */
static double many_messages(int n, oc_store **out)
{
    oc_store *s = empty_session();
    double t0 = now_ms();
    for (int i = 0; i < n; i++) {
        ev(s, "{\"type\":\"session.step.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"started\":%d,\"agent\":\"build\"}}", i, i, i);
        ev(s, "{\"type\":\"session.text.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"ordinal\":0}}", i, i);
        for (int k = 0; k < 3; k++)
            ev(s, "{\"type\":\"session.text.delta\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"delta\":\"word%d \"}}", i, i, k);
        ev(s, "{\"type\":\"session.text.ended\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"text\":\"message %d\"}}", i, i, i);
    }
    double t = now_ms() - t0;
    *out = s;
    return t;
}

/* one assistant message with n text parts. Returns ms. */
static double many_parts(int n, oc_store **out)
{
    oc_store *s = empty_session();
    double t0 = now_ms();
    ev(s, "{\"type\":\"session.step.started\",\"created\":1,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_one\",\"started\":1,\"agent\":\"build\"}}");
    for (int i = 0; i < n; i++) {
        ev(s, "{\"type\":\"session.text.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_one\",\"ordinal\":%d}}", i, i);
        ev(s, "{\"type\":\"session.text.delta\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_one\",\"delta\":\"part %d\"}}", i, i);
        ev(s, "{\"type\":\"session.text.ended\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_one\",\"text\":\"part %d\"}}", i, i);
    }
    double t = now_ms() - t0;
    *out = s;
    return t;
}

/* drop the reads the store asks for (the server's answers do not matter here) */
static void drain(oc_store *s)
{
    oc_store_req rq;
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 503, NULL);
}

/* n turns: execution started, a step with one tool call and a text part, execution ended. */
static double many_turns(int n, oc_store **out)
{
    oc_store *s = empty_session();
    double t0 = now_ms();
    for (int i = 0; i < n; i++) {
        ev(s, "{\"type\":\"session.execution.started\",\"id\":\"evt_s%06d\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\"}}", i, i);
        ev(s, "{\"type\":\"session.step.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"started\":%d,\"agent\":\"build\"}}", i, i, i);
        ev(s, "{\"type\":\"session.tool.input.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"name\":\"read\"}}", i, i, i);
        ev(s, "{\"type\":\"session.tool.called\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"input\":{\"path\":\"f%d\"}}}", i, i, i, i);
        ev(s, "{\"type\":\"session.tool.success\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"content\":[{\"type\":\"text\",\"text\":\"ok\"}]}}", i, i, i);
        ev(s, "{\"type\":\"session.text.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"ordinal\":0}}", i, i);
        ev(s, "{\"type\":\"session.text.ended\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"text\":\"turn %d\"}}", i, i, i);
        ev(s, "{\"type\":\"session.execution.succeeded\",\"id\":\"evt_e%06d\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\"}}", i, i);
        drain(s);
    }
    double t = now_ms() - t0;
    *out = s;
    return t;
}

/* drops the reads and says whether one was the transcript's head (asked when a turn ends with
 * a tool still streaming or running) */
static int head_read(oc_store *s)
{
    int head = 0;
    oc_store_req rq;
    while (oc_store_take_request(s, &rq)) {
        if (rq.kind == OC_READ_MESSAGES) head = 1;
        oc_store_complete(s, &rq, 503, NULL);
    }
    return head;
}

static void turn_end(oc_store *s, int i)
{
    ev(s, "{\"type\":\"session.execution.succeeded\",\"id\":\"evt_x%06d\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\"}}", i, i);
}

/* has_live_tool() skips messages it has seen without a live tool; a later change to one of
 * them must still count. */
static void live_tools(void)
{
    oc_store *s = empty_session();
    for (int i = 0; i < 3; i++)
        ev(s, "{\"type\":\"session.step.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"started\":%d}}", i, i, i);
    head_read(s);
    ev(s, "{\"type\":\"session.tool.input.started\",\"created\":1,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_000000\",\"id\":\"call_a\",\"name\":\"read\"}}");
    turn_end(s, 10);
    CHECK(head_read(s), "a streaming tool in the first message: head read");
    turn_end(s, 11);
    CHECK(head_read(s), "still streaming: head read again");
    ev(s, "{\"type\":\"session.tool.failed\",\"created\":2,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_000000\",\"id\":\"call_a\",\"error\":\"x\"}}");
    turn_end(s, 12);
    CHECK(!head_read(s), "tool ended: no head read");
    turn_end(s, 13);
    CHECK(!head_read(s), "nothing live: no head read");
    ev(s, "{\"type\":\"session.tool.input.started\",\"created\":3,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_000001\",\"id\":\"call_b\",\"name\":\"read\"}}");
    turn_end(s, 14);
    CHECK(head_read(s), "a new tool in an already scanned message: head read");
    oc_store_free(s);
}

static double view(oc_store *s, size_t *len)
{
    oc_buf b = { 0 };
    double t0 = now_ms();
    oc_view_transcript(oc_store_messages(s, "ses_b"), 0, &b);
    double t = now_ms() - t0;
    *len = b.len;
    free(b.p);
    return t;
}

/* 10x the work in under 30x the time; tiny times (clock granularity) always pass */
static int linear(double small, double big)
{
    return big < 200.0 || big < 30.0 * (small > 1.0 ? small : 1.0);
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 10000;
    if (n < 100) n = 100;
    int m = n / 10;
    live_tools();
    oc_store *a, *b;
    size_t la, lb;

    double ta = many_messages(m, &a), tb = many_messages(n, &b);
    CHECK(json_array_size(oc_store_messages(b, "ses_b")) == (size_t)n, "%d messages kept (%zu)", n,
          json_array_size(oc_store_messages(b, "ses_b")));
    double va = view(a, &la), vb = view(b, &lb);
    printf("  messages: store %d in %.0f ms, %d in %.0f ms; view %zu bytes in %.0f ms, %zu bytes in %.0f ms\n",
           m, ta, n, tb, la, va, lb, vb);
    CHECK(linear(ta, tb), "store: %d messages %.0f ms vs %d in %.0f ms", n, tb, m, ta);
    CHECK(linear(va, vb), "view: %d messages %.0f ms vs %d in %.0f ms", n, vb, m, va);
    char last[32]; snprintf(last, sizeof last, "message %d", n - 1);
    oc_buf chk = { 0 };
    oc_view_transcript(oc_store_messages(b, "ses_b"), 0, &chk);
    CHECK(chk.p && strstr(chk.p, last), "last message shown");
    free(chk.p);
    oc_store_free(a); oc_store_free(b);

    ta = many_parts(m, &a); tb = many_parts(n, &b);
    json_t *msg = json_array_get(oc_store_messages(b, "ses_b"), 0);
    CHECK(json_array_size(json_object_get(msg, "content")) == (size_t)n, "%d parts kept (%zu)", n,
          json_array_size(json_object_get(msg, "content")));
    va = view(a, &la); vb = view(b, &lb);
    printf("  parts: store %d in %.0f ms, %d in %.0f ms; view %zu bytes in %.0f ms, %zu bytes in %.0f ms\n",
           m, ta, n, tb, la, va, lb, vb);
    CHECK(linear(ta, tb), "store: %d parts %.0f ms vs %d in %.0f ms", n, tb, m, ta);
    CHECK(linear(va, vb), "view: %d parts %.0f ms vs %d in %.0f ms", n, vb, m, va);
    oc_store_free(a); oc_store_free(b);

    ta = many_turns(m, &a); tb = many_turns(n, &b);
    CHECK(json_array_size(oc_store_messages(b, "ses_b")) == (size_t)(2 * n), "%d turns: %d messages (%zu)", n, 2 * n,
          json_array_size(oc_store_messages(b, "ses_b")));
    va = view(a, &la); vb = view(b, &lb);
    printf("  turns: store %d in %.0f ms, %d in %.0f ms; view %zu bytes in %.0f ms, %zu bytes in %.0f ms\n",
           m, ta, n, tb, la, va, lb, vb);
    CHECK(linear(ta, tb), "store: %d turns %.0f ms vs %d in %.0f ms", n, tb, m, ta);
    CHECK(linear(va, vb), "view: %d turns %.0f ms vs %d in %.0f ms", n, vb, m, va);
    oc_store_free(a); oc_store_free(b);
    return t_done("big");
}
