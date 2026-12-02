/* oclive.c - the live harness (Gate G2): oc_net + oc_store against a real `opencode serve`.
 *   oclive BASE PASSWORD SECONDS [DEADBASE]
 * Probes first (wrong password -> EAUTH, DEADBASE -> ECONNECT), then keeps the event stream
 * open, folds every event into the store, answers the store's reads, and whenever the
 * stream has been quiet for QUIET_MS checks the store against the server:
 *   - every session the server lists is in the store with the same title and project
 *     (not time.updated: no event carries it, and upstream's store does not track it either)
 *   - every session the store holds as present is still on the server (404 = missing)
 * A difference must persist over two quiet checks to count (an event may be in flight).
 * On AROS it also samples AvailMem(): the delta between the first check and the end.
 * The activity comes from tests/live/drive.py on the server's side. */
#include "oc_net.h"
#include "oc_store.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/exec.h>
#include <proto/dos.h>
static long avail(void) { return (long)AvailMem(MEMF_ANY); }
static void nap(void) { Delay(1); }
#else
#include <unistd.h>
static long avail(void) { return 0; }
static void nap(void) { usleep(10000); }
#endif

#define QUIET_MS 1500
#define VERIFY_EVERY_MS 5000

static oc_net *net;
static oc_store *st;
static int fails;

/* requests the harness itself makes carry a tag below this; store reads carry a heap copy */
enum { T_LIST = 1, T_ONE = 2 };

static json_t *body_json(oc_net_reply *r) { return r->len ? json_loadb(r->body, r->len, 0, NULL) : NULL; }

static oc_net_reply *blocking(const char *method, const char *path)
{
    uint64_t id = oc_net_send(net, method, path, NULL, NULL, 0, NULL);
    int64_t end = oc_now_ms() + 20000;
    while (oc_now_ms() < end) {
        oc_net_reply *r;
        while ((r = oc_net_take(net))) { if (r->id == id) return r; oc_net_reply_free(r); }
        nap();
    }
    return NULL;
}

static int probe(const char *base, const char *pw, int want, const char *what)
{
    oc_net_cfg c = { .base = base, .password = pw, .request_timeout_ms = 10000 };
    oc_net *n = oc_net_new(&c);
    oc_net_start(n);
    uint64_t id = oc_net_send(n, "GET", "/api/location", NULL, NULL, 0, NULL);
    oc_net_reply *r = NULL;
    for (int64_t end = oc_now_ms() + 15000; !r && oc_now_ms() < end; nap()) r = oc_net_take(n);
    int ok = r && r->id == id && r->err == want;
    printf("  %s %s: err=%d status=%ld %s\n", ok ? "ok  " : "FAIL", what, r ? r->err : -1, r ? r->status : 0, r ? r->error : "no reply");
    oc_net_reply_free(r);
    oc_trace("main: probe free");
    oc_net_free(n);
    oc_trace("main: probe freed");
    if (!ok) fails++;
    return ok;
}

static void send_store_reads(void)
{
    oc_store_req rq;
    while (oc_store_take_request(st, &rq)) {
        oc_store_req *copy = malloc(sizeof *copy);
        *copy = rq;
        char url[1024];
        oc_store_req_url(&rq, url, sizeof url);
        oc_net_send(net, rq.method, url, NULL, NULL, 0, copy);
    }
}

/* the server's session list, folded by the harness into {id: info} */
static json_t *server_list;
static int list_pending, mismatch_prev, mismatch_now, checks, check_fails;

static void start_check(void)
{
    json_decref(server_list);
    server_list = NULL;
    list_pending = 1;
    oc_net_send(net, "GET", "/api/session?limit=200", NULL, NULL, 0, (void *)T_LIST);
}

static int same(json_t *a, json_t *b, const char *k) { return json_equal(json_object_get(a, k), json_object_get(b, k)); }

static void finish_check(void)
{
    checks++;
    mismatch_now = 0;
    const char *id; json_t *info;
    json_t *mine = oc_store_sessions(st);
    json_object_foreach(server_list, id, info) {
        json_t *m = json_object_get(mine, id);
        if (!m || oc_store_missing(st, id) || !same(info, m, "title") || !same(info, m, "projectID")) {
            if (mismatch_prev) printf("  differs: %s server title %s, store %s\n", id,
                                      json_string_value(json_object_get(info, "title")), m ? json_string_value(json_object_get(m, "title")) : "(absent)");
            mismatch_now++;
        }
    }
    json_object_foreach(mine, id, info) {
        if (oc_store_missing(st, id) || json_object_get(server_list, id)) continue;
        if (mismatch_prev) printf("  differs: %s in the store, not on the server\n", id);
        mismatch_now++;
    }
    if (mismatch_now && mismatch_prev) check_fails++;
    mismatch_prev = mismatch_now;
}

