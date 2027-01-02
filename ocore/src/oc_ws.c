/* oc_ws.c - see oc_ws.h */
#include "oc_ws.h"
#include "oc_sys.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef __AROS__
#include <sys/socket.h>
/* curl keeps one bsdsocket base per task (lib/amigaos.c); setsockopt must use the same */
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>
#endif

typedef struct frame { int kind; size_t len; struct frame *next; char data[]; } frame;

struct oc_ws {
    oc_ws_cfg cfg;
    char *url, *user, *password, *cafile;
    struct curl_slist *hdr;
    oc_lock *lock;
    oc_task *task;
    /* under lock */
    frame *out, *out_tail; int out_n;
    oc_ws_msg *in, *in_tail; int in_n;
    int state, closing, ended;
    long http_status;
    /* the task's own */
    CURL *c;
    curl_socket_t fd;
    char *buf; size_t have, cap; int kind;
    char err[CURL_ERROR_SIZE];
};

static char *dup0(const char *s) { if (!s) return NULL; size_t n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }
static void notify(oc_ws *w) { if (w->cfg.notify) w->cfg.notify(w->cfg.notify_ctx); }

static oc_ws_msg *msg_new(int kind, const void *data, size_t len)
{
    oc_ws_msg *m = malloc(sizeof *m + len + 1);
    if (!m) return NULL;
    m->kind = kind; m->len = len; m->next = NULL;
    if (len) memcpy(m->data, data, len);
    m->data[len] = 0;
    return m;
}

static void push_in(oc_ws *w, oc_ws_msg *m)
{
    oc_lock_take(w->lock);
    if (w->in_tail) w->in_tail->next = m; else w->in = m;
    w->in_tail = m; w->in_n++;
    oc_lock_give(w->lock);
}

/* The one last message: OC_WS_CLOSED or OC_WS_FAILED. */
static void finish(oc_ws *w, int kind, const char *why)
{
    if (w->ended) return;
    w->ended = 1;
    oc_trace("ws: end %d %s", kind, why ? why : "");
    oc_ws_msg *m = msg_new(kind, why ? why : "", why ? strlen(why) : 0);
    oc_lock_take(w->lock);
    w->state = OC_WS_ENDED;
    oc_lock_give(w->lock);
    if (m) push_in(w, m);
    notify(w);
}

static void fail_rc(oc_ws *w, CURLcode rc, const char *what)
{
    char t[CURL_ERROR_SIZE + 64];
    snprintf(t, sizeof t, "%s: %s", what, w->err[0] ? w->err : curl_easy_strerror(rc));
    finish(w, OC_WS_FAILED, t);
}

#define SEND_LIMIT_MS 30000

/* Sends one whole frame; 0, or -1 after finish(). */
#ifdef OC_BLOOD
/* The pump and send decisions are in Blood under OC_BLOOD (blood/bw.blood +
 * glue_ws.c); the C side owns the buffers and the curl calls. */
size_t oc_ws_grow_cap(size_t cap, size_t max);
int64_t oc_ws_frame_step(int flags, int64_t bytesleft, int64_t kind, int64_t have, int64_t got, int64_t max);
int oc_ws_send_step(CURLcode rc, int64_t off, int64_t n, int64_t now, int64_t end);
#endif

static int send_all(oc_ws *w, oc_task *self, int flags, const char *p, size_t n)
{
    size_t off = 0;
    int64_t end = oc_now_ms() + SEND_LIMIT_MS;
    do {
        size_t sent = 0;
        CURLcode rc = curl_ws_send(w->c, p + off, n - off, &sent, 0, flags);
        off += sent;
#ifdef OC_BLOOD
        int step = oc_ws_send_step(rc, (int64_t)off, (int64_t)n, oc_now_ms(), end);
        if (step == 1) { oc_task_wait_fd(self, w->fd, 1, 200); continue; }
        if (step == 0) continue;
        if (step == 3) { finish(w, OC_WS_FAILED, "send: timed out"); return -1; }
        if (step == 4) { fail_rc(w, rc, "send"); return -1; }
        return 0;
#else
        if (rc == CURLE_AGAIN || (rc == CURLE_OK && off < n)) {
            if (oc_now_ms() > end) { finish(w, OC_WS_FAILED, "send: timed out"); return -1; }
            if (rc == CURLE_AGAIN) oc_task_wait_fd(self, w->fd, 1, 200);
            continue;
        }
        if (rc) { fail_rc(w, rc, "send"); return -1; }
#endif
    } while (off < n);
    return 0;
}

