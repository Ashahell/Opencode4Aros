/* oc_net.c - see oc_net.h */
#include "oc_net.h"
#include "oc_sys.h"
#include "oc_rt.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifdef __AROS__
#include <proto/dos.h>
#include <sys/socket.h>
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>
#endif

typedef struct oc_sync { int done; oc_net_reply *r; } oc_sync;   /* owned by lock */

typedef struct job {
    uint64_t id;
    void *tag;
    oc_sync *sync;             /* a blocking caller waits on this instead of the reply queue */
    struct curl_slist *extra;  /* caller's headers */
    char method[8];
    char *url;
    char *body; size_t blen;
    char ctype[64];
    CURL *easy;
    struct curl_slist *hdr;
    char *rbuf; size_t rlen, rcap;
    char rctype[64];
    char errbuf[CURL_ERROR_SIZE];
    int nostack;               /* not started: no TCP/IP stack */
    struct job *next;
} job;

struct oc_net {
    oc_net_cfg cfg;
    char *base, *user, *password, *cafile;
    oc_lock *lock;
    oc_task *task;
    int stop;                          /* owned by lock */
    oc_task *self;                     /* network task only */
    job *inq, *inq_tail;              /* queued by oc_net_send, owned by lock */
    oc_net_reply *outq, *outq_tail;   /* finished, owned by lock */
    oc_evq evq;                        /* event batches, owned by lock */
    uint64_t next_id;
    oc_net_state st;                   /* owned by lock */
    /* network task only */
    CURLM *multi;
    job *running;
    /* the event stream */
    CURL *ev;
    struct curl_slist *ev_hdr;
    oc_sse_parser sse;
    oc_conn conn;
    int64_t next_flush;
    int ev_bad;
};

static char *dup0(const char *s) { if (!s) return NULL; size_t n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }

/* Request bodies and extra header lines may carry a credential (a Bearer in an MCP server's
 * config, say): they are cleared before they are freed. Volatile stores, so the compiler keeps them. */
static void wipe(void *p, size_t n) { volatile unsigned char *v = p; while (n--) *v++ = 0; }
static void free_wiped(void *p, size_t n) { if (p) { wipe(p, n); free(p); } }
static void slist_free_wiped(struct curl_slist *l)
{
    for (struct curl_slist *e = l; e; e = e->next) if (e->data) wipe(e->data, strlen(e->data));
    curl_slist_free_all(l);
}

/* ------------------------------------------------------------------ owner side */
oc_net *oc_net_new(const oc_net_cfg *cfg)
{
    oc_net *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->cfg = *cfg;
    n->base = dup0(cfg->base);
    n->user = dup0(cfg->user ? cfg->user : "opencode");
    n->password = dup0(cfg->password);
    n->cafile = dup0(cfg->cafile);
    if (!n->cfg.request_timeout_ms) n->cfg.request_timeout_ms = 30000;
    n->lock = oc_lock_new();
    oc_evq_init(&n->evq, cfg->queue ? cfg->queue : 256);
    if (!n->lock || !n->base) { oc_net_free(n); return NULL; }
    return n;
}

static void notify(oc_net *n) { if (n->cfg.notify) n->cfg.notify(n->cfg.notify_ctx); }

