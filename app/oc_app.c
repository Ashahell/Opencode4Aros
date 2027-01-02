/* oc_app.c - see oc_app.h. */
#include "oc_app.h"
#include "oc_view.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RQ_CREATE, RQ_PROMPT, RQ_ABORT, RQ_PERMIT, RQ_LIST, RQ_AGENT, RQ_MODEL, RQ_COMMAND, RQ_FORM, RQ_FIND, RQ_DIFF, RQ_REVERT, RQ_DIR, RQ_READ, RQ_INFO, RQ_MCP, RQ_DEFMODEL,
       RQ_KEY, RQ_PLUGCHECK, RQ_PLUGUPD, RQ_WORKTREE, RQ_PROJECTS, RQ_SERVER };

typedef struct pending {
    oc_app *a;
    int kind;
    char *text;               /* RQ_CREATE: a prompt to send once the session exists */
    char session[96];
    uint64_t gen;
} pending;

struct oc_app {
    oc_core *core;
    char selected[96];
    uint64_t rev;
    unsigned extra;           /* bits raised by replies, returned by the next pump */
    int busy;
    int conn_seen;
    int was_connected;
    char notice[256];
    json_t *listed;           /* id -> Session.Info from GET /api/session */
    uint64_t list_gen;        /* only the newest list answer counts */
    char project[96];
    char agent[64], model[160];   /* for the next new session */
    json_t *found;            /* last file search */
    uint64_t find_gen;
    json_t *picked;           /* path -> true, for @mentions */
    char location[512];       /* "" : the server's default; else an absolute directory */
    char search[128];         /* session title filter */
    json_t *diffs;            /* FileDiff.Info array of the last diff asked for */
    uint64_t diff_gen;
    char dir_path[512];       /* last directory listed, and its entries */
    json_t *entries;
    uint64_t dir_gen;
    char file_path[512];      /* last file read */
    char *file_buf;
    size_t file_len;
    uint64_t file_gen;
    char def_model[160], def_model_name[120];   /* the server's default model */
    int def_pending;
    int64_t def_next;         /* oc_now_ms() of the next ask while the server has none yet */
    json_t *info;             /* "mcp", "provider", ... -> data, or a string when it failed */
    uint64_t info_gen;
    json_t *tabs;             /* session ids, in order */
    json_t *watch;            /* session id -> [running, permissions, pending forms] last seen */
    json_t *alerts;           /* queued {session, kind, title, text} */
    int64_t alert_from;       /* oc_now_ms() before which the first sync is not news */
    json_t *attached;         /* name -> {uri, name}: dropped files for the next prompt */
    char wt_made[512];        /* the last worktree made */
    json_t *projects;         /* directory -> project id, from GET /api/location when the store has none */
    char server_version[32];  /* ServerInfo.version from GET /api/info, "" until known */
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
    a->listed = json_object();
    a->info = json_object();
    a->found = json_array();
    a->picked = json_object();
    a->diffs = json_array();
    a->entries = json_array();
    a->tabs = json_array();
    a->watch = json_object();
    a->alerts = json_array();
    a->attached = json_object();
    return a;
}

void oc_app_free(oc_app *a)
{
    if (!a) return;
    oc_free(a->core);   /* stops the task; unanswered requests are dropped with it */
    json_decref(a->listed);
    json_decref(a->found);
    json_decref(a->picked);
    json_decref(a->diffs);
    json_decref(a->entries);
    json_decref(a->info);
    json_decref(a->tabs);
    json_decref(a->watch);
    json_decref(a->alerts);
    json_decref(a->attached);
    json_decref(a->projects);
    free(a->file_buf);
    free(a);
}

int oc_app_connect(oc_app *a) { return oc_connect(a->core); }
oc_core *oc_app_core(oc_app *a) { return a->core; }
const char *oc_app_selected(oc_app *a) { return a->selected; }
const char *oc_app_notice(oc_app *a) { return a->notice; }
int oc_app_busy(oc_app *a) { return a->busy; }

#ifdef OC_BLOOD
/* The tab state is in Blood under OC_BLOOD (blood/bz.blood + glue_app.c). */
int app_tab_index(const json_t *tabs, const char *id);
void app_open_tab(json_t *tabs, const char *selected, const char *id);
const char *app_tab_next(const json_t *tabs, const char *selected, int dir, char *buf, size_t n);
int app_close_tab(json_t *tabs, const char *selected, const char *session, char *next, size_t n);
const char *app_connection_word(int auth_failed, int stream, char *buf, size_t n);
unsigned app_classify(const json_t *tabs, const char *selected, const char *session, unsigned what, int alerted);
size_t app_pending_forms(const json_t *forms);
int app_watch(const char *perms, size_t len, int has_prev, int prev_run, uint64_t prev_perms, uint64_t prev_forms,
              int quiet, unsigned what, int running, uint64_t pending, int *out_run, uint64_t *out_perms,
              uint64_t *out_forms, char (*alerts)[2][300], int max_alerts);
#endif

const char *oc_app_connection(oc_app *a)
{
    oc_net_state st;
    oc_net_state_get(oc_core_net(a->core), &st);
#ifdef OC_BLOOD
    static char word[16];
    return app_connection_word(st.auth_failed, st.stream, word, sizeof word);
#else
    if (st.auth_failed) return "password";
    switch (st.stream) {
    case OC_CONN_CONNECTED: return "connected";
    case OC_CONN_RECONNECTING: return "reconnecting";
    default: return "connecting";
    }
#endif
}

typedef struct seen { const char *sel; unsigned bits; oc_app *a; } seen;

static int tab_index(const oc_app *a, const char *id)
{
#ifdef OC_BLOOD
    return app_tab_index(a->tabs, id);
#else
    size_t i;
    json_t *v;
    json_array_foreach(a->tabs, i, v) if (!strcmp(json_string_value(v), id)) return (int)i;
    return -1;
#endif
}

static size_t pending_forms(const json_t *forms)
{
#ifdef OC_BLOOD
    return app_pending_forms(forms);
#else
    size_t i, n = 0;
    json_t *f;
    json_array_foreach(forms, i, f) {
        const char *st = json_string_value(json_object_get(json_object_get(f, "state"), "status"));
        if (!st || !*st || !strcmp(st, "pending")) n++;
    }
    return n;
#endif
}

static void alert(oc_app *a, const char *id, const char *kind, const char *text)
{
    oc_store *st = oc_core_store(a->core);
    json_t *s = oc_store_session(st, id);
    if (!s) s = json_object_get(a->listed, id);
    const char *t = json_string_value(json_object_get(s, "title"));
    json_array_append_new(a->alerts, json_pack("{s:s,s:s,s:s,s:s}", "session", id, "kind", kind,
                                               "title", t && *t ? t : "OpenCode", "text", text));
    while (json_array_size(a->alerts) > 16) json_array_remove(a->alerts, 0);
}

/* what is new about one session since we last looked: a run that ended, a permission request
 * or a question more than before */