static void reply_close(oc_ws *w)
{
    size_t sent = 0;
    curl_ws_send(w->c, "", 0, &sent, 0, CURLWS_CLOSE);
}

/* Reads until curl has nothing more. 0, or 1 once the socket ended. Stops early when the
 * owner's queue is full (unless `closing`, which drains everything). */
static int pump(oc_ws *w, int closing)
{
    size_t max = w->cfg.max_message;
    int got_any = 0, ret = 0;
    for (;;) {
        if (w->cap - w->have < 4096 && w->cap < max + 1) {
#ifdef OC_BLOOD
            size_t nc = oc_ws_grow_cap(w->cap, max);
            if (!nc) { finish(w, OC_WS_FAILED, "out of memory"); ret = 1; break; }
#else
            size_t nc = w->cap * 2 < 16384 ? 16384 : w->cap * 2;
            if (nc > max + 1) nc = max + 1;
#endif
            char *nb = realloc(w->buf, nc);
            if (!nb) { finish(w, OC_WS_FAILED, "out of memory"); ret = 1; break; }
            w->buf = nb; w->cap = nc;
        }
        if (w->have >= w->cap) { finish(w, OC_WS_FAILED, "message too large"); ret = 1; break; }
        size_t got = 0;
        const struct curl_ws_frame *m = NULL;
        CURLcode rc = curl_ws_recv(w->c, w->buf + w->have, w->cap - w->have, &got, &m);
        if (rc == CURLE_AGAIN) break;
        /* the stream ended without a close frame: closed, as cli-rs */
        if (rc == CURLE_GOT_NOTHING) { finish(w, OC_WS_CLOSED, ""); ret = 1; break; }
        if (rc) { fail_rc(w, rc, "recv"); ret = 1; break; }
#ifdef OC_BLOOD
        {
            int64_t r = oc_ws_frame_step(m->flags, (int64_t)m->bytesleft, w->kind,
                                         (int64_t)w->have, (int64_t)got, (int64_t)max);
            if (r < 0) { finish(w, OC_WS_FAILED, "out of memory"); ret = 1; break; }
            int act = (int)(r & 255);
            if (act == 1) {
                if (!closing) reply_close(w);
                finish(w, OC_WS_CLOSED, "");
                ret = 1; break;
            }
            if (act == 5) {
                /* answered here: curl's own pong waits in its send buffer until the next send */
                size_t sent = 0;
                CURLcode src = curl_ws_send(w->c, w->buf + w->have, got, &sent, 0, CURLWS_PONG);
                if (src && src != CURLE_AGAIN) { fail_rc(w, src, "pong"); ret = 1; break; }
                continue;
            }
            if (act == 0) continue;
            w->kind = (int)((r >> 8) & 255);
            w->have = (size_t)(r >> 16);
            if (act == 4) { finish(w, OC_WS_FAILED, "message too large"); ret = 1; break; }
            if (act == 3) {
                oc_ws_msg *msg = msg_new(w->kind, w->buf, w->have);
                w->have = 0; w->kind = 0;
                if (!msg) { finish(w, OC_WS_FAILED, "out of memory"); ret = 1; break; }
                push_in(w, msg);
                got_any = 1;
                oc_lock_take(w->lock);
                int full = w->in_n >= w->cfg.queue;
                oc_lock_give(w->lock);
                if (full && !closing) break;
            }
        }
#else
        if (m->flags & CURLWS_CLOSE) {
            if (!closing) reply_close(w);
            finish(w, OC_WS_CLOSED, "");
            ret = 1; break;
        }
        if (m->flags & CURLWS_PING) {
            /* answered here: curl's own pong waits in its send buffer until the next send */
            if (m->bytesleft == 0) {
                size_t sent = 0;
                CURLcode src = curl_ws_send(w->c, w->buf + w->have, got, &sent, 0, CURLWS_PONG);
                if (src && src != CURLE_AGAIN) { fail_rc(w, src, "pong"); ret = 1; break; }
            }
            continue;
        }
        if (m->flags & CURLWS_PONG) continue;
        if (!w->kind) w->kind = (m->flags & CURLWS_BINARY) ? OC_WS_BINARY : OC_WS_TEXT;
        w->have += got;
        if (w->have > max) { finish(w, OC_WS_FAILED, "message too large"); ret = 1; break; }
        if (m->bytesleft == 0 && !(m->flags & CURLWS_CONT)) {
            oc_ws_msg *msg = msg_new(w->kind, w->buf, w->have);
            w->have = 0; w->kind = 0;
            if (!msg) { finish(w, OC_WS_FAILED, "out of memory"); ret = 1; break; }
            push_in(w, msg);
            got_any = 1;
            oc_lock_take(w->lock);
            int full = w->in_n >= w->cfg.queue;
            oc_lock_give(w->lock);
            if (full && !closing) break;
        }
#endif
    }
    if (got_any && !w->ended) notify(w);
    return ret;
}

