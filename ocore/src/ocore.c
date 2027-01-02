/* ocore.c - see ocore.h */
#include "ocore.h"
#include "oc_sys.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef __AROS__
#include <proto/exec.h>
#endif

typedef struct pending { void (*done)(void *, const oc_net_reply *); void *ctx; } pending;
enum { OCT_STORE = 1, OCT_USER = 2 };
typedef struct tagged { int kind; union { oc_store_req rq; pending p; } u; } tagged;

struct oc_core {
    oc_core_cfg cfg;
    char *dir;
    oc_net *net;
    oc_store *store;
    oc_client client;
    void *task; int sigbit;
    void (*cb)(void *); void *cb_ctx;
    uint64_t seen_rev;
    int why;
};

static void on_news(void *ctx)
{
    oc_core *c = ctx;
#ifdef __AROS__
    if (c->task && c->sigbit >= 0) Signal((struct Task *)c->task, 1UL << c->sigbit);
#endif
    if (c->cb) c->cb(c->cb_ctx);
}

oc_core *oc_init(const oc_core_cfg *cfg)
{
    oc_core *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->cfg = *cfg;
    c->sigbit = -1;
    if (cfg->directory) c->dir = strdup(cfg->directory);
    oc_net_cfg nc = { .base = cfg->base, .user = cfg->user, .password = cfg->password, .cafile = cfg->cafile,
                      .events = 1, .notify = on_news, .notify_ctx = c };
    c->net = oc_net_new(&nc);
    if (!c->net) { free(c->dir); free(c); return NULL; }
    c->client.send = oc_net_transport;
    c->client.ctx = c->net;
    return c;
}

const char *oc_core_directory(oc_core *c) { return c->dir; }

void oc_events_signal(oc_core *c, void *task, int sigbit) { c->task = task; c->sigbit = sigbit; }
void oc_events_callback(oc_core *c, void (*fn)(void *), void *ctx) { c->cb = fn; c->cb_ctx = ctx; }

/* In Blood under OC_BLOOD (blood/bc.blood + glue_why.c). */
#ifndef OC_BLOOD
int oc_why_of(const char *base, const oc_net_reply *r)
{
    const char *s = base ? strstr(base, "://") : NULL;
    if (s) {
        size_t n = (size_t)(s - base);
        if (!(n == 4 && !strncasecmp(base, "http", 4)) && !(n == 5 && !strncasecmp(base, "https", 5))) return OC_WHY_ADDRESS;
        if (!s[3] || s[3] == '/' || strstr(s + 3, "://")) return OC_WHY_ADDRESS;   /* http://http://...: "http" is no host */
    }
    if (!r) return OC_WHY_START;
    if (r->err == OC_NET_EAUTH) return OC_WHY_PASSWORD;
    if (r->err == OC_NET_OK) return r->status >= 500 ? OC_WHY_SERVER : OC_WHY_NOT_OPENCODE;
    if (r->err == OC_NET_ENOMEM || r->err == OC_NET_ESTOPPED) return OC_WHY_START;
    if (!strcmp(r->error, OC_NET_NO_STACK)) return OC_WHY_NO_STACK;
    switch (r->curl) {
    case CURLE_URL_MALFORMAT: return OC_WHY_ADDRESS;
    case CURLE_COULDNT_RESOLVE_HOST: return OC_WHY_NO_HOST;
    case CURLE_COULDNT_CONNECT: case CURLE_OPERATION_TIMEDOUT: return OC_WHY_NO_SERVER;
    default: return OC_WHY_NOT_OPENCODE;    /* it answered, but not in HTTP, or broke off */
    }
}
#endif /* OC_BLOOD */

int oc_connect_why(oc_core *c) { return c->why; }

int oc_connect(oc_core *c)
{
    c->why = OC_WHY_START;
    if (oc_net_start(c->net)) return -1;
    if (!c->dir) {
        oc_net_reply *r = oc_net_call(c->net, "GET", "/api/location", NULL, NULL, NULL, 0);
        json_t *j = r && r->err == OC_NET_OK && r->status == 200 ? json_loadb(r->body, r->len, 0, NULL) : NULL;
        const char *d = json_string_value(json_object_get(j, "directory"));
        if (d) c->dir = strdup(d);
        json_decref(j);
        if (!c->dir) c->why = oc_why_of(c->cfg.base, r);
        oc_net_reply_free(r);
        if (!c->dir) return -1;
    }
    c->store = oc_store_new(c->dir);
    if (!c->store) return -1;
    c->why = OC_WHY_OK;
    return 0;
}

static void send_reads(oc_core *c)
{
    oc_store_req rq;
    while (oc_store_take_request(c->store, &rq)) {
        tagged *t = malloc(sizeof *t);
        if (!t) { oc_store_complete(c->store, &rq, 0, NULL); continue; }
        t->kind = OCT_STORE; t->u.rq = rq;
        char url[1024];
        oc_store_req_url(&rq, url, sizeof url);
        if (!oc_net_send(c->net, rq.method, url, NULL, NULL, 0, t)) { oc_store_complete(c->store, &rq, 0, NULL); free(t); }
    }
}

static void or_bits(void *ctx, const oc_store_change *ch) { *(unsigned *)ctx |= ch->what; }

unsigned oc_pump(oc_core *c)
{
    if (!c->store) return 0;
    oc_batch *b;
    while ((b = oc_net_take_batch(c->net))) {
        size_t i; json_t *ev;
        json_array_foreach(b->events, i, ev) oc_store_apply(c->store, ev);
        oc_batch_free(b);
    }
    send_reads(c);
    oc_net_reply *r;
    while ((r = oc_net_take(c->net))) {
        tagged *t = r->tag;
        if (t && t->kind == OCT_STORE) {
            json_t *body = r->err == OC_NET_OK && r->len ? json_loadb(r->body, r->len, 0, NULL) : NULL;
            oc_store_complete(c->store, &t->u.rq, r->err == OC_NET_OK ? r->status : 0, body);
            json_decref(body);
        } else if (t && t->kind == OCT_USER && t->u.p.done) t->u.p.done(t->u.p.ctx, r);
        free(t);
        oc_net_reply_free(r);
    }
    send_reads(c);
    unsigned what = 0;
    uint64_t rev = oc_store_revision(c->store);
    if (rev != c->seen_rev) {
        if (oc_store_changes_since(c->store, c->seen_rev, or_bits, &what)) what = OC_TOUCH_ALL;
        c->seen_rev = rev;
    }
    return what;
}

uint64_t oc_send(oc_core *c, const char *method, const char *path, json_t *json,
                 void (*done)(void *, const oc_net_reply *), void *ctx)
{
    tagged *t = malloc(sizeof *t);
    if (!t) return 0;
    t->kind = OCT_USER; t->u.p.done = done; t->u.p.ctx = ctx;
    uint64_t id = oc_net_send_json(c->net, method, path, json, t);
    if (!id) free(t);
    return id;
}

oc_client *oc_api(oc_core *c) { return &c->client; }
oc_store  *oc_core_store(oc_core *c) { return c->store; }
oc_net    *oc_core_net(oc_core *c) { return c->net; }

void oc_free(oc_core *c)
{
    if (!c) return;
    oc_net_stop(c->net);
    oc_net_reply *r;
    while ((r = oc_net_take(c->net))) { free(r->tag); oc_net_reply_free(r); }
    oc_net_free(c->net);
    oc_store_free(c->store);
    free(c->dir);
    free(c);
}
