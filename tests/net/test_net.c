/* test_net.c - oc_net against tests/net/mock_server.py (POSIX threads stand in for the
 * AROS network task). test_net PORT [DEADPORT]
 *   requests (GET/POST, query, JSON), many in flight from two tasks, 401 -> EAUTH and
 *   auth_failed, set_auth recovers, a delivered-then-dropped POST -> EMAYBE (never resent),
 *   a dead port -> ECONNECT, request timeout, pairing, the event stream with merging and a
 *   reconnect, stop with requests still queued -> ESTOPPED, and no TCP/IP stack
 *   (OC_TEST_NO_STACK) -> ECONNECT with OC_NET_NO_STACK, then working once it "starts". */
#include "oc_net.h"
#include "oc_sys.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static oc_lock *g_lock;
static int g_notified;
static void on_notify(void *ctx) { (void)ctx; oc_lock_take(g_lock); g_notified++; oc_lock_give(g_lock); }

static oc_net_reply *wait_reply(oc_net *n, uint64_t id, int ms)
{
    static oc_net_reply *stash[256]; static int ns;
    for (int t = 0; t < ms / 5; t++) {
        for (int i = 0; i < ns; i++) if (stash[i]->id == id) { oc_net_reply *r = stash[i]; stash[i] = stash[--ns]; return r; }
        oc_net_reply *r;
        while ((r = oc_net_take(n))) {
            if (r->id == id) return r;
            if (ns < 256) stash[ns++] = r; else oc_net_reply_free(r);
        }
        usleep(5000);
    }
    return NULL;
}

static char base[64];

static void requests(void)
{
    oc_net_cfg c = { .base = base, .password = "pw", .notify = on_notify };
    oc_net *n = oc_net_new(&c);
    CHECK(n && oc_net_start(n) == 0, "start");
    uint64_t a = oc_net_send(n, "GET", "/api/echo?x=hello%20there", NULL, NULL, 0, (void *)7);
    json_t *body = json_pack("{s:i,s:s}", "n", 42, "s", "\xc3\xa9");
    uint64_t b = oc_net_send_json(n, "POST", "/api/echo", body, NULL);
    json_decref(body);
    oc_net_reply *ra = wait_reply(n, a, 5000), *rb = wait_reply(n, b, 5000);
    CHECK(ra && ra->err == OC_NET_OK && ra->status == 200 && ra->tag == (void *)7 && strstr(ra->body, "\"hello there\""),
          "GET with query: %s", ra ? ra->body : "(none)");
    CHECK(rb && rb->err == OC_NET_OK && strstr(rb->body, "\"n\": 42") && strstr(rb->ctype, "json"), "POST JSON: %s", rb ? rb->body : "(none)");
    oc_net_reply_free(ra); oc_net_reply_free(rb);
    /* many in flight */
    uint64_t ids[40];
    for (int i = 0; i < 40; i++) { char p[64]; snprintf(p, sizeof p, "/api/echo?x=%d", i); ids[i] = oc_net_send(n, "GET", p, NULL, NULL, 0, NULL); }
    int ok = 0;
    for (int i = 0; i < 40; i++) {
        oc_net_reply *r = wait_reply(n, ids[i], 10000);
        char want[32]; snprintf(want, sizeof want, "\"x\": \"%d\"", i);
        if (r && r->err == OC_NET_OK && strstr(r->body, want)) ok++;
        oc_net_reply_free(r);
    }
    CHECK(ok == 40, "40 concurrent requests: %d ok", ok);
    /* a delivered request whose connection then drops is reported, not resent */
    uint64_t d = oc_net_send(n, "POST", "/api/drop", "application/json", "{}", 2, NULL);
    oc_net_reply *rd = wait_reply(n, d, 5000);
    CHECK(rd && rd->err == OC_NET_EMAYBE, "dropped POST -> EMAYBE (%d %s)", rd ? rd->err : -1, rd ? rd->error : "");
    oc_net_reply_free(rd);
    /* 404 is a reply, not a transport error */
    uint64_t e = oc_net_send(n, "GET", "/api/nothing", NULL, NULL, 0, NULL);
    oc_net_reply *re = wait_reply(n, e, 5000);
    CHECK(re && re->err == OC_NET_OK && re->status == 404, "404 passes through");
    oc_net_reply_free(re);
    oc_lock_take(g_lock); int notified = g_notified; oc_lock_give(g_lock);
    CHECK(notified >= 44, "notify per reply (%d)", notified);
    oc_net_state s; oc_net_state_get(n, &s);
    CHECK(s.requests == 44 && s.replies == 44 && !s.auth_failed, "counters %llu/%llu", (unsigned long long)s.requests, (unsigned long long)s.replies);
    oc_net_free(n);
}