#ifdef __AROS__
/* As oc_net.c: a receive buffer that needs no TCP window scaling (see wiki/port/phase2-core.md). */
static int aros_sockopt(void *u, curl_socket_t fd, curlsocktype t)
{
    int v = 32768;
    (void)u; (void)t;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, sizeof v);
    return CURL_SOCKOPT_OK;
}
#endif

static int connect_ws(oc_ws *w)
{
    if (!oc_net_up()) { finish(w, OC_WS_FAILED, OC_NET_NO_STACK); return -1; }
    CURL *c = w->c = curl_easy_init();
    if (!c) { finish(w, OC_WS_FAILED, "out of memory"); return -1; }
    curl_easy_setopt(c, CURLOPT_URL, w->url);
    curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(c, CURLOPT_WS_OPTIONS, (long)CURLWS_NOAUTOPONG);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, w->cfg.connect_timeout_ms);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 2 * w->cfg.connect_timeout_ms);   /* the handshake */
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, w->err);
#ifdef __AROS__
    curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, aros_sockopt);
#endif
    if (w->cafile) curl_easy_setopt(c, CURLOPT_CAINFO, w->cafile);
    if (w->hdr) curl_easy_setopt(c, CURLOPT_HTTPHEADER, w->hdr);
    if (w->password) {
        curl_easy_setopt(c, CURLOPT_HTTPAUTH, (long)CURLAUTH_BASIC);
        curl_easy_setopt(c, CURLOPT_USERNAME, w->user ? w->user : "opencode");
        curl_easy_setopt(c, CURLOPT_PASSWORD, w->password);
    }
    CURLcode rc = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (rc) {
        oc_lock_take(w->lock);
        w->http_status = status == 101 ? 0 : status;
        oc_lock_give(w->lock);
        if (status && status != 101) {
            char t[64];
            snprintf(t, sizeof t, "handshake: HTTP %ld", status);
            finish(w, OC_WS_FAILED, t);
        } else fail_rc(w, rc, "connect");
        return -1;
    }
    if (curl_easy_getinfo(c, CURLINFO_ACTIVESOCKET, &w->fd) || w->fd == CURL_SOCKET_BAD) {
        finish(w, OC_WS_FAILED, "connect: no socket");
        return -1;
    }
    /* timeouts apply to the handshake only; the socket lives as long as the owner wants */
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 0L);
    return 0;
}

static void close_ws(oc_ws *w, oc_task *self)
{
    unsigned char code[2] = { 0x03, 0xe8 };   /* 1000, normal */
    size_t sent = 0;
    CURLcode rc = w->cfg.close_normal ? curl_ws_send(w->c, code, 2, &sent, 0, CURLWS_CLOSE)
                                      : curl_ws_send(w->c, "", 0, &sent, 0, CURLWS_CLOSE);
    oc_trace("ws: close frame rc=%d", rc);
    int64_t end = oc_now_ms() + OC_WS_CLOSE_GRACE_MS;
    while (!w->ended && rc == CURLE_OK) {
        if (pump(w, 1)) break;
        int64_t left = end - oc_now_ms();
        if (left <= 0) break;
        oc_task_wait_fd(self, w->fd, 0, (long)left);
    }
    finish(w, OC_WS_CLOSED, "");
}

static void ws_main(oc_task *self, void *arg)
{
    oc_ws *w = arg;
    oc_task_ready(self);
    w->fd = CURL_SOCKET_BAD;
    if (connect_ws(w) == 0) {
        oc_lock_take(w->lock);
        if (w->state == OC_WS_CONNECTING) w->state = OC_WS_OPEN;
        oc_lock_give(w->lock);
        notify(w);
        for (;;) {
            oc_lock_take(w->lock);
            frame *q = w->out;
            int was_full = w->out_n >= OC_WS_QUEUE;
            w->out = w->out_tail = NULL; w->out_n = 0;
            int closing = w->closing;
            oc_lock_give(w->lock);
            if (was_full) notify(w);   /* room again */
            int dead = 0;
            while (q) {
                frame *nx = q->next;
                if (!dead && send_all(w, self, q->kind == OC_WS_BINARY ? CURLWS_BINARY : CURLWS_TEXT, q->data, q->len)) dead = 1;
                free(q);
                q = nx;
            }
            if (dead) break;
            if (closing) { close_ws(w, self); break; }
            oc_lock_take(w->lock);
            int full = w->in_n >= w->cfg.queue;
            oc_lock_give(w->lock);
            if (!full && pump(w, 0)) break;
            oc_lock_take(w->lock);
            int queued = w->out != NULL || w->closing;
            full = w->in_n >= w->cfg.queue;
            oc_lock_give(w->lock);
            /* a full queue waits for the owner's take (a wake), not for the socket */
            if (!queued) oc_task_wait_fd(self, full ? CURL_SOCKET_BAD : w->fd, 0, 1000);
        }
    }
    if (w->c) curl_easy_cleanup(w->c);
    w->c = NULL;
    free(w->buf); w->buf = NULL;
    oc_trace("ws: task done");
}