static uint64_t enqueue(oc_net *n, const char *method, const char *path, const char *ctype,
                        const void *body, size_t len, void *tag, oc_sync *sync, const char *const *headers)
{
    job *j = calloc(1, sizeof *j);
    if (!j) return 0;
    size_t bl = strlen(n->base), pl = strlen(path);
    j->url = malloc(bl + pl + 1);
    if (!j->url) { free(j); return 0; }
    memcpy(j->url, n->base, bl);
    memcpy(j->url + bl, path, pl + 1);
    snprintf(j->method, sizeof j->method, "%s", method);
    if (ctype) snprintf(j->ctype, sizeof j->ctype, "%s", ctype);
    if (body) {
        j->body = malloc(len + 1);
        if (!j->body) { free(j->url); free(j); return 0; }
        memcpy(j->body, body, len);
        j->body[len] = 0;
        j->blen = len;
    }
    j->tag = tag;
    j->sync = sync;
    for (; headers && headers[0]; headers += 2) {
        if (!headers[1]) continue;
        char h[512]; snprintf(h, sizeof h, "%s: %s", headers[0], headers[1]);
        j->extra = curl_slist_append(j->extra, h);
        wipe(h, sizeof h);
    }
    oc_lock_take(n->lock);
    j->id = ++n->next_id;
    if (n->inq_tail) n->inq_tail->next = j; else n->inq = j;
    n->inq_tail = j;
    n->st.requests++;
    oc_lock_give(n->lock);
    uint64_t id = j->id;              /* j belongs to the network task from here */
    oc_task_wake(n->task);
    return id;
}

uint64_t oc_net_send(oc_net *n, const char *method, const char *path, const char *ctype,
                     const void *body, size_t len, void *tag)
{
    return enqueue(n, method, path, ctype, body, len, tag, NULL, NULL);
}

static void sleep_a_little(void);

oc_net_reply *oc_net_call(oc_net *n, const char *method, const char *path, const char *const *headers,
                          const char *ctype, const void *body, size_t len)
{
    oc_sync sy = { 0, NULL };
    if (!enqueue(n, method, path, ctype, body, len, NULL, &sy, headers)) return NULL;
    for (;;) {
        oc_lock_take(n->lock);
        int done = sy.done;
        oc_lock_give(n->lock);
        if (done) return sy.r;
        sleep_a_little();
    }
}

/* oc_transport_fn for the generated ocapi_* calls (ctx = the oc_net) */
int oc_net_transport(void *ctx, const oc_req *rq, oc_resp *resp)
{
    oc_net *n = ctx;
    char *js = rq->json ? json_dumps(rq->json, JSON_COMPACT | JSON_ENCODE_ANY) : NULL;
    const void *body = js ? (const void *)js : rq->raw;
    size_t len = js ? strlen(js) : rq->raw_len;
    const char *ctype = js ? "application/json" : rq->raw_type;
    oc_net_reply *r = oc_net_call(n, rq->method, rq->path, rq->headers, ctype, body, len);
    free_wiped(js, js ? len : 0);
    memset(resp, 0, sizeof *resp);
    if (!r || (r->err != OC_NET_OK && r->err != OC_NET_EAUTH)) { oc_net_reply_free(r); return -1; }
    resp->status = r->status;
    if (strstr(r->ctype, "json")) resp->json = json_loadb(r->body, r->len, 0, NULL);
    if (!resp->json) {
        resp->bytes.p = (unsigned char *)r->body; resp->bytes.n = r->len;
        r->body = NULL;
    }
    oc_net_reply_free(r);
    return 0;
}

uint64_t oc_net_send_json(oc_net *n, const char *method, const char *path, json_t *json, void *tag)
{
    if (!json) return oc_net_send(n, method, path, NULL, NULL, 0, tag);
    char *s = json_dumps(json, JSON_COMPACT | JSON_ENCODE_ANY);
    if (!s) return 0;
    uint64_t id = oc_net_send(n, method, path, "application/json", s, strlen(s), tag);
    free(s);
    return id;
}

oc_net_reply *oc_net_take(oc_net *n)
{
    oc_lock_take(n->lock);
    oc_net_reply *r = n->outq;
    if (r) { n->outq = r->next; if (!n->outq) n->outq_tail = NULL; r->next = NULL; }
    oc_lock_give(n->lock);
    return r;
}

void oc_net_reply_free(oc_net_reply *r) { if (r) { free(r->body); free(r); } }

oc_batch *oc_net_take_batch(oc_net *n)
{
    oc_lock_take(n->lock);
    oc_batch *b = oc_evq_pop(&n->evq);
    oc_lock_give(n->lock);
    return b;
}

