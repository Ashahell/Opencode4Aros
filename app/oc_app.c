/* oc_app.c - see oc_app.h. */
#include "oc_app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RQ_CREATE, RQ_PROMPT, RQ_ABORT, RQ_PERMIT };

typedef struct pending {
    oc_app *a;
    int kind;
    char *text;               /* RQ_CREATE: a prompt to send once the session exists */
    char session[96];
} pending;

struct oc_app {
    oc_core *core;
    char selected[96];
    uint64_t rev;
    unsigned extra;           /* bits raised by replies, returned by the next pump */
    int busy;
    int conn_seen;
    char notice[256];
};

static void note(oc_app *a, const char *fmt, const char *arg)
{
    snprintf(a->notice, sizeof a->notice, fmt, arg ? arg : "");
    a->extra |= OC_APP_NOTICE;
}

oc_app *oc_app_new(const oc_core_cfg *cfg)
{
    oc_app *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->core = oc_init(cfg);
    if (!a->core) { free(a); return NULL; }
    a->conn_seen = -1;
    return a;
}

void oc_app_free(oc_app *a)
{
    if (!a) return;
    oc_free(a->core);   /* stops the task; unanswered requests are dropped with it */
    free(a);
}

int oc_app_connect(oc_app *a) { return oc_connect(a->core); }
oc_core *oc_app_core(oc_app *a) { return a->core; }
const char *oc_app_selected(oc_app *a) { return a->selected; }
const char *oc_app_notice(oc_app *a) { return a->notice; }
int oc_app_busy(oc_app *a) { return a->busy; }

const char *oc_app_connection(oc_app *a)
{
    oc_net_state st;
    oc_net_state_get(oc_core_net(a->core), &st);
    if (st.auth_failed) return "password";
    switch (st.stream) {
    case OC_CONN_CONNECTED: return "connected";
    case OC_CONN_RECONNECTING: return "reconnecting";
    default: return "connecting";
    }
}

typedef struct seen { const char *sel; unsigned bits; } seen;

static void on_change(void *ctx, const oc_store_change *c)
{
    seen *s = ctx;
    if (c->what & OC_TOUCH_SESSION) s->bits |= OC_APP_ROWS;
    int mine = *s->sel && (!*c->session || !strcmp(c->session, s->sel));
    if (mine && (c->what & OC_TOUCH_MESSAGES)) s->bits |= OC_APP_TRANSCRIPT;
    if (mine && (c->what & (OC_TOUCH_SESSION | OC_TOUCH_STATUS))) s->bits |= OC_APP_STATUS;
    if (mine && (c->what & OC_TOUCH_PERMS)) s->bits |= OC_APP_PERMS;
}

unsigned oc_app_pump(oc_app *a)
{
    oc_pump(a->core);
    oc_store *st = oc_core_store(a->core);
    seen s = { a->selected, 0 };
    if (st) {
        uint64_t rev = oc_store_revision(st);
        if (rev != a->rev) {
            if (oc_store_changes_since(st, a->rev, on_change, &s))
                s.bits = OC_APP_ROWS | (*a->selected ? OC_APP_TRANSCRIPT | OC_APP_STATUS | OC_APP_PERMS : 0);
            a->rev = rev;
        }
    }
    oc_net_state ns;
    oc_net_state_get(oc_core_net(a->core), &ns);
    int conn = ns.stream * 2 + !!ns.auth_failed;
    if (conn != a->conn_seen) { a->conn_seen = conn; s.bits |= OC_APP_STATUS; }
    unsigned bits = s.bits | a->extra;
    a->extra = 0;
    return bits;
}

void oc_app_select(oc_app *a, const char *session)
{
    const char *id = session ? session : "";
    if (!strcmp(id, a->selected)) return;
    snprintf(a->selected, sizeof a->selected, "%s", id);
    a->extra |= OC_APP_SELECTED | OC_APP_TRANSCRIPT | OC_APP_STATUS | OC_APP_PERMS;
    oc_store *st = oc_core_store(a->core);
    if (*id && st) {
        if (!oc_store_messages(st, id)) oc_store_sync_messages(st, id);
        oc_store_sync_permissions(st, id);
    }
}

/* ---------------------------------------------------------------- requests */

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text);