static void close_at_exit(void *w) { oc_ws_close(w); }

oc_ws *oc_ws_open(const oc_ws_cfg *cfg)
{
    oc_ws *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    w->cfg = *cfg;
    if (w->cfg.queue <= 0) w->cfg.queue = OC_WS_QUEUE;
    if (!w->cfg.max_message) w->cfg.max_message = OC_WS_MAX_MESSAGE;
    if (w->cfg.connect_timeout_ms <= 0) w->cfg.connect_timeout_ms = 5000;
    w->url = dup0(cfg->url); w->user = dup0(cfg->user); w->password = dup0(cfg->password);
    w->cafile = dup0(cfg->cafile);
    w->lock = oc_lock_new();
    int ok = w->url && w->lock && (!cfg->user || w->user) && (!cfg->password || w->password) && (!cfg->cafile || w->cafile);
    for (const char *const *h = cfg->headers; ok && h && h[0]; h += 2) {
        size_t n = strlen(h[0]) + strlen(h[1]) + 3;
        char *line = malloc(n);
        if (!line) { ok = 0; break; }
        snprintf(line, n, "%s: %s", h[0], h[1]);
        struct curl_slist *s = curl_slist_append(w->hdr, line);
        free(line);
        if (!s) { ok = 0; break; }
        w->hdr = s;
    }
    w->cfg.url = w->url; w->cfg.user = w->user; w->cfg.password = w->password; w->cfg.cafile = w->cafile;
    w->cfg.headers = NULL;
    if (ok) w->task = oc_task_start("ocore websocket", ws_main, w);
    oc_task_on_exit(w->task, close_at_exit, w);
    if (!w->task) {
        curl_slist_free_all(w->hdr);
        if (w->lock) oc_lock_free(w->lock);
        free(w->url); free(w->user); free(w->password); free(w->cafile); free(w);
        return NULL;
    }
    return w;
}

int oc_ws_send(oc_ws *w, int kind, const void *data, size_t len)
{
    frame *f = malloc(sizeof *f + len);
    if (!f) return -2;
    f->kind = kind; f->len = len; f->next = NULL;
    if (len) memcpy(f->data, data, len);
    int r = 0;
    oc_lock_take(w->lock);
    if (w->state == OC_WS_ENDED || w->closing) r = -1;
    else if (w->out_n >= OC_WS_QUEUE) r = -2;
    else {
        if (w->out_tail) w->out_tail->next = f; else w->out = f;
        w->out_tail = f; w->out_n++;
    }
    oc_lock_give(w->lock);
    if (r) { free(f); return r; }
    oc_task_wake(w->task);
    return 0;
}

oc_ws_msg *oc_ws_take(oc_ws *w)
{
    oc_lock_take(w->lock);
    oc_ws_msg *m = w->in;
    int was_full = w->in_n >= w->cfg.queue;
    if (m) {
        w->in = m->next;
        if (!w->in) w->in_tail = NULL;
        w->in_n--;
        m->next = NULL;
    }
    oc_lock_give(w->lock);
    if (m && was_full && w->task) oc_task_wake(w->task);   /* the task may read again */
    return m;
}

void oc_ws_msg_free(oc_ws_msg *m) { free(m); }

int oc_ws_state(oc_ws *w)
{
    oc_lock_take(w->lock);
    int s = w->state;
    oc_lock_give(w->lock);
    return s;
}

long oc_ws_http_status(oc_ws *w)
{
    oc_lock_take(w->lock);
    long s = w->http_status;
    oc_lock_give(w->lock);
    return s;
}

void oc_ws_close(oc_ws *w)
{
    if (!w || !w->task) return;
    oc_lock_take(w->lock);
    w->closing = 1;
    oc_lock_give(w->lock);
    oc_task_wake(w->task);
    oc_task_join(w->task);
    w->task = NULL;
}