void oc_net_set_auth(oc_net *n, const char *user, const char *password)
{
    oc_lock_take(n->lock);
    free(n->user); n->user = dup0(user ? user : "opencode");
    free_wiped(n->password, n->password ? strlen(n->password) : 0); n->password = dup0(password);
    n->st.auth_failed = 0;
    oc_lock_give(n->lock);
    oc_task_wake(n->task);
}

void oc_net_state_get(oc_net *n, oc_net_state *out)
{
    oc_lock_take(n->lock);
    *out = n->st;
    out->merged = n->evq.merged;
    oc_lock_give(n->lock);
}

/* ------------------------------------------------------------------ network task */
static size_t on_body(char *d, size_t s, size_t m, void *u)
{
    job *j = u;
    size_t k = s * m;
    if (j->rlen + k + 1 > j->rcap) {
        size_t c = j->rcap ? j->rcap * 2 : 4096;
        while (c < j->rlen + k + 1) c *= 2;
        char *p = realloc(j->rbuf, c);
        if (!p) return 0;
        j->rbuf = p; j->rcap = c;
    }
    memcpy(j->rbuf + j->rlen, d, k);
    j->rlen += k;
    j->rbuf[j->rlen] = 0;
    return k;
}

static void auth(oc_net *n, CURL *c)
{
    oc_lock_take(n->lock);
    if (n->password) {
        curl_easy_setopt(c, CURLOPT_HTTPAUTH, (long)CURLAUTH_BASIC);
        curl_easy_setopt(c, CURLOPT_USERNAME, n->user);
        curl_easy_setopt(c, CURLOPT_PASSWORD, n->password);   /* curl copies */
    }
    oc_lock_give(n->lock);
}

#ifdef __AROS__
/* AROSTCP's default 128 KiB receive buffer makes it offer TCP window scaling. When the peer
 * does not take it (QEMU's user-mode network), AROSTCP still advertises a scaled window
 * (328 bytes), then 0 after one segment, and sends no window update when curl reads: every
 * response larger than that waits for the server's persist probe (~5 s). A receive buffer
 * that fits without scaling avoids the option altogether. (65535 does not: soreserve rounds
 * it up.) See wiki/port/phase2-core.md. */
static int aros_sockopt(void *u, curl_socket_t fd, curlsocktype t)
{
    int v = 32768;
    (void)u; (void)t;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, sizeof v);
    return CURL_SOCKOPT_OK;
}
#endif

static void common(oc_net *n, CURL *c)
{
#ifdef __AROS__
    curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, aros_sockopt);
#endif
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    if (n->cafile) curl_easy_setopt(c, CURLOPT_CAINFO, n->cafile);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    auth(n, c);
}

static void start_job(oc_net *n, job *j)
{
    if (!oc_net_up()) { j->nostack = 1; j->easy = NULL; return; }
    CURL *c = curl_easy_init();
    j->easy = c;
    if (!c) return;
    curl_easy_setopt(c, CURLOPT_URL, j->url);
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, j->method);
    if (!strcmp(j->method, "GET")) curl_easy_setopt(c, CURLOPT_HTTPGET, 1L);
    if (j->body) {
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, j->body);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)j->blen);
    } else if (strcmp(j->method, "GET") && strcmp(j->method, "DELETE") && strcmp(j->method, "HEAD")) {
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, "");
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)0);
    }
    j->hdr = curl_slist_append(j->hdr, "accept: application/json");
    if (j->ctype[0]) {
        char h[96]; snprintf(h, sizeof h, "content-type: %s", j->ctype);
        j->hdr = curl_slist_append(j->hdr, h);
    }
    j->hdr = curl_slist_append(j->hdr, "expect:");
    for (struct curl_slist *e = j->extra; e; e = e->next) j->hdr = curl_slist_append(j->hdr, e->data);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, j->hdr);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, j);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, j->errbuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, n->cfg.request_timeout_ms);
    curl_easy_setopt(c, CURLOPT_PRIVATE, j);
    common(n, c);
    curl_multi_add_handle(n->multi, c);
    j->next = n->running;
    n->running = j;
}