static void watch_session(oc_app *a, const char *id, unsigned what)
{
    oc_store *st = oc_core_store(a->core);
    json_t *w = json_object_get(a->watch, id);
    int fresh = !w;
    if (fresh) { w = json_pack("[i,i,i]", 0, 0, 0); json_object_set_new(a->watch, id, w); }
    int quiet = fresh && oc_now_ms() < a->alert_from;
    int run = oc_store_running(st, id) != 0;
    json_t *perms = oc_store_permissions(st, id);
    size_t np = json_array_size(perms), nf = pending_forms(oc_store_forms(st, id));
    int was_run = (int)json_integer_value(json_array_get(w, 0));
    size_t was_p = (size_t)json_integer_value(json_array_get(w, 1)), was_f = (size_t)json_integer_value(json_array_get(w, 2));
#ifdef OC_BLOOD
    {
        char *dump = json_dumps(perms, 0);
        char made[4][2][300];
        int nr = dump ? app_watch(dump, strlen(dump), !fresh, was_run, was_p, was_f, quiet, what, run, nf,
                                  &run, &np, &nf, made, 4) : -1;
        free(dump);
        if (nr >= 0) for (int i = 0; i < nr; i++) alert(a, id, made[i][0], made[i][1]);
        else {
            if (!quiet && (what & OC_TOUCH_STATUS) && was_run && !run) alert(a, id, "finished", "Finished its run.");
            if (!quiet && (what & OC_TOUCH_PERMS) && np > was_p) {
                char text[300], buf[260];
                oc_view_permission(json_array_get(perms, np - 1), buf, sizeof buf);
                snprintf(text, sizeof text, "Asks to allow %s", buf);
                alert(a, id, "permission", text);
            }
            if (!quiet && (what & OC_TOUCH_FORMS) && nf > was_f) alert(a, id, "question", "Has a question for you.");
        }
    }
#else
    if (!quiet && (what & OC_TOUCH_STATUS) && was_run && !run) alert(a, id, "finished", "Finished its run.");
    if (!quiet && (what & OC_TOUCH_PERMS) && np > was_p) {
        char text[300], buf[260];
        oc_view_permission(json_array_get(perms, np - 1), buf, sizeof buf);
        snprintf(text, sizeof text, "Asks to allow %s", buf);
        alert(a, id, "permission", text);
    }
    if (!quiet && (what & OC_TOUCH_FORMS) && nf > was_f) alert(a, id, "question", "Has a question for you.");
#endif
    json_array_set_new(w, 0, json_integer(run));
    json_array_set_new(w, 1, json_integer((json_int_t)np));
    json_array_set_new(w, 2, json_integer((json_int_t)nf));
}

static void on_change(void *ctx, const oc_store_change *c)
{
    seen *s = ctx;
    int alerted = 0;
    if (*c->session && (c->what & (OC_TOUCH_STATUS | OC_TOUCH_PERMS | OC_TOUCH_FORMS))) {
        size_t before = json_array_size(s->a->alerts);
        watch_session(s->a, c->session, c->what);
        alerted = json_array_size(s->a->alerts) > before;
    }
#ifdef OC_BLOOD
    s->bits |= app_classify(s->a->tabs, s->sel, c->session, c->what, alerted);
#else
    if (alerted) s->bits |= OC_APP_ALERT;
    if (*c->session && tab_index(s->a, c->session) >= 0 &&
        (c->what & (OC_TOUCH_SESSION | OC_TOUCH_STATUS | OC_TOUCH_PERMS | OC_TOUCH_FORMS))) s->bits |= OC_APP_TABS;
    if (c->what & OC_TOUCH_SESSION) s->bits |= OC_APP_ROWS;
    if (c->what & (OC_TOUCH_LOCATION | OC_TOUCH_PROJECTS)) s->bits |= OC_APP_CATALOG;
    int mine = *s->sel && (!*c->session || !strcmp(c->session, s->sel));
    if (mine && (c->what & (OC_TOUCH_MESSAGES | OC_TOUCH_PENDING))) s->bits |= OC_APP_TRANSCRIPT;
    if (mine && (c->what & (OC_TOUCH_SESSION | OC_TOUCH_STATUS))) s->bits |= OC_APP_STATUS;
    if (mine && (c->what & OC_TOUCH_PERMS)) s->bits |= OC_APP_PERMS;
    if (mine && (c->what & OC_TOUCH_FORMS)) s->bits |= OC_APP_FORMS;
#endif
}

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text);

unsigned oc_app_pump(oc_app *a)
{
    oc_pump(a->core);
    oc_store *st = oc_core_store(a->core);
    seen s = { a->selected, 0, a };
    if (st) {
        uint64_t rev = oc_store_revision(st);
        if (rev != a->rev) {
            if (oc_store_changes_since(st, a->rev, on_change, &s))
                s.bits = OC_APP_ROWS | (*a->selected ? OC_APP_TRANSCRIPT | OC_APP_STATUS | OC_APP_PERMS | OC_APP_FORMS : 0);
            a->rev = rev;
        }
    }
    oc_net_state ns;
    oc_net_state_get(oc_core_net(a->core), &ns);
    int conn = ns.stream * 2 + !!ns.auth_failed;
    if (conn != a->conn_seen) { a->conn_seen = conn; s.bits |= OC_APP_STATUS; }
    if (ns.stream == OC_CONN_CONNECTED && !a->was_connected) {
        /* first connect and every reconnect: the list and the pickers may be stale */
        a->was_connected = 1;
        if (st) {
            oc_store_sync_catalog(st, OC_CAT_AGENT);
            oc_store_sync_catalog(st, OC_CAT_MODEL);
            oc_store_sync_catalog(st, OC_CAT_COMMAND);
            /* events of the shown session may have been lost with the old stream */
            if (*a->selected) {     /* not oc_store_stale: server.connected may not be folded yet */
                oc_store_sync_session(st, a->selected);
                oc_store_sync_messages(st, a->selected);
                oc_store_sync_permissions(st, a->selected);
                oc_store_sync_forms(st, a->selected);
                oc_store_sync_pending(st, a->selected);
            }
        }
        oc_app_relist(a);
        a->def_next = 0;
        a->server_version[0] = 0;
        enqueue(a, RQ_SERVER, "GET", "/api/info", NULL, NULL, NULL);
        if (!a->alert_from) a->alert_from = oc_now_ms() + 5000;   /* the first sync is not news */
    } else if (ns.stream != OC_CONN_CONNECTED) a->was_connected = 0;
    /* a fresh server answers null until its model list has loaded: ask again every 3 s */
    if (ns.stream == OC_CONN_CONNECTED && !*a->def_model && !a->def_pending && oc_now_ms() >= a->def_next) {
        const char *dir = oc_core_directory(a->core);
        oc_buf q = { 0 };
        int first = 1;
        oc_buf_put(&q, "/api/model/default");
        if (dir) oc_buf_query(&q, &first, "location[directory]", dir);
        if (enqueue(a, RQ_DEFMODEL, "GET", q.p, NULL, NULL, NULL) == 0) a->def_pending = 1;
        oc_buf_free(&q);
        a->def_next = oc_now_ms() + 3000;
    }
    unsigned bits = s.bits | a->extra;
    a->extra = 0;
    return bits;
}

static void open_tab(oc_app *a, const char *id)
{
    if (!*id || tab_index(a, id) >= 0) return;
#ifdef OC_BLOOD
    app_open_tab(a->tabs, a->selected, id);
#else
    json_array_append_new(a->tabs, json_string(id));
    /* too many: the oldest tab that is not the selected one goes */
    while (json_array_size(a->tabs) > OC_APP_TABS_MAX) {
        size_t i;
        json_t *v;
        json_array_foreach(a->tabs, i, v)
            if (strcmp(json_string_value(v), id) && strcmp(json_string_value(v), a->selected)) break;
        if (i >= json_array_size(a->tabs)) break;
        json_array_remove(a->tabs, i);
    }
#endif
    a->extra |= OC_APP_TABS;
}

const json_t *oc_app_tabs(oc_app *a) { return a->tabs; }

void oc_app_open_tabs(oc_app *a, const json_t *ids)
{
    size_t i;
    json_t *v;
    json_array_foreach(ids, i, v) if (json_is_string(v)) open_tab(a, json_string_value(v));
}