void oc_ws_free(oc_ws *w)
{
    if (!w) return;
    oc_ws_close(w);
    oc_ws_msg *m;
    while ((m = oc_ws_take(w))) oc_ws_msg_free(m);
    while (w->out) { frame *nx = w->out->next; free(w->out); w->out = nx; }
    curl_slist_free_all(w->hdr);
    oc_lock_free(w->lock);
    free(w->url); free(w->user); free(w->password); free(w->cafile);
    free(w);
}

/* ------------------------------------------------------------------ URLs
 * oc_ws_url is in Blood under OC_BLOOD (blood/bw.blood + glue_ws.c); the
 * socket code above is unchanged. */
#ifndef OC_BLOOD
typedef struct { char *p; size_t n, cap; int bad; } sb;
static void sb_add(sb *b, const char *s, size_t n)
{
    if (b->bad) return;
    if (b->n + n + 1 > b->cap) {
        size_t nc = (b->n + n + 1) * 2;
        char *np = realloc(b->p, nc);
        if (!np) { b->bad = 1; return; }
        b->p = np; b->cap = nc;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}
static void sb_str(sb *b, const char *s) { sb_add(b, s, strlen(s)); }
static void sb_enc(sb *b, const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || strchr("-._~", ch)) sb_add(b, (const char *)&ch, 1);
        else { char e[3] = { '%', hex[ch >> 4], hex[ch & 15] }; sb_add(b, e, 3); }
    }
}

char *oc_ws_url(const char *base, const char *path, const char *const *query)
{
    const char *sep = strstr(base, "://");
    if (!sep) return NULL;
    size_t sl = (size_t)(sep - base);
    const char *scheme;
    if ((sl == 4 && !strncmp(base, "http", 4)) || (sl == 2 && !strncmp(base, "ws", 2))) scheme = "ws";
    else if ((sl == 5 && !strncmp(base, "https", 5)) || (sl == 3 && !strncmp(base, "wss", 3))) scheme = "wss";
    else return NULL;
    const char *auth = sep + 3, *ae = auth + strcspn(auth, "/?#");
    if (ae == auth) return NULL;
    const char *bp = ae, *be = bp + strcspn(bp, "?#");
    const char *bq = *be == '?' ? be + 1 : NULL, *bqe = bq ? bq + strcspn(bq, "#") : NULL;

    sb u = {0};
    sb_str(&u, scheme); sb_str(&u, "://"); sb_add(&u, auth, (size_t)(ae - auth));
    if (be == bp) sb_str(&u, "/"); else sb_add(&u, bp, (size_t)(be - bp));
    if (be != bp && be[-1] != '/') sb_str(&u, "/");
    sb_str(&u, path ? path : "");

    /* the base's pairs, then each query key: replace the first with that key (dropping the
     * rest) or append */
    enum { MAXP = 64 };
    const char *ps[MAXP]; size_t pl[MAXP]; int np = 0;
    for (const char *q = bq; q && q < bqe && np < MAXP;) {
        const char *e = q; while (e < bqe && *e != '&') e++;
        if (e > q) { ps[np] = q; pl[np] = (size_t)(e - q); np++; }
        q = e + 1;
    }
    const char *const *val[MAXP] = {0};
    char drop[MAXP] = {0};
    const char *const *extra[MAXP]; int ne = 0;
    for (const char *const *k = query; k && k[0]; k += 2) {
        size_t kl = strlen(k[0]);
        int hit = -1;
        for (int i = 0; i < np; i++) {
            size_t key = strcspn(ps[i], "=&");
            if (key > pl[i]) key = pl[i];
            if (key == kl && !strncmp(ps[i], k[0], kl)) { if (hit < 0) hit = i; else drop[i] = 1; }
        }
        if (hit >= 0) val[hit] = k;
        else if (ne < MAXP) extra[ne++] = k;
    }
    int first = 1;
    for (int i = 0; i < np; i++) {
        if (drop[i]) continue;
        sb_str(&u, first ? "?" : "&"); first = 0;
        if (val[i]) { sb_enc(&u, val[i][0]); sb_str(&u, "="); sb_enc(&u, val[i][1] ? val[i][1] : ""); }
        else sb_add(&u, ps[i], pl[i]);
    }
    for (int i = 0; i < ne; i++) {
        sb_str(&u, first ? "?" : "&"); first = 0;
        sb_enc(&u, extra[i][0]); sb_str(&u, "="); sb_enc(&u, extra[i][1] ? extra[i][1] : "");
    }
    if (u.bad) { free(u.p); return NULL; }
    return u.p;
}
#endif /* OC_BLOOD */