#ifdef OC_BLOOD
/* The decisions are in Blood under OC_BLOOD (blood/bn.blood + glue_net.c);
 * the C side owns the curl calls and the buffers. */
int oc_net_reply_err(CURLcode rc, long status, int has_easy, int nostack);
int oc_net_pair_error(CURLcode rc, long status);
int64_t oc_net_flush_step(int rc, int had);
#endif

static void finish_job(oc_net *n, job *j, CURLcode rc)
{
    oc_trace("net: finish %llu rc=%d", (unsigned long long)j->id, (int)rc);
    oc_net_reply *r = calloc(1, sizeof *r);
    if (r) {
        r->id = j->id;
        r->tag = j->tag;
        r->curl = (int)rc;
        if (j->easy) curl_easy_getinfo(j->easy, CURLINFO_RESPONSE_CODE, &r->status);
        char *ct = NULL;
        if (j->easy) curl_easy_getinfo(j->easy, CURLINFO_CONTENT_TYPE, &ct);
        if (ct) snprintf(r->ctype, sizeof r->ctype, "%s", ct);
#ifdef OC_BLOOD
        r->err = oc_net_reply_err(rc, r->status, j->easy != NULL, j->nostack);
#else
        if (!j->easy) r->err = j->nostack ? OC_NET_ECONNECT : OC_NET_ENOMEM;
        else if (rc == CURLE_OK) r->err = r->status == 401 ? OC_NET_EAUTH : OC_NET_OK;
        else if (rc == CURLE_COULDNT_RESOLVE_HOST || rc == CURLE_COULDNT_CONNECT ||
                 rc == CURLE_COULDNT_RESOLVE_PROXY || rc == CURLE_SSL_CONNECT_ERROR ||
                 rc == CURLE_PEER_FAILED_VERIFICATION)
            r->err = OC_NET_ECONNECT;
        else r->err = OC_NET_EMAYBE;
#endif
        if (j->nostack) snprintf(r->error, sizeof r->error, "%s", OC_NET_NO_STACK);
        else if (rc != CURLE_OK) snprintf(r->error, sizeof r->error, "%s", j->errbuf[0] ? j->errbuf : curl_easy_strerror(rc));
        r->body = j->rbuf; r->len = j->rlen;
        j->rbuf = NULL;
        if (!r->body) r->body = dup0("");
    }
    if (j->easy) { curl_multi_remove_handle(n->multi, j->easy); curl_easy_cleanup(j->easy); }
    slist_free_wiped(j->hdr);
    slist_free_wiped(j->extra);
    oc_sync *sy = j->sync;
    free(j->rbuf); free(j->url); free_wiped(j->body, j->blen + 1); free(j);
    oc_lock_take(n->lock);
    n->st.replies++;
    if (r && r->err == OC_NET_EAUTH) n->st.auth_failed = 1;
    if (sy) { sy->r = r; sy->done = 1; r = NULL; }
    else if (r) { if (n->outq_tail) n->outq_tail->next = r; else n->outq = r; n->outq_tail = r; }
    oc_lock_give(n->lock);
    if (!sy) notify(n);
}

/* ---- the event stream ---- */
static void on_sse_event(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    oc_net *n = ctx;
    json_t *j = json_loadb(data, len, 0, NULL);
    if (!j) { n->ev_bad++; return; }
    const char *t = json_string_value(json_object_get(j, "type"));
    if (t && !strcmp(t, "server.connected")) oc_conn_connected(&n->conn);
    oc_lock_take(n->lock);
    n->st.events++;
    oc_evq_push(&n->evq, j);
    oc_lock_give(n->lock);
}

static void on_sse_comment(void *ctx) { (void)ctx; }

static size_t on_stream(char *d, size_t s, size_t m, void *u)
{
    oc_net *n = u;
    size_t k = s * m;
    long code = 0;
    curl_easy_getinfo(n->ev, CURLINFO_RESPONSE_CODE, &code);
    if (code != 200) return k;                 /* an error body; the status is handled at the end */
    oc_conn_activity(&n->conn, oc_now_ms());
    n->st.bytes_in += k;
    if (oc_sse_feed(&n->sse, d, k)) return 0;  /* broken stream: abort, reconnect */
    return k;
}