const char *oc_app_tab_next(oc_app *a, int dir)
{
#ifdef OC_BLOOD
    static char buf[96];
    return app_tab_next(a->tabs, a->selected, dir, buf, sizeof buf);
#else
    int n = (int)json_array_size(a->tabs);
    if (!n) return NULL;
    int i = *a->selected ? tab_index(a, a->selected) : -1;
    if (i < 0) return json_string_value(json_array_get(a->tabs, dir < 0 ? n - 1 : 0));
    return json_string_value(json_array_get(a->tabs, (size_t)((i + (dir < 0 ? n - 1 : 1)) % n)));
#endif
}

void oc_app_close_tab(oc_app *a, const char *session)
{
#ifdef OC_BLOOD
    if (!session) return;
    char next[96] = "";
    int r = app_close_tab(a->tabs, a->selected, session, next, sizeof next);
    if (r == 0) return;
    a->extra |= OC_APP_TABS;
    if (r == 2) return;
    oc_app_select(a, r == -1 ? NULL : next);
#else
    int i = session ? tab_index(a, session) : -1;
    if (i < 0) return;
    int was = !strcmp(session, a->selected);
    json_array_remove(a->tabs, (size_t)i);
    a->extra |= OC_APP_TABS;
    if (!was) return;
    size_t n = json_array_size(a->tabs);
    char next[96] = "";
    if (n) snprintf(next, sizeof next, "%s", json_string_value(json_array_get(a->tabs, (size_t)i < n ? (size_t)i : n - 1)));
    oc_app_select(a, *next ? next : NULL);
#endif
}

json_t *oc_app_take_alert(oc_app *a)
{
    json_t *x = json_array_get(a->alerts, 0);
    if (!x) return NULL;
    json_incref(x);
    json_array_remove(a->alerts, 0);
    return x;
}

void oc_app_select(oc_app *a, const char *session)
{
    const char *id = session ? session : "";
    if (*id) open_tab(a, id);
    if (!strcmp(id, a->selected)) return;
    snprintf(a->selected, sizeof a->selected, "%s", id);
    a->extra |= OC_APP_SELECTED | OC_APP_TRANSCRIPT | OC_APP_STATUS | OC_APP_PERMS | OC_APP_FORMS;
    oc_store *st = oc_core_store(a->core);
    if (*id && st) {
        if (oc_store_stale(st, id)) oc_store_sync_session(st, id);
        if (!oc_store_messages(st, id) || oc_store_stale(st, id)) oc_store_sync_messages(st, id);
        oc_store_sync_permissions(st, id);
        oc_store_sync_forms(st, id);
        oc_store_sync_pending(st, id);
    }
}

/* ---------------------------------------------------------------- requests */

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text);
static json_t *prompt_body(oc_app *a, const char *text);

static int info_get(oc_app *a, const char *key, const char *path);

#ifndef OC_BLOOD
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

static int app_reply_ok(const oc_net_reply *r)
{
    return r->err == OC_NET_OK && r->status >= 200 && r->status < 300;
}

static const char *app_kind_name(int kind, char *buf, size_t n)
{
    static const char *const what[] = { "new session", "prompt", "abort", "permission", "session list",
                                        "agent", "model", "command", "form", "file search", "diff", "revert", "folder", "file", "status", "MCP", "default model",
                                        "key", "plugin check", "plugin update", "worktree", "projects", "server info" };
    snprintf(buf, n, "%s", (unsigned)kind < sizeof(what) / sizeof(*what) ? what[kind] : "request");
    return buf;
}

static const char *app_reply_error(const oc_net_reply *r, char *buf, size_t n)
{
    return reply_error(r, buf, n);
}

static int app_def_model(const char *body, size_t len, char *ref, size_t rn, char *name, size_t nn)
{
    json_t *j = json_loadb(body, len, 0, NULL);
    json_t *d = json_object_get(j, "data");
    const char *pid = json_string_value(json_object_get(d, "providerID"));
    const char *mid = json_string_value(json_object_get(d, "modelID"));
    if (!mid) mid = json_string_value(json_object_get(d, "id"));
    const char *nm = json_string_value(json_object_get(d, "name"));
    int ok = pid && mid;
    if (ok) {
        snprintf(ref, rn, "%s/%s", pid, mid);
        snprintf(name, nn, "%s", nm ? nm : mid);
    }
    json_decref(j);
    return ok;
}

static int app_server_version(const char *body, size_t len, char *buf, size_t n)
{
    json_t *j = json_loadb(body, len, 0, NULL);
    json_t *d = json_object_get(j, "data");
    const char *v = json_string_value(json_object_get(d ? d : j, "version"));
    int ok = v && *v;
    if (ok) snprintf(buf, n, "%s", v);
    json_decref(j);
    return ok;
}

static json_t *app_info_data(const char *body, size_t len)
{
    json_t *j = json_loadb(body, len, 0, NULL);
    if (!j) return NULL;
    if (json_is_array(j)) { json_incref(j); json_decref(j); return j; }
    json_t *d = json_object_get(j, "data");
    if (d) { json_incref(d); json_decref(j); return d; }
    json_decref(j);
    return json_null();
}