static void auth(void)
{
    oc_net_cfg c = { .base = base, .password = "wrong" };
    oc_net *n = oc_net_new(&c);
    oc_net_start(n);
    oc_net_reply *r = wait_reply(n, oc_net_send(n, "GET", "/api/echo?x=1", NULL, NULL, 0, NULL), 5000);
    oc_net_state s; oc_net_state_get(n, &s);
    CHECK(r && r->err == OC_NET_EAUTH && r->status == 401 && s.auth_failed, "401 -> EAUTH, auth_failed");
    oc_net_reply_free(r);
    char err[128] = "";
    char *tok = oc_pair(base, "CODE-1", NULL, err, sizeof err);
    CHECK(tok && !strcmp(tok, "tok-1"), "pairing token (%s)", err);
    char *bad = oc_pair(base, "NOPE", NULL, err, sizeof err);
    CHECK(!bad && strstr(err, "404"), "bad code refused: %s", err);
    oc_net_set_auth(n, NULL, tok);
    free(tok);
    r = wait_reply(n, oc_net_send(n, "GET", "/api/echo?x=2", NULL, NULL, 0, NULL), 5000);
    oc_net_state_get(n, &s);
    CHECK(r && r->err == OC_NET_OK && !s.auth_failed, "token works after set_auth");
    oc_net_reply_free(r);
    oc_net_free(n);
}

static void failures(int deadport)
{
    char dead[64]; snprintf(dead, sizeof dead, "http://127.0.0.1:%d", deadport);
    oc_net_cfg c = { .base = dead, .password = "pw" };
    oc_net *n = oc_net_new(&c);
    oc_net_start(n);
    oc_net_reply *r = wait_reply(n, oc_net_send(n, "POST", "/api/echo", "application/json", "{}", 2, NULL), 8000);
    CHECK(r && r->err == OC_NET_ECONNECT, "dead port -> ECONNECT (%d %s)", r ? r->err : -1, r ? r->error : "");
    oc_net_reply_free(r);
    oc_net_free(n);
    oc_net_cfg c2 = { .base = base, .password = "pw", .request_timeout_ms = 500 };
    n = oc_net_new(&c2);
    oc_net_start(n);
    r = wait_reply(n, oc_net_send(n, "GET", "/api/slow", NULL, NULL, 0, NULL), 5000);
    CHECK(r && r->err == OC_NET_EMAYBE && strstr(r->error, "timed out"), "timeout -> EMAYBE (%s)", r ? r->error : "");
    oc_net_reply_free(r);
    /* stop with work queued: the slow one is running, the rest may be queued */
    uint64_t ids[5];
    for (int i = 0; i < 5; i++) ids[i] = oc_net_send(n, "GET", "/api/slow", NULL, NULL, 0, NULL);
    usleep(50000);
    oc_net_stop(n);
    int stopped = 0;
    for (int i = 0; i < 5; i++) { oc_net_reply *x = wait_reply(n, ids[i], 100); if (x && x->err != OC_NET_OK) stopped++; oc_net_reply_free(x); }
    CHECK(stopped == 5, "stop fails what is left: %d/5", stopped);
    oc_net_free(n);
}