static void open_stream(oc_net *n, int64_t now)
{
    oc_trace("net: open stream");
    if (!oc_net_up()) {
        oc_conn_closed(&n->conn, now, OC_NET_NO_STACK, 0);
        oc_lock_take(n->lock);
        n->st.stream = n->conn.status;
        n->st.attempt = n->conn.attempt;
        snprintf(n->st.error, sizeof n->st.error, "%s", n->conn.error);
        oc_lock_give(n->lock);
        notify(n);
        return;
    }
    CURL *c = curl_easy_init();
    if (!c) { oc_conn_closed(&n->conn, now, "out of memory", 0); return; }
    n->ev = c;
    char *url = malloc(strlen(n->base) + 16);
    sprintf(url, "%s/api/event", n->base);
    curl_easy_setopt(c, CURLOPT_URL, url);
    free(url);                                  /* curl copies */
    n->ev_hdr = curl_slist_append(NULL, "accept: text/event-stream");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, n->ev_hdr);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_stream);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, n);
    common(n, c);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, NULL);   /* no buffering decoder on the stream */
    oc_sse_reset(&n->sse);
    curl_multi_add_handle(n->multi, c);
    oc_conn_opened(&n->conn, now);
}

static void close_stream(oc_net *n, int64_t now, const char *why)
{
    if (!n->ev) return;
    oc_trace("net: close stream: %s", why);
    long code = 0;
    curl_easy_getinfo(n->ev, CURLINFO_RESPONSE_CODE, &code);
    curl_multi_remove_handle(n->multi, n->ev);
    curl_easy_cleanup(n->ev);
    curl_slist_free_all(n->ev_hdr);
    n->ev = NULL; n->ev_hdr = NULL;
    oc_lock_take(n->lock);
    if (code == 401) n->st.auth_failed = 1;
    n->st.reconnects++;
    /* what a dropped stream held is stale: the next server.connected resynchronizes */
    oc_lock_give(n->lock);
    char msg[128];
    snprintf(msg, sizeof msg, "%s (HTTP %ld)", why, code);
    oc_conn_closed(&n->conn, now, msg, 0);
    oc_lock_take(n->lock);
    n->st.stream = n->conn.status;
    n->st.attempt = n->conn.attempt;
    snprintf(n->st.error, sizeof n->st.error, "%s", n->conn.error);
    oc_lock_give(n->lock);
    notify(n);
}

static void stream_tick(oc_net *n, int64_t now)
{
    int act = oc_conn_poll(&n->conn, now);
    if (act == OC_ACT_OPEN) {
        oc_lock_take(n->lock);
        int locked_out = n->st.auth_failed;
        oc_lock_give(n->lock);
        if (!locked_out) open_stream(n, now);
        else n->conn.next_open = now + n->conn.o.reconnect_ms;
    } else if (act == OC_ACT_DROP) close_stream(n, now, n->conn.error);
    if (now >= n->next_flush) {
        n->next_flush = now + n->conn.o.flush_ms;
        oc_lock_take(n->lock);
        int had = oc_evq_has_cur(&n->evq);
        int rc = oc_evq_flush(&n->evq);
#ifdef OC_BLOOD
        int64_t step = oc_net_flush_step(rc, had);
        if (step < 0) { n->st.overflows++; oc_evq_clear(&n->evq); }
        else {
            n->st.batches += (int)(step & 255);
            n->st.overflows += (int)((step >> 8) & 255);
            if ((step >> 8) & 255) oc_evq_clear(&n->evq);
        }
        n->st.stream = n->conn.status;
        oc_lock_give(n->lock);
        if (step < 0 || ((step >> 16) & 255) == 2) close_stream(n, now, "event queue full");
        else if (((step >> 16) & 255) == 1) notify(n);
#else
        if (rc == 0 && had) n->st.batches++;
        if (rc < 0) { n->st.overflows++; oc_evq_clear(&n->evq); }
        n->st.stream = n->conn.status;
        oc_lock_give(n->lock);
        if (rc < 0) close_stream(n, now, "event queue full");
        else if (had) notify(n);
#endif
    }
}