static void on_reply(oc_net_reply *r)
{
    if ((uintptr_t)r->tag == T_LIST) {
        list_pending = 0;
        json_t *b = body_json(r);
        server_list = json_object();
        json_t *data = json_object_get(b, "data"), *s; size_t i;
        json_array_foreach(data, i, s) {
            const char *id = json_string_value(json_object_get(s, "id"));
            if (id) json_object_set(server_list, id, s);
            /* sessions the store has never seen (made before we started): load them */
            if (id && !oc_store_session(st, id) && !oc_store_missing(st, id)) oc_store_sync_session(st, id);
        }
        if (r->err || r->status != 200) { printf("  session list failed: %d %ld\n", r->err, r->status); json_decref(server_list); server_list = NULL; }
        json_decref(b);
        return;
    }
    oc_store_req *rq = r->tag;
    if (!rq) return;
    json_t *b = r->err == OC_NET_OK ? body_json(r) : NULL;
    oc_store_complete(st, rq, r->err == OC_NET_OK ? r->status : 0, b);
    json_decref(b);
    free(rq);
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: oclive BASE PASSWORD SECONDS [DEADBASE]\n"); return 2; }
    const char *base = argv[1], *pw = argv[2];
    long secs = atol(argv[3]);
    oc_trace_path = getenv("OCLIVE_TRACE");
    for (int i = 4; i < argc; i++) if (!strncmp(argv[i], "trace=", 6)) { oc_trace_path = argv[i] + 6; argc = i; break; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    printf("oclive %s for %ld s\n", base, secs);
    oc_trace("main: probe auth");
    probe(base, "wrong-password", OC_NET_EAUTH, "wrong password -> EAUTH");
    oc_trace("main: probe dead");
    if (argc > 4) probe(argv[4], pw, OC_NET_ECONNECT, "dead port -> ECONNECT");
    oc_trace("main: live");

    oc_net_cfg c = { .base = base, .password = pw, .events = 1 };
    net = oc_net_new(&c);
    if (!net || oc_net_start(net)) { printf("FAIL oclive: network task\n"); return 1; }
    oc_net_reply *loc = blocking("GET", "/api/location");
    oc_trace("main: location %p", (void *)loc);
    json_t *lj = loc ? body_json(loc) : NULL;
    const char *dir = json_string_value(json_object_get(lj, "directory"));
    if (!dir) { printf("FAIL oclive: /api/location (%s)\n", loc ? loc->error : "no reply"); return 1; }
    st = oc_store_new(dir);
    printf("  location %s\n", dir);
    json_decref(lj);
    oc_net_reply_free(loc);

    int64_t t0 = oc_now_ms(), end = t0 + secs * 1000, last_event = t0, last_check = t0, last_report = t0;
    long mem_first = 0, mem_min = 0, mem_max = 0;
    uint64_t events = 0;
    while (oc_now_ms() < end) {
        oc_batch *b;
        while ((b = oc_net_take_batch(net))) {
            size_t i; json_t *ev;
            json_array_foreach(b->events, i, ev) { oc_store_apply(st, ev); events++; }
            oc_batch_free(b);
            last_event = oc_now_ms();
        }
        send_store_reads();
        oc_net_reply *r;
        while ((r = oc_net_take(net))) { on_reply(r); oc_net_reply_free(r); }
        send_store_reads();
        int64_t now = oc_now_ms();
        if (server_list && !list_pending) {
            finish_check();
            json_decref(server_list); server_list = NULL;
            long a = avail();
            if (!mem_first) mem_first = mem_min = mem_max = a;
            if (a < mem_min) mem_min = a;
            if (a > mem_max) mem_max = a;
        }
        if (!list_pending && now - last_event >= QUIET_MS && now - last_check >= VERIFY_EVERY_MS) { last_check = now; start_check(); }
        if (now - last_report >= 60000) {
            oc_net_state s; oc_net_state_get(net, &s);
            printf("  t=%llds events=%llu merged=%llu reconnects=%llu checks=%d fails=%d sessions=%zu avail=%ld\n",
                   (long long)(now - t0) / 1000, (unsigned long long)events, (unsigned long long)s.merged,
                   (unsigned long long)s.reconnects, checks, check_fails, json_object_size(oc_store_sessions(st)), avail());
            last_report = now;
            oc_trace("main: t=%lld", (long long)(now - t0) / 1000);
        }
        nap();
    }
    oc_trace("main: end");
    oc_net_state s; oc_net_state_get(net, &s);
#ifdef __AROS__
    long mem_end_live = avail();
#endif
    oc_net_free(net);
    oc_trace("main: net freed");
    oc_store_free(st);
    json_decref(server_list);
    curl_global_cleanup();
    printf("  events=%llu batches=%llu merged=%llu reconnects=%llu overflows=%llu bytes=%llu\n",
           (unsigned long long)events, (unsigned long long)s.batches, (unsigned long long)s.merged,
           (unsigned long long)s.reconnects, (unsigned long long)s.overflows, (unsigned long long)s.bytes_in);
    printf("  checks=%d failed=%d\n", checks, check_fails);
#ifdef __AROS__
    long mem_end = avail();
    printf("  avail first=%ld min=%ld max=%ld last-live=%ld after-free=%ld live-delta=%ld\n", mem_first, mem_min, mem_max,
           mem_end_live, mem_end, mem_end_live - mem_first);
#endif
    int ok = !fails && !check_fails && checks > 0 && s.stream == OC_CONN_CONNECTED;
    printf("%s oclive: %d checks, %d failed, stream %s\n", ok ? "PASS" : "FAIL", checks, check_fails,
           s.stream == OC_CONN_CONNECTED ? "connected" : "not connected");
    return ok ? 0 : 1;
}