static void events(void)
{
    oc_conn_opts o = oc_conn_defaults;
    o.reconnect_ms = 200;
    oc_net_cfg c = { .base = base, .password = "pw", .events = 1, .stream = &o, .notify = on_notify };
    oc_net *n = oc_net_new(&c);
    oc_net_start(n);
    int connected = 0, text = 0;
    char all[256] = "";
    for (int t = 0; t < 600 && connected < 2; t++) {
        oc_batch *b;
        while ((b = oc_net_take_batch(n))) {
            size_t i; json_t *ev;
            json_array_foreach(b->events, i, ev) {
                const char *ty = json_string_value(json_object_get(ev, "type"));
                if (!strcmp(ty, "server.connected")) connected++;
                if (!strcmp(ty, "session.text.delta")) {
                    text++;
                    strncat(all, json_string_value(json_object_get(json_object_get(ev, "data"), "delta")), sizeof all - strlen(all) - 1);
                }
            }
            oc_batch_free(b);
        }
        usleep(10000);
    }
    oc_net_state s; oc_net_state_get(n, &s);
    CHECK(connected == 2 && s.reconnects >= 1, "stream reconnects: %d connected, %llu reconnects", connected, (unsigned long long)s.reconnects);
    CHECK(strstr(all, "hello world") != NULL, "deltas arrive in order: '%s'", all);
    CHECK(s.events == 10 && text <= 8, "10 events, %d text after merging (merged %llu)", text, (unsigned long long)s.merged);
    CHECK(s.stream == OC_CONN_CONNECTED, "connected (%d %s)", s.stream, s.error);
    /* requests still flow while the stream is open */
    oc_net_reply *r = wait_reply(n, oc_net_send(n, "GET", "/api/stats", NULL, NULL, 0, NULL), 5000);
    CHECK(r && r->err == OC_NET_OK && strstr(r->body, "\"streams\""), "request beside the stream");
    oc_net_reply_free(r);
    oc_net_free(n);
}

static void nostack(void)
{
    oc_conn_opts o = oc_conn_defaults;
    o.reconnect_ms = 200;
    oc_net_cfg c = { .base = base, .password = "pw", .events = 1, .stream = &o };
    setenv("OC_TEST_NO_STACK", "1", 1);
    oc_net *n = oc_net_new(&c);
    oc_net_start(n);
    oc_net_reply *r = wait_reply(n, oc_net_send(n, "GET", "/api/echo?x=1", NULL, NULL, 0, NULL), 5000);
    CHECK(r && r->err == OC_NET_ECONNECT && !strcmp(r->error, OC_NET_NO_STACK), "no stack -> ECONNECT (%d %s)",
          r ? r->err : -1, r ? r->error : "");
    oc_net_reply_free(r);
    oc_net_state s;
    for (int t = 0; t < 100; t++) { oc_net_state_get(n, &s); if (strstr(s.error, "TCP/IP")) break; usleep(10000); }
    CHECK(strstr(s.error, "TCP/IP") != NULL, "stream reports no stack: %s", s.error);
    char err[128] = "";
    char *tok = oc_pair(base, "CODE-1", NULL, err, sizeof err);
    CHECK(!tok && !strcmp(err, OC_NET_NO_STACK), "pairing reports no stack: %s", err);
    unsetenv("OC_TEST_NO_STACK");
    r = wait_reply(n, oc_net_send(n, "GET", "/api/echo?x=2", NULL, NULL, 0, NULL), 5000);
    CHECK(r && r->err == OC_NET_OK, "works once the stack runs (%d %s)", r ? r->err : -1, r ? r->error : "");
    oc_net_reply_free(r);
    oc_net_free(n);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: test_net PORT [DEADPORT]\n"); return 2; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    g_lock = oc_lock_new();
    snprintf(base, sizeof base, "http://127.0.0.1:%s", argv[1]);
    requests();
    auth();
    failures(argc > 2 ? atoi(argv[2]) : 9);
    events();
    nostack();
    oc_lock_free(g_lock);
    curl_global_cleanup();
    return t_done("net");
}