#define OC_NET_MAX_CONNS 6

static void net_main(oc_task *self, void *arg)
{
    oc_net *n = arg;
    n->self = self;
    oc_trace("net: task up");
    oc_task_ready(self);
    n->multi = curl_multi_init();
    /* at most OC_NET_MAX_CONNS sockets per task, the event stream included; more requests wait
       in curl's queue. AROSTCP refuses connects past about 50 open sockets in all (Phase 7,
       ocstress), and the app, the worker and OCUpdate may run side by side. */
    if (n->multi) curl_multi_setopt(n->multi, CURLMOPT_MAX_TOTAL_CONNECTIONS, (long)OC_NET_MAX_CONNS);
    oc_trace("net: multi %p", (void *)n->multi);
    oc_sse_init(&n->sse, on_sse_event, on_sse_comment, n);
    oc_conn_init(&n->conn, n->cfg.stream, oc_now_ms());
    for (;;) {
        oc_lock_take(n->lock);
        int stop = n->stop || !n->multi;
        job *q = stop ? NULL : n->inq;
        if (stop) { oc_lock_give(n->lock); break; }
        n->inq = n->inq_tail = NULL;
        oc_lock_give(n->lock);
        while (q) { job *nx = q->next; q->next = NULL; start_job(n, q); if (!q->easy) finish_job(n, q, CURLE_OUT_OF_MEMORY); q = nx; }
        int still = 0;
        oc_trace("net: perform");
        curl_multi_perform(n->multi, &still);
        oc_trace("net: performed, %d running", still);
        CURLMsg *m; int left;
        while ((m = curl_multi_info_read(n->multi, &left))) {
            if (m->msg != CURLMSG_DONE) continue;
            if (m->easy_handle == n->ev) { close_stream(n, oc_now_ms(), curl_easy_strerror(m->data.result)); continue; }
            job *j = NULL;
            curl_easy_getinfo(m->easy_handle, CURLINFO_PRIVATE, (char **)&j);
            CURLcode rc = m->data.result;
            job **pp = &n->running;
            while (*pp && *pp != j) pp = &(*pp)->next;
            if (*pp) *pp = j->next;
            if (j) finish_job(n, j, rc);
        }
        int64_t now = oc_now_ms();
        if (n->cfg.events) stream_tick(n, now);
        long wait = 1000;
        if (n->cfg.events) {
            int64_t dl = oc_conn_deadline(&n->conn);
            if (dl - now < wait) wait = (long)(dl - now);
            oc_lock_take(n->lock);
            int pending = oc_evq_has_cur(&n->evq);
            oc_lock_give(n->lock);
            if (pending && n->next_flush - now < wait) wait = (long)(n->next_flush - now);
        }
        long ct = -1;
        curl_multi_timeout(n->multi, &ct);
        if (ct >= 0 && ct < wait) wait = ct;
        if (wait < 0) wait = 0;
        oc_lock_take(n->lock);
        int queued = n->inq != NULL;
        oc_lock_give(n->lock);
        if (!queued) { oc_trace("net: wait %ld", wait); int w = oc_task_wait(self, n->multi, wait); oc_trace("net: woke %d", w); }
    }
    oc_trace("net: stopping");
    /* stop: everything still queued or running fails */
    close_stream(n, oc_now_ms(), "stopped");
    while (n->running) { job *j = n->running; n->running = j->next; finish_job(n, j, CURLE_ABORTED_BY_CALLBACK); }
    oc_lock_take(n->lock);
    job *q = n->inq; n->inq = n->inq_tail = NULL;
    oc_lock_give(n->lock);
    while (q) {
        job *nx = q->next;
        oc_net_reply *r = calloc(1, sizeof *r);
        if (r) {
            r->id = q->id; r->tag = q->tag; r->err = OC_NET_ESTOPPED; r->body = dup0("");
        }
        oc_lock_take(n->lock);
        if (q->sync) { q->sync->r = r; q->sync->done = 1; }
        else if (r) { if (n->outq_tail) n->outq_tail->next = r; else n->outq = r; n->outq_tail = r; }
        oc_lock_give(n->lock);
        slist_free_wiped(q->extra);
        free(q->url); free_wiped(q->body, q->blen + 1); free(q);
        q = nx;
    }
    if (n->multi) curl_multi_cleanup(n->multi);
    n->multi = NULL;
    oc_sse_free(&n->sse);
    notify(n);
    oc_trace("net: task done");
}