static int app_projects_entry(const char *body, size_t len, char *dir, size_t dn, char *pid, size_t pn)
{
    json_t *j = json_loadb(body, len, 0, NULL);
    json_t *d = json_object_get(j, "data");
    if (!d) d = j;
    const char *dstr = json_string_value(json_object_get(d, "directory"));
    const char *pstr = json_string_value(json_object_get(json_object_get(d, "project"), "id"));
    int ok = dstr && pstr;
    if (ok) { snprintf(dir, dn, "%s", dstr); snprintf(pid, pn, "%s", pstr); }
    json_decref(j);
    return ok;
}
static int app_reply_ok(const oc_net_reply *r);
static const char *app_kind_name(int kind, char *buf, size_t n);
static const char *app_reply_error(const oc_net_reply *r, char *buf, size_t n);
static int app_def_model(const char *body, size_t len, char *ref, size_t rn, char *name, size_t nn);
static int app_server_version(const char *body, size_t len, char *buf, size_t n);
static json_t *app_info_data(const char *body, size_t len);
static int app_projects_entry(const char *body, size_t len, char *dir, size_t dn, char *pid, size_t pn);
#endif /* OC_BLOOD */
#ifdef OC_BLOOD
int app_reply_ok(const oc_net_reply *r);
const char *app_kind_name(int kind, char *buf, size_t n);
const char *app_reply_error(const oc_net_reply *r, char *buf, size_t n);
int app_def_model(const char *body, size_t len, char *ref, size_t rn, char *name, size_t nn);
int app_server_version(const char *body, size_t len, char *buf, size_t n);
json_t *app_info_data(const char *body, size_t len);
int app_projects_entry(const char *body, size_t len, char *dir, size_t dn, char *pid, size_t pn);
int app_done_quiet(int kind, int ok);
int app_done_gen(int kind);
#endif
static void done(void *ctx, const oc_net_reply *r)
{
    pending *p = ctx;
    oc_app *a = p->a;
    a->busy--;
    int ok = app_reply_ok(r);
    char why[200];
    if (p->kind == RQ_DEFMODEL && !ok) a->def_pending = 0;
#ifdef OC_BLOOD
    if (app_done_quiet(p->kind, ok)) {
        /* quietly: the picker keeps saying "default model"; an unknown server version is not checked */
    } else if (p->kind == RQ_INFO) {
#else
    if ((p->kind == RQ_DEFMODEL || p->kind == RQ_SERVER) && !ok) {
        /* quietly: the picker keeps saying "default model"; an unknown server version is not checked */
    } else if (p->kind == RQ_INFO) {
#endif
        /* each part stands alone: one that fails shows its error in place, without a notice */
        if (p->gen == a->info_gen) {
            json_t *d = ok ? app_info_data(r->body, r->len) : NULL;
            if (ok && d) json_object_set(a->info, p->text, d);
            else json_object_set_new(a->info, p->text, json_string(ok ? "bad answer" : app_reply_error(r, why, sizeof why)));
            if (ok && d) json_decref(d);
            a->extra |= OC_APP_INFO;
        }
    } else if (!ok) {
        char kindbuf[32], m[240];
        snprintf(m, sizeof m, "%s failed: %s", app_kind_name(p->kind, kindbuf, sizeof kindbuf), app_reply_error(r, why, sizeof why));
        note(a, "%s", m);
    } else if (p->kind == RQ_DIFF || p->kind == RQ_DIR) {
        int diff = p->kind == RQ_DIFF;
        if (p->gen == (diff ? a->diff_gen : a->dir_gen)) {
            json_t *j = json_loadb(r->body, r->len, 0, NULL);
            json_t *d = json_object_get(j, "data");
            json_t **slot = diff ? &a->diffs : &a->entries;
            json_decref(*slot);
            *slot = json_is_array(d) ? json_incref(d) : json_array();
            json_decref(j);
            a->extra |= diff ? OC_APP_DIFF : OC_APP_DIR;
        }
    } else if (p->kind == RQ_READ) {
        if (p->gen == a->file_gen) {
            free(a->file_buf);
            a->file_buf = malloc(r->len + 1);
            a->file_len = a->file_buf ? r->len : 0;
            if (a->file_buf) { memcpy(a->file_buf, r->body, r->len); a->file_buf[r->len] = 0; }
            a->extra |= OC_APP_FILE;
        }
    } else if (p->kind == RQ_REVERT) {
        a->extra |= OC_APP_ROWS | OC_APP_TRANSCRIPT;
    } else if (p->kind == RQ_DEFMODEL) {
        a->def_pending = 0;
        if (app_def_model(r->body, r->len, a->def_model, sizeof a->def_model, a->def_model_name, sizeof a->def_model_name))
            a->extra |= OC_APP_CATALOG;
    } else if (p->kind == RQ_SERVER) {
        if (app_server_version(r->body, r->len, a->server_version, sizeof a->server_version))
            a->extra |= OC_APP_STATUS;
    } else if (p->kind == RQ_MCP) {
        info_get(a, "mcp", "/api/mcp");
    } else if (p->kind == RQ_KEY) {
        info_get(a, "integration", "/api/integration");
        info_get(a, "provider", "/api/provider");
        oc_store *st = oc_core_store(a->core);
        if (st) { oc_store_sync_catalog(st, OC_CAT_MODEL); a->extra |= OC_APP_CATALOG; }
    } else if (p->kind == RQ_PLUGCHECK) {
        json_t *j = json_loadb(r->body, r->len, 0, NULL);
        json_t *d = json_object_get(j, "data");
        if (json_is_array(d)) { json_object_set(a->info, "plugin", d); a->extra |= OC_APP_INFO; }
        json_decref(j);
    } else if (p->kind == RQ_PLUGUPD) {
        info_get(a, "plugin", "/api/plugin");
    } else if (p->kind == RQ_PROJECTS) {
        char dir[512], pid[128];
        int found = app_projects_entry(r->body, r->len, dir, sizeof dir, pid, sizeof pid);
        if (!a->projects) a->projects = json_object();
        if (found) json_object_set_new(a->projects, dir, json_string(pid));
        if (p->text) json_object_set_new(a->projects, p->text, json_string(found ? pid : ""));   /* asked, even if none */
        if (p->gen == a->info_gen) info_get(a, "worktree", NULL);
    } else if (p->kind == RQ_WORKTREE) {
        if (!strcmp(p->session, "create")) {
            json_t *j = json_loadb(r->body, r->len, 0, NULL);
            json_t *d = json_object_get(j, "data");
            const char *dir = json_string_value(json_object_get(d ? d : j, "directory"));
            snprintf(a->wt_made, sizeof a->wt_made, "%s", dir ? dir : "");
            if (dir) note(a, "Worktree made: %s", dir);
            json_decref(j);
        }
        info_get(a, "worktree", NULL);
    } else if (p->kind == RQ_FIND) {
        if (p->gen == a->find_gen) {
            json_t *j = json_loadb(r->body, r->len, 0, NULL);
            json_t *d = json_object_get(j, "data");
            json_decref(a->found);
            a->found = json_is_array(d) ? json_incref(d) : json_array();
            json_decref(j);
            a->extra |= OC_APP_FOUND;
        }
    } else if (p->kind == RQ_LIST) {
        if (p->gen == a->list_gen) {
            json_t *j = json_loadb(r->body, r->len, 0, NULL);
            size_t i;
            json_t *info;
            json_object_clear(a->listed);
            json_array_foreach(json_object_get(j, "data"), i, info) {
                const char *id = json_string_value(json_object_get(info, "id"));
                if (id) json_object_set(a->listed, id, info);
            }
            json_decref(j);
            a->extra |= OC_APP_ROWS;
        }
    } else if (p->kind == RQ_CREATE) {
        json_t *j = json_loadb(r->body, r->len, 0, NULL);
        json_t *info = json_object_get(j, "data");
        const char *id = json_string_value(json_object_get(info ? info : j, "id"));
        if (id) {
            oc_app_select(a, id);
            if (p->text) {
                json_t *b = prompt_body(a, p->text);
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
#ifdef OC_BLOOD
    switch (app_done_gen(kind)) {
    case 0: p->gen = a->list_gen; break;
    case 1: p->gen = a->find_gen; break;
    case 2: p->gen = a->diff_gen; break;
    case 3: p->gen = a->dir_gen; break;
    case 4: p->gen = a->file_gen; break;
    case 5: p->gen = a->info_gen; break;
    default: break;
    }
#else
    if (kind == RQ_LIST) p->gen = a->list_gen;
    if (kind == RQ_FIND) p->gen = a->find_gen;
    if (kind == RQ_DIFF) p->gen = a->diff_gen;
    if (kind == RQ_DIR) p->gen = a->dir_gen;
    if (kind == RQ_READ) p->gen = a->file_gen;
    if (kind == RQ_INFO || kind == RQ_PROJECTS) p->gen = a->info_gen;
#endif
    if (!oc_send(a->core, method, path, body, done, p)) { free(p->text); free(p); return -1; }
    a->busy++;
    a->extra |= OC_APP_STATUS;
    return 0;
}

#ifdef OC_BLOOD
/* The pure request builders are in Blood under OC_BLOOD
 * (blood/by.blood + glue_app.c). The reply decisions are in
 * blood/bb.blood, presented by the same glue file. */
int app_reply_ok(const oc_net_reply *r);
const char *app_kind_name(int kind, char *buf, size_t n);
const char *app_reply_error(const oc_net_reply *r, char *buf, size_t n);
int app_def_model(const char *body, size_t len, char *ref, size_t rn, char *name, size_t nn);
int app_server_version(const char *body, size_t len, char *buf, size_t n);
json_t *app_info_data(const char *body, size_t len);
int app_projects_entry(const char *body, size_t len, char *dir, size_t dn, char *pid, size_t pn);
void session_path(char *buf, size_t n, const char *id, const char *tail);
void file_url(oc_buf *u, const char *dir, const char *rel);
json_t *model_ref(const char *model);
void app_diff_turn_url(oc_buf *q, const char *selected, const char *from);
void app_diff_working_url(oc_buf *q, const char *dir);
void app_info_url(oc_buf *q, const char *path, const char *dir);
void app_location_url(oc_buf *q, const char *dir);
void app_worktree_url(oc_buf *q, const char *proj);
void app_relist_url(oc_buf *q, const char *location, const char *project, const char *search);
void app_mcp_url(oc_buf *q, const char *server, int connect, const char *dir);
void app_list_dir_url(oc_buf *q, const char *dir, const char *path);
void app_read_file_url(oc_buf *q, const char *dir, const char *path);
void app_permit_url(char *path, size_t n, const char *selected, const char *request);
int app_permit_decision_ok(const char *decision);
json_t *app_create_body(const char *title, const char *agent, const char *model, const char *location);
json_t *app_prompt_body(const char *text, const char *dir, const unsigned char *picked, size_t picked_len,
                        const char *attached, size_t attached_len);
json_t *app_revert_body(const char *message);
json_t *app_permit_body(const char *decision);
json_t *app_agent_body(const char *agent);
char *app_last_turn_dup(const char *messages, size_t len);
#else
static void app_diff_turn_url(oc_buf *q, const char *selected, const char *from);
static void app_diff_working_url(oc_buf *q, const char *dir);
static void app_info_url(oc_buf *q, const char *path, const char *dir);
static void app_location_url(oc_buf *q, const char *dir);
static void app_worktree_url(oc_buf *q, const char *proj);
static void app_relist_url(oc_buf *q, const char *location, const char *project, const char *search);
static void app_mcp_url(oc_buf *q, const char *server, int connect, const char *dir);
static void app_list_dir_url(oc_buf *q, const char *dir, const char *path);
static void app_read_file_url(oc_buf *q, const char *dir, const char *path);
static void app_permit_url(char *path, size_t n, const char *selected, const char *request);
static int app_permit_decision_ok(const char *decision);
static void session_path(char *buf, size_t n, const char *id, const char *tail)
{
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, id);
    snprintf(buf, n, "/api/session/%s%s", e.p ? e.p : "", tail);
    oc_buf_free(&e);
}

static json_t *model_ref(const char *model)
{
    const char *slash = strchr(model, '/');
    if (!slash || slash == model || !slash[1]) return NULL;
    json_t *m = json_object();
    json_object_set_new(m, "providerID", json_stringn(model, (size_t)(slash - model)));
    json_object_set_new(m, "id", json_string(slash + 1));
    return m;
}

#endif /* OC_BLOOD */

#ifdef OC_BLOOD
static json_t *create_body(oc_app *a, const char *title)
{
    json_t *b = app_create_body(title, a->agent, a->model, a->location);
    return b ? b : json_object();
}
#else
static json_t *create_body(oc_app *a, const char *title)
{
    json_t *b = json_object();
    if (title && *title) json_object_set_new(b, "title", json_string(title));
    if (*a->agent) json_object_set_new(b, "agent", json_string(a->agent));
    json_t *m = *a->model ? model_ref(a->model) : NULL;
    if (m) json_object_set_new(b, "model", m);
    if (*a->location) json_object_set_new(b, "location", json_pack("{s:s}", "directory", a->location));
    return b;
}
#endif

int oc_app_new_session(oc_app *a, const char *title)
{
    json_t *b = create_body(a, title);
    int rc = enqueue(a, RQ_CREATE, "POST", "/api/session", b, NULL, NULL);
    json_decref(b);
    return rc;
}

/* file:// URL for a path relative to the location; '/' kept, the rest escaped */
#ifndef OC_BLOOD
static void file_url(oc_buf *u, const char *dir, const char *rel)
{
    static const char hex[] = "0123456789ABCDEF";
    oc_buf_put(u, "file://");
    for (int part = 0; part < 2; part++) {
        const char *s = part ? rel : dir;
        if (part && (!u->len || u->p[u->len - 1] != '/')) oc_buf_put(u, "/");
        for (; *s; s++) {
            unsigned char c = (unsigned char)*s;
            char one[4] = { (char)c, 0 };
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                strchr("-_.~/", c)) oc_buf_put(u, one);
            else { one[0] = '%'; one[1] = hex[c >> 4]; one[2] = hex[c & 15]; one[3] = 0; oc_buf_put(u, one); }
        }
    }
}

#endif /* OC_BLOOD */

/* {"text", "files"?}: picked paths still written as "@path" in the text become attachments */
#ifdef OC_BLOOD
static json_t *prompt_body(oc_app *a, const char *text)
{
    const char *dir = oc_app_work_directory(a);
    /* Pack the picked names: u32 count, then u32-LE length-prefixed names. */
    size_t cap = 64, len = 4;
    unsigned char *packed = malloc(cap);
    if (!packed) {
        json_object_clear(a->picked);
        json_object_clear(a->attached);
        return json_pack("{s:s}", "text", text);
    }
    packed[0] = packed[1] = packed[2] = packed[3] = 0;
    size_t count = 0;
    const char *path;
    json_t *v;
    json_object_foreach(a->picked, path, v) {
        size_t n = strlen(path);
        if (len + 4 + n > cap) {
            cap = (len + 4 + n) * 2;
            unsigned char *np = realloc(packed, cap);
            if (!np) {
                free(packed);
                json_object_clear(a->picked);
                json_object_clear(a->attached);
                return json_pack("{s:s}", "text", text);
            }
            packed = np;
        }
        packed[len++] = (unsigned char)n;
        packed[len++] = (unsigned char)(n >> 8);
        packed[len++] = (unsigned char)(n >> 16);
        packed[len++] = (unsigned char)(n >> 24);
        memcpy(packed + len, path, n);
        len += n;
        count++;
    }
    packed[0] = (unsigned char)count;
    packed[1] = (unsigned char)(count >> 8);
    packed[2] = (unsigned char)(count >> 16);
    packed[3] = (unsigned char)(count >> 24);
    char *attached = json_object_size(a->attached) ? json_dumps(a->attached, 0) : NULL;
    json_t *b = app_prompt_body(text, dir, packed, len,
                                attached, attached ? strlen(attached) : 0);
    free(packed);
    free(attached);
    json_object_clear(a->picked);
    json_object_clear(a->attached);
    return b ? b : json_pack("{s:s}", "text", text);
}
#else
static json_t *prompt_body(oc_app *a, const char *text)
{
    json_t *b = json_pack("{s:s}", "text", text);
    const char *dir = oc_app_work_directory(a);
    json_t *files = json_array();
    const char *path;
    json_t *v;
    json_object_foreach(a->picked, path, v) {
        size_t n = strlen(path);
        int named = 0;
        for (const char *p = strchr(text, '@'); p && !named; p = strchr(p + 1, '@'))
            if (!strncmp(p + 1, path, n) && (!p[1 + n] || strchr(" \t\n,.;:)", p[1 + n]))) named = 1;
        if (!named || !dir) continue;
        oc_buf u = { 0 };
        file_url(&u, dir, path);
        json_array_append_new(files, json_pack("{s:s,s:s}", "uri", u.p, "name", path));
        oc_buf_free(&u);
    }
    const char *name;
    json_object_foreach(a->attached, name, v) {
        size_t n = strlen(name);
        int named = 0;
        for (const char *p = strchr(text, '@'); p && !named; p = strchr(p + 1, '@'))
            if (!strncmp(p + 1, name, n) && (!p[1 + n] || strchr(" \t\n,.;:)", p[1 + n]))) named = 1;
        if (named) json_array_append(files, v);
    }
    if (json_array_size(files)) json_object_set(b, "files", files);
    json_decref(files);
    json_object_clear(a->picked);
    json_object_clear(a->attached);
    return b;
}
#endif

int oc_app_prompt(oc_app *a, const char *text)
{
    if (!text || !*text) return -1;
    if (!*a->selected) {
        json_t *b = create_body(a, NULL);
        int rc = enqueue(a, RQ_CREATE, "POST", "/api/session", b, NULL, text);
        json_decref(b);
        return rc;
    }
    char path[256];
    session_path(path, sizeof path, a->selected, "/prompt");
    json_t *b = prompt_body(a, text);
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
    if (!app_permit_decision_ok(decision)) return -1;
    char path[320];
    app_permit_url(path, sizeof path, a->selected, request);
#ifdef OC_BLOOD
    json_t *b = app_permit_body(decision);
    if (!b) b = json_pack("{s:s}", "decision", decision);
#else
    json_t *b = json_pack("{s:s}", "decision", decision);
#endif
    int rc = enqueue(a, RQ_PERMIT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

/* ---------------------------------------------------------------- list, project, choices */

const json_t *oc_app_listed(oc_app *a) { return a->listed; }
const char *oc_app_project(oc_app *a) { return a->project; }

void oc_app_relist(oc_app *a)
{
    oc_buf q = { 0 };
    /* an exact directory is enough; outside git a sub-directory may be its own project */
    app_relist_url(&q, a->location, a->project, a->search);
    a->list_gen++;
    enqueue(a, RQ_LIST, "GET", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
}

void oc_app_set_project(oc_app *a, const char *project)
{
    const char *p = project ? project : "";
    if (!strcmp(p, a->project)) return;
    snprintf(a->project, sizeof a->project, "%s", p);
    a->location[0] = 0;                 /* a location belongs to one project */
    json_object_clear(a->listed);
    a->extra |= OC_APP_ROWS;
    oc_app_relist(a);
}

const char *oc_app_location(oc_app *a) { return a->location; }

void oc_app_set_location(oc_app *a, const char *directory)
{
    const char *d = directory ? directory : "";
    if (!strcmp(d, a->location)) return;
    snprintf(a->location, sizeof a->location, "%s", d);
    json_object_clear(a->listed);
    a->extra |= OC_APP_ROWS;
    oc_app_relist(a);
}

const char *oc_app_work_directory(oc_app *a)
{
    json_t *s = *a->selected ? oc_store_session(oc_core_store(a->core), a->selected) : NULL;
    if (!s) s = *a->selected ? json_object_get(a->listed, a->selected) : NULL;
    const char *d = json_string_value(json_object_get(json_object_get(s, "location"), "directory"));
    if (d && *d) return d;
    if (*a->location) return a->location;
    return oc_core_directory(a->core);
}

void oc_app_set_search(oc_app *a, const char *text)
{
    const char *t = text ? text : "";
    if (!strcmp(t, a->search)) return;
    snprintf(a->search, sizeof a->search, "%s", t);
    json_object_clear(a->listed);
    a->extra |= OC_APP_ROWS;
    oc_app_relist(a);
}
const char *oc_app_search(oc_app *a) { return a->search; }

/* ---------------------------------------------------------------- diffs and revert */

#ifdef OC_BLOOD
const char *oc_app_last_turn(oc_app *a)
{
    json_t *m = *a->selected ? oc_store_messages(oc_core_store(a->core), a->selected) : NULL;
    if (!m) return NULL;
    static char *owned;
    char *text = json_dumps(m, 0);
    if (!text) return NULL;
    char *id = app_last_turn_dup(text, strlen(text));
    free(text);
    free(owned);
    owned = id;
    return owned;
}
#else
const char *oc_app_last_turn(oc_app *a)
{
    json_t *m = *a->selected ? oc_store_messages(oc_core_store(a->core), a->selected) : NULL;
    for (size_t i = json_array_size(m); i-- > 0;) {
        json_t *x = json_array_get(m, i);
        const char *t = json_string_value(json_object_get(x, "type"));
        if (t && !strcmp(t, "user")) return json_string_value(json_object_get(x, "id"));
    }
    return NULL;
}
#endif


#ifndef OC_BLOOD
static void app_diff_turn_url(oc_buf *q, const char *selected, const char *from)
{
    char path[256];
    session_path(path, sizeof path, selected, "/diff");
    int first = 1;
    oc_buf_put(q, path);
    if (from && *from) oc_buf_query(q, &first, "from", from);
    oc_buf_query(q, &first, "context", "3");
}

static void app_diff_working_url(oc_buf *q, const char *dir)
{
    int first = 1;
    oc_buf_put(q, "/api/vcs/diff");
    oc_buf_query(q, &first, "location[directory]", dir);
    oc_buf_query(q, &first, "mode", "working");
    oc_buf_query(q, &first, "context", "3");
}

static void app_info_url(oc_buf *q, const char *path, const char *dir)
{
    int first = 1;
    oc_buf_put(q, path);
    oc_buf_query(q, &first, "location[directory]", dir);
}

static void app_location_url(oc_buf *q, const char *dir)
{
    int first = 1;
    oc_buf_put(q, "/api/location");
    oc_buf_query(q, &first, "location[directory]", dir);
}

static void app_worktree_url(oc_buf *q, const char *proj)
{
    int first = 1;
    oc_buf_put(q, "/api/worktree");
    oc_buf_query(q, &first, "projectID", proj);
}

static void app_relist_url(oc_buf *q, const char *location, const char *project, const char *search)
{
    int first = 1;
    oc_buf_put(q, "/api/session");
    oc_buf_query(q, &first, "limit", "200");
    oc_buf_query(q, &first, "order", "desc");
    oc_buf_query(q, &first, "parentID", "null");
    oc_buf_query(q, &first, "archived", "false");
    if (*location) oc_buf_query(q, &first, "directory", location);
    else if (*project) oc_buf_query(q, &first, "project", project);
    if (*search) oc_buf_query(q, &first, "search", search);
}

static void app_mcp_url(oc_buf *q, const char *server, int connect, const char *dir)
{
    oc_buf e = { 0 };
    int first = 1;
    oc_buf_put_escaped(&e, server);
    oc_buf_put(q, "/api/experimental/mcp/");
    oc_buf_put(q, e.p);
    oc_buf_put(q, connect ? "/connect" : "/disconnect");
    oc_buf_query(q, &first, "location[directory]", dir);
    oc_buf_free(&e);
}

static void app_list_dir_url(oc_buf *q, const char *dir, const char *path)
{
    int first = 1;
    oc_buf_put(q, "/api/fs/list");
    oc_buf_query(q, &first, "location[directory]", dir);
    if (*path) oc_buf_query(q, &first, "path", path);
}

static void app_read_file_url(oc_buf *q, const char *dir, const char *path)
{
    oc_buf u = { 0 };
    int first = 1;
    oc_buf_put(q, "/api/fs/read/");
    file_url(&u, "", path);                 /* "file:///path": reuse its escaping */
    const char *rel = u.p + strlen("file://");
    while (*rel == '/') rel++;
    oc_buf_put(q, rel);
    oc_buf_free(&u);
    oc_buf_query(q, &first, "location[directory]", dir);
}

static void app_permit_url(char *path, size_t n, const char *selected, const char *request)
{
    char tail[200];
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, request);
    snprintf(tail, sizeof tail, "/permission/%s/reply", e.p ? e.p : "");
    oc_buf_free(&e);
    session_path(path, n, selected, tail);
}

static int app_permit_decision_ok(const char *decision)
{
    return !strcmp(decision, "once") || !strcmp(decision, "always") || !strcmp(decision, "reject");
}
#endif /* OC_BLOOD */

int oc_app_diff_turn(oc_app *a, const char *from)
{
    if (!*a->selected) return -1;
    oc_buf q = { 0 };
    app_diff_turn_url(&q, a->selected, from);
    a->diff_gen++;
    int rc = enqueue(a, RQ_DIFF, "GET", q.p, NULL, a->selected, NULL);
    oc_buf_free(&q);
    return rc;
}

int oc_app_diff_working(oc_app *a)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir) return -1;
    oc_buf q = { 0 };
    app_diff_working_url(&q, dir);
    a->diff_gen++;
    int rc = enqueue(a, RQ_DIFF, "GET", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

const json_t *oc_app_diffs(oc_app *a) { return a->diffs; }

const char *oc_app_reverted(oc_app *a)
{
    json_t *s = *a->selected ? oc_store_session(oc_core_store(a->core), a->selected) : NULL;
    const char *m = json_string_value(json_object_get(json_object_get(s, "revert"), "messageID"));
    return m ? m : "";
}

int oc_app_revert(oc_app *a, const char *message)
{
    if (!*a->selected || !message || !*message) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/revert/stage");
#ifdef OC_BLOOD
    json_t *b = app_revert_body(message);
    if (!b) b = json_pack("{s:s,s:b}", "messageID", message, "files", 1);
#else
    json_t *b = json_pack("{s:s,s:b}", "messageID", message, "files", 1);
#endif
    int rc = enqueue(a, RQ_REVERT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

int oc_app_unrevert(oc_app *a)
{
    if (!*a->selected) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/revert");
    return enqueue(a, RQ_REVERT, "DELETE", path, NULL, a->selected, NULL);
}

int oc_app_revert_commit(oc_app *a)
{
    if (!*a->selected) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/revert/commit");
    return enqueue(a, RQ_REVERT, "POST", path, NULL, a->selected, NULL);
}

/* ---------------------------------------------------------------- status */

static int info_get(oc_app *a, const char *key, const char *path)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir) return -1;
    oc_buf q = { 0 };
    if (!path) {                         /* worktrees: by project, not by location */
        const char *proj = oc_app_work_project(a);
        if (!*proj && !json_object_get(a->projects, dir)) {
            /* a folder the store has not seen a project for yet: the server's location names it */
            app_location_url(&q, dir);
            int rc = enqueue(a, RQ_PROJECTS, "GET", q.p, NULL, NULL, dir);
            oc_buf_free(&q);
            return rc;
        }
        if (!*proj) {
            json_object_set_new(a->info, key, json_string("no project for this folder"));
            a->extra |= OC_APP_INFO;
            return 0;
        }
        app_worktree_url(&q, proj);
        int rc = enqueue(a, RQ_INFO, "GET", q.p, NULL, NULL, key);
        oc_buf_free(&q);
        return rc;
    }
    app_info_url(&q, path, dir);
    int rc = enqueue(a, RQ_INFO, "GET", q.p, NULL, NULL, key);
    oc_buf_free(&q);
    return rc;
}

int oc_app_info_refresh(oc_app *a)
{
    static const char *const parts[][2] = {
        { "mcp", "/api/mcp" }, { "provider", "/api/provider" }, { "plugin", "/api/plugin" },
        { "usage", "/api/experimental/usage/limits" }, { "vcs", "/api/vcs" },
        { "vcs_status", "/api/vcs/status" }, { "branches", "/api/vcs/branch" },
        { "integration", "/api/integration" }, { "worktree", NULL },
    };
    if (!oc_app_work_directory(a)) return -1;
    a->info_gen++;
    json_object_clear(a->info);
    int rc = 0;
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++)
        if (info_get(a, parts[i][0], parts[i][1])) rc = -1;
    return rc;
}

const json_t *oc_app_info(oc_app *a) { return a->info; }

const char *oc_app_server_version(oc_app *a) { return a->server_version; }

const char *oc_app_default_model(oc_app *a, const char **name)
{
    if (name) *name = a->def_model_name;
    return a->def_model;
}

int oc_app_mcp(oc_app *a, const char *server, int connect)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir || !server || !*server) return -1;
    oc_buf q = { 0 };
    app_mcp_url(&q, server, connect, dir);
    int rc = enqueue(a, RQ_MCP, "POST", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

/* ---------------------------------------------------------------- files */

int oc_app_list_dir(oc_app *a, const char *path)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir) return -1;
    snprintf(a->dir_path, sizeof a->dir_path, "%s", path ? path : "");
    oc_buf q = { 0 };
    app_list_dir_url(&q, dir, a->dir_path);
    a->dir_gen++;
    int rc = enqueue(a, RQ_DIR, "GET", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

const char   *oc_app_dir_path(oc_app *a) { return a->dir_path; }
const json_t *oc_app_entries(oc_app *a) { return a->entries; }

int oc_app_read_file(oc_app *a, const char *path)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir || !path || !*path) return -1;
    snprintf(a->file_path, sizeof a->file_path, "%s", path);
    oc_buf q = { 0 };
    app_read_file_url(&q, dir, path);
    a->file_gen++;
    int rc = enqueue(a, RQ_READ, "GET", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

const char *oc_app_file(oc_app *a, const char **path, size_t *len)
{
    if (path) *path = a->file_path;
    if (len) *len = a->file_len;
    return a->file_buf;
}

int oc_app_set_agent(oc_app *a, const char *agent)
{
    if (!agent || !*agent) return -1;
    snprintf(a->agent, sizeof a->agent, "%s", agent);       /* kept for the next new session */
    if (!*a->selected) return 0;
    char path[256];
    session_path(path, sizeof path, a->selected, "/agent");
#ifdef OC_BLOOD
    json_t *b = app_agent_body(agent);
    if (!b) b = json_pack("{s:s}", "agent", agent);
#else
    json_t *b = json_pack("{s:s}", "agent", agent);
#endif
    int rc = enqueue(a, RQ_AGENT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

const char *oc_app_chosen_agent(oc_app *a) { return a->agent; }
const char *oc_app_chosen_model(oc_app *a) { return a->model; }

int oc_app_set_model(oc_app *a, const char *model)
{
    json_t *m = model ? model_ref(model) : NULL;
    if (!m) return -1;
    snprintf(a->model, sizeof a->model, "%s", model);       /* kept for the next new session */
    if (!*a->selected) { json_decref(m); return 0; }
    char path[256];
    session_path(path, sizeof path, a->selected, "/model");
    json_t *b = json_object();
    json_object_set_new(b, "model", m);
    int rc = enqueue(a, RQ_MODEL, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

int oc_app_command(oc_app *a, const char *name, const char *args)
{
    if (!*a->selected || !name || !*name) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/command");
    json_t *b = json_pack("{s:s,s:s}", "name", name, "text", args ? args : "");
    int rc = enqueue(a, RQ_COMMAND, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

int oc_app_submit(oc_app *a, const char *text)
{
    char name[64];
    const char *args = NULL;
    oc_store *st = oc_core_store(a->core);
    if (*a->selected && st && oc_view_parse_command(st, text, name, sizeof name, &args)) return oc_app_command(a, name, args);
    return oc_app_prompt(a, text);
}

/* ---------------------------------------------------------------- forms, files */

int oc_app_form_reply(oc_app *a, const char *form, json_t *reply)
{
    if (!*a->selected || !form || !reply) return -1;
    char tail[200], path[320];
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, form);
    snprintf(tail, sizeof tail, "/form/%s/reply", e.p ? e.p : "");
    oc_buf_free(&e);
    session_path(path, sizeof path, a->selected, tail);
    return enqueue(a, RQ_FORM, "POST", path, reply, a->selected, NULL);
}

int oc_app_form_cancel(oc_app *a, const char *form)
{
    if (!*a->selected || !form) return -1;
    char tail[200], path[320];
    oc_buf e = { 0 };
    oc_buf_put_escaped(&e, form);
    snprintf(tail, sizeof tail, "/form/%s", e.p ? e.p : "");
    oc_buf_free(&e);
    session_path(path, sizeof path, a->selected, tail);
    return enqueue(a, RQ_FORM, "DELETE", path, NULL, a->selected, NULL);
}

int oc_app_find(oc_app *a, const char *query)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir || !query) return -1;
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/fs/find");
    oc_buf_query(&q, &first, "location[directory]", dir);
    oc_buf_query(&q, &first, "query", query);
    oc_buf_query(&q, &first, "type", "file");
    oc_buf_query(&q, &first, "limit", "30");
    a->find_gen++;
    int rc = enqueue(a, RQ_FIND, "GET", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

const json_t *oc_app_found(oc_app *a) { return a->found; }

void oc_app_pick_file(oc_app *a, const char *path)
{
    if (path && *path) json_object_set_new(a->picked, path, json_true());
}

/* ---------------------------------------------------------------- dropped files */

static void base64(oc_buf *o, const unsigned char *d, size_t n)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char q[5] = { 0 };
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)d[i] << 16 | (i + 1 < n ? (unsigned)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        q[0] = t[v >> 18 & 63]; q[1] = t[v >> 12 & 63];
        q[2] = i + 1 < n ? t[v >> 6 & 63] : '=';
        q[3] = i + 2 < n ? t[v & 63] : '=';
        oc_buf_putn(o, q, 4);
    }
}

const char *oc_app_mime(const char *name, const void *data, size_t len)
{
    static const char *const ext[][2] = {
        { ".png", "image/png" }, { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".gif", "image/gif" },
        { ".webp", "image/webp" }, { ".pdf", "application/pdf" }, { ".json", "application/json" },
        { ".md", "text/markdown" }, { ".html", "text/html" }, { ".c", "text/x-c" }, { ".h", "text/x-c" },
    };
    size_t nl = strlen(name);
    for (size_t i = 0; i < sizeof ext / sizeof ext[0]; i++) {
        size_t el = strlen(ext[i][0]);
        if (nl > el) {
            const char *e = name + nl - el;
            size_t k = 0;
            while (k < el && (e[k] | 32) == ext[i][0][k]) k++;
            if (k == el) return ext[i][1];
        }
    }
    return memchr(data, 0, len < 8192 ? len : 8192) ? "application/octet-stream" : "text/plain";
}

int oc_app_attach(oc_app *a, const char *name, const char *mime, const void *data, size_t len)
{
    if (!name || !*name || !data || !len || len > (size_t)OC_APP_ATTACH_MAX) return -1;
    if (!mime) mime = oc_app_mime(name, data, len);
    oc_buf u = { 0 };
    oc_buf_put(&u, "data:");
    oc_buf_put(&u, mime);
    oc_buf_put(&u, ";base64,");
    base64(&u, data, len);
    json_t *v = u.p ? json_pack("{s:s,s:s}", "uri", u.p, "name", name) : NULL;
    oc_buf_free(&u);
    if (!v) return -1;
    json_object_set_new(a->attached, name, v);
    return 0;
}

/* ---------------------------------------------------------------- keys, plugins, worktrees */

static int located(oc_app *a, int kind, const char *method, const char *head, const char *id, const char *tail,
                   json_t *body, const char *tag)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir) return -1;
    oc_buf q = { 0 }, e = { 0 };
    int first = 1;
    oc_buf_put(&q, head);
    if (id) { oc_buf_put_escaped(&e, id); oc_buf_put(&q, e.p); }
    if (tail) oc_buf_put(&q, tail);
    oc_buf_query(&q, &first, "location[directory]", dir);
    int rc = enqueue(a, kind, method, q.p, body, tag, NULL);
    oc_buf_free(&q);
    oc_buf_free(&e);
    return rc;
}

int oc_app_set_key(oc_app *a, const char *integration, const char *key, const char *label)
{
    if (!integration || !*integration || !key || !*key) return -1;
    json_t *b = json_pack("{s:s}", "key", key);
    if (label && *label) json_object_set_new(b, "label", json_string(label));
    int rc = located(a, RQ_KEY, "POST", "/api/integration/", integration, "/connect/key", b, NULL);
    json_decref(b);
    return rc;
}

int oc_app_remove_key(oc_app *a, const char *credential)
{
    if (!credential || !*credential) return -1;
    oc_buf q = { 0 };
    oc_buf_put(&q, "/api/credential/");
    oc_buf_put_escaped(&q, credential);
    int rc = enqueue(a, RQ_KEY, "DELETE", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    return rc;
}

int oc_app_plugin_check(oc_app *a)
{
    json_t *b = json_object();
    int rc = located(a, RQ_PLUGCHECK, "POST", "/api/plugin/check", NULL, NULL, b, NULL);
    json_decref(b);
    return rc;
}

int oc_app_plugin_update(oc_app *a, const char *const *targets, int n)
{
    if (n <= 0) return -1;
    json_t *t = json_array();
    for (int i = 0; i < n; i++) if (targets[i] && *targets[i]) json_array_append_new(t, json_string(targets[i]));
    if (!json_array_size(t)) { json_decref(t); return -1; }
    json_t *b = json_pack("{s:o}", "targets", t);
    int rc = located(a, RQ_PLUGUPD, "POST", "/api/plugin/update", NULL, NULL, b, NULL);
    json_decref(b);
    return rc;
}

const char *oc_app_work_project(oc_app *a)
{
    oc_store *st = oc_core_store(a->core);
    json_t *s = *a->selected ? oc_store_session(st, a->selected) : NULL;
    if (!s && *a->selected) s = json_object_get(a->listed, a->selected);
    const char *p = json_string_value(json_object_get(s, "projectID"));
    if (p && *p) return p;
    if (*a->project) return a->project;
    /* the project whose directory holds the work directory, the deepest one */
    const char *dir = oc_app_work_directory(a), *best = "", *id;
    size_t bl = 0;
    json_t *pj;
    json_object_foreach(st ? oc_store_projects(st) : NULL, id, pj) {
        const char *root = oc_view_project_dir(st, id);
        size_t rl = root ? strlen(root) : 0;
        if (dir && rl > bl && !strncmp(dir, root, rl) && (dir[rl] == 0 || dir[rl] == '/')) { best = id; bl = rl; }
    }
    if (!*best && dir) {
        const char *pid = json_string_value(json_object_get(a->projects, dir));
        if (pid) best = pid;
    }
    return best;
}

int oc_app_worktree_create(oc_app *a, const char *name, const char *branch)
{
    const char *proj = oc_app_work_project(a);
    if (!*proj) return -1;
    json_t *b = json_pack("{s:s}", "projectID", proj);
    if (name && *name) json_object_set_new(b, "name", json_string(name));
    if (branch && *branch) json_object_set_new(b, "branch", json_string(branch));
    a->wt_made[0] = 0;
    int rc = enqueue(a, RQ_WORKTREE, "POST", "/api/worktree", b, "create", NULL);
    json_decref(b);
    return rc;
}

int oc_app_worktree_remove(oc_app *a, const char *directory)
{
    const char *proj = oc_app_work_project(a);
    if (!*proj || !directory || !*directory) return -1;
    json_t *b = json_pack("{s:s,s:s,s:b}", "projectID", proj, "directory", directory, "force", 0);
    int rc = enqueue(a, RQ_WORKTREE, "DELETE", "/api/worktree", b, "remove", NULL);
    json_decref(b);
    return rc;
}

const char *oc_app_worktree_made(oc_app *a) { return a->wt_made; }