static const char *reply_error(const oc_net_reply *r, char *buf, size_t n)
{
    if (r->err == OC_NET_OK) {
        json_t *j = r->len ? json_loadb(r->body, r->len, 0, NULL) : NULL;
        const char *m = json_string_value(json_object_get(j, "message"));
        snprintf(buf, n, "HTTP %ld%s%s", r->status, m ? ": " : "", m ? m : "");
        json_decref(j);
    } else if (r->err == OC_NET_EAUTH) snprintf(buf, n, "wrong password");
    else if (r->err == OC_NET_EMAYBE) snprintf(buf, n, "no answer (it may have arrived): %.150s", r->error);
    else snprintf(buf, n, "%.180s", *r->error ? r->error : "not sent");
    return buf;
}

static void done(void *ctx, const oc_net_reply *r)
{
    pending *p = ctx;
    oc_app *a = p->a;
    a->busy--;
    int ok = r->err == OC_NET_OK && r->status >= 200 && r->status < 300;
    char why[200];
    static const char *const what[] = { "new session", "prompt", "abort", "permission" };
    if (!ok) {
        char m[240];
        snprintf(m, sizeof m, "%s failed: %s", what[p->kind], reply_error(r, why, sizeof why));
        note(a, "%s", m);
    } else if (p->kind == RQ_CREATE) {
        json_t *j = json_loadb(r->body, r->len, 0, NULL);
        json_t *info = json_object_get(j, "data");
        const char *id = json_string_value(json_object_get(info ? info : j, "id"));
        if (id) {
            oc_app_select(a, id);
            if (p->text) {
                json_t *b = json_pack("{s:s}", "text", p->text);
                char path[160];
                oc_buf e = { 0 };
                oc_buf_put_escaped(&e, id);
                snprintf(path, sizeof path, "/api/session/%s/prompt", e.p);
                oc_buf_free(&e);
                enqueue(a, RQ_PROMPT, "POST", path, b, id, NULL);
                json_decref(b);
            }
        } else note(a, "new session: the server sent no id%s", "");
        json_decref(j);
    }
    free(p->text);
    free(p);
}

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text)
{
    pending *p = calloc(1, sizeof *p);
    if (!p) return -1;
    p->a = a; p->kind = kind;
    snprintf(p->session, sizeof p->session, "%s", session ? session : "");
    if (text && !(p->text = strdup(text))) { free(p); return -1; }
    if (!oc_send(a->core, method, path, body, done, p)) { free(p->text); free(p); return -1; }
    a->busy++;
    a->extra |= OC_APP_STATUS;
    return 0;
}

static void session_path(char *buf, size_t n, const char *id, const char *tail)
{
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, id);
    snprintf(buf, n, "/api/session/%s%s", e.p ? e.p : "", tail);
    oc_buf_free(&e);
}

int oc_app_new_session(oc_app *a, const char *title)
{
    json_t *b = title && *title ? json_pack("{s:s}", "title", title) : json_object();
    int rc = enqueue(a, RQ_CREATE, "POST", "/api/session", b, NULL, NULL);
    json_decref(b);
    return rc;
}

int oc_app_prompt(oc_app *a, const char *text)
{
    if (!text || !*text) return -1;
    if (!*a->selected) {
        json_t *b = json_object();
        int rc = enqueue(a, RQ_CREATE, "POST", "/api/session", b, NULL, text);
        json_decref(b);
        return rc;
    }
    char path[256];
    session_path(path, sizeof path, a->selected, "/prompt");
    json_t *b = json_pack("{s:s}", "text", text);
    int rc = enqueue(a, RQ_PROMPT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

int oc_app_abort(oc_app *a)
{
    if (!*a->selected) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/interrupt");
    return enqueue(a, RQ_ABORT, "POST", path, NULL, a->selected, NULL);
}

int oc_app_permit(oc_app *a, const char *request, const char *decision)
{
    if (!*a->selected || !request || !decision) return -1;
    if (strcmp(decision, "once") && strcmp(decision, "always") && strcmp(decision, "reject")) return -1;
    char tail[200], path[320];
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, request);
    snprintf(tail, sizeof tail, "/permission/%s/reply", e.p ? e.p : "");
    oc_buf_free(&e);
    session_path(path, sizeof path, a->selected, tail);
    json_t *b = json_pack("{s:s}", "decision", decision);
    int rc = enqueue(a, RQ_PERMIT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}