static void stop_at_exit(void *n) { oc_net_stop(n); }

int oc_net_start(oc_net *n)
{
    n->task = oc_task_start("ocore network", net_main, n);
    oc_task_on_exit(n->task, stop_at_exit, n);
    return n->task ? 0 : -1;
}

void oc_net_stop(oc_net *n)
{
    if (!n->task) return;
    oc_trace("net: stop requested");
    oc_lock_take(n->lock);
    n->stop = 1;
    oc_lock_give(n->lock);
    oc_task_wake(n->task);
    oc_task_join(n->task);
    oc_trace("net: joined");
    n->task = NULL;
}

void oc_net_free(oc_net *n)
{
    if (!n) return;
    oc_net_stop(n);
    oc_net_reply *r;
    while ((r = oc_net_take(n))) oc_net_reply_free(r);
    oc_evq_free(&n->evq);
    if (n->lock) oc_lock_free(n->lock);
    free(n->base); free(n->user); free_wiped(n->password, n->password ? strlen(n->password) : 0); free(n->cafile);
    free(n);
}

#ifdef __AROS__
static void sleep_a_little(void) { Delay(1); }
#else
#include <unistd.h>
static void sleep_a_little(void) { usleep(2000); }
#endif

/* ------------------------------------------------------------------ pairing */
char *oc_pair(const char *base, const char *code, const char *cafile, char *err, size_t errlen)
{
    if (!oc_net_up()) { snprintf(err, errlen, "%s", OC_NET_NO_STACK); return NULL; }
    CURL *c = curl_easy_init();
    if (!c) { snprintf(err, errlen, "out of memory"); return NULL; }
    job j; memset(&j, 0, sizeof j);
    char url[512], esc[160];
    char *e = curl_easy_escape(c, code, 0);
    snprintf(esc, sizeof esc, "%s", e ? e : "");
    curl_free(e);
    snprintf(url, sizeof url, "%s/auth/connect/%s", base, esc);
    struct curl_slist *h = curl_slist_append(NULL, "accept: application/json");
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &j);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 15000L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
#ifdef __AROS__
    curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, aros_sockopt);
#endif
    if (cafile) curl_easy_setopt(c, CURLOPT_CAINFO, cafile);
    CURLcode rc = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    char *token = NULL;
#ifdef OC_BLOOD
    int perr = oc_net_pair_error(rc, status);
    if (perr == 0) snprintf(err, errlen, "%s", curl_easy_strerror(rc));
    else if (perr == 1) snprintf(err, errlen, "The pair code is wrong, already used or expired.");
    else if (perr == 2) snprintf(err, errlen, "pairing refused (HTTP %ld)", status);
    else {
#else
    if (rc != CURLE_OK) snprintf(err, errlen, "%s", curl_easy_strerror(rc));
    else if (status == 401) snprintf(err, errlen, "The pair code is wrong, already used or expired.");
    else if (status != 200) snprintf(err, errlen, "pairing refused (HTTP %ld)", status);
    else {
#endif
        json_t *doc = json_loads(j.rbuf ? j.rbuf : "", 0, NULL);
        const char *t = json_string_value(json_object_get(doc, "token"));
        if (t) token = dup0(t); else snprintf(err, errlen, "no token in the pairing answer");
        json_decref(doc);
    }
    free(j.rbuf);
    return token;
}
