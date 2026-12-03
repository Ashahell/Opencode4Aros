/* oc_app.c - see oc_app.h. */
#include "oc_app.h"
#include "oc_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RQ_CREATE, RQ_PROMPT, RQ_ABORT, RQ_PERMIT, RQ_LIST, RQ_AGENT, RQ_MODEL, RQ_COMMAND, RQ_FORM, RQ_FIND, RQ_PAIR };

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
    char base[256];           /* the server URL, for pairing links */
    char pair_link[512];
    double pair_expires;      /* seconds the link lives, from the server */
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
    a->found = json_array();
    a->picked = json_object();
    snprintf(a->base, sizeof a->base, "%s", cfg && cfg->base ? cfg->base : "");
    size_t bl = strlen(a->base);
    while (bl && a->base[bl - 1] == '/') a->base[--bl] = 0;
    return a;
}

void oc_app_free(oc_app *a)
{
    if (!a) return;
    oc_free(a->core);   /* stops the task; unanswered requests are dropped with it */
    json_decref(a->listed);
    json_decref(a->found);
    json_decref(a->picked);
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
    if (c->what & (OC_TOUCH_LOCATION | OC_TOUCH_PROJECTS)) s->bits |= OC_APP_CATALOG;
    int mine = *s->sel && (!*c->session || !strcmp(c->session, s->sel));
    if (mine && (c->what & (OC_TOUCH_MESSAGES | OC_TOUCH_PENDING))) s->bits |= OC_APP_TRANSCRIPT;
    if (mine && (c->what & (OC_TOUCH_SESSION | OC_TOUCH_STATUS))) s->bits |= OC_APP_STATUS;
    if (mine && (c->what & OC_TOUCH_PERMS)) s->bits |= OC_APP_PERMS;
    if (mine && (c->what & OC_TOUCH_FORMS)) s->bits |= OC_APP_FORMS;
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
        }
        oc_app_relist(a);
    } else if (ns.stream != OC_CONN_CONNECTED) a->was_connected = 0;
    unsigned bits = s.bits | a->extra;
    a->extra = 0;
    return bits;
}

void oc_app_select(oc_app *a, const char *session)
{
    const char *id = session ? session : "";
    if (!strcmp(id, a->selected)) return;
    snprintf(a->selected, sizeof a->selected, "%s", id);
    a->extra |= OC_APP_SELECTED | OC_APP_TRANSCRIPT | OC_APP_STATUS | OC_APP_PERMS | OC_APP_FORMS;
    oc_store *st = oc_core_store(a->core);
    if (*id && st) {
        if (!oc_store_messages(st, id)) oc_store_sync_messages(st, id);
        oc_store_sync_permissions(st, id);
        oc_store_sync_forms(st, id);
        oc_store_sync_pending(st, id);
    }
}

/* ---------------------------------------------------------------- requests */

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text);
static json_t *prompt_body(oc_app *a, const char *text);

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
    static const char *const what[] = { "new session", "prompt", "abort", "permission", "session list",
                                        "agent", "model", "command", "form", "file search", "pairing" };
    if (!ok) {
        char m[240];
        snprintf(m, sizeof m, "%s failed: %s", what[p->kind], reply_error(r, why, sizeof why));
        note(a, "%s", m);
    } else if (p->kind == RQ_PAIR) {
        json_t *j = json_loadb(r->body, r->len, 0, NULL);
        const char *code = json_string_value(json_object_get(j, "code"));
        if (code && *code) {
            oc_buf e = { 0 };
            oc_buf_put_escaped(&e, code);
            snprintf(a->pair_link, sizeof a->pair_link, "%s/auth/connect/%s", a->base, e.p);
            oc_buf_free(&e);
            a->pair_expires = json_number_value(json_object_get(j, "expires_in"));
            a->extra |= OC_APP_PAIRED;
        } else note(a, "pairing: the server sent no code%s", "");
        json_decref(j);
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
    if (kind == RQ_LIST) p->gen = a->list_gen;
    if (kind == RQ_FIND) p->gen = a->find_gen;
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

static json_t *model_ref(const char *model)
{
    const char *slash = strchr(model, '/');
    if (!slash || slash == model || !slash[1]) return NULL;
    json_t *m = json_object();
    json_object_set_new(m, "providerID", json_stringn(model, (size_t)(slash - model)));
    json_object_set_new(m, "id", json_string(slash + 1));
    return m;
}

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

int oc_app_new_session(oc_app *a, const char *title)
{
    json_t *b = create_body(a, title);
    int rc = enqueue(a, RQ_CREATE, "POST", "/api/session", b, NULL, NULL);
    json_decref(b);
    return rc;
}

/* file:// URL for a path relative to the location; '/' kept, the rest escaped */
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

/* {"text", "files"?}: picked paths still written as "@path" in the text become attachments */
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
    if (json_array_size(files)) json_object_set(b, "files", files);
    json_decref(files);
    json_object_clear(a->picked);
    return b;
}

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

/* ---------------------------------------------------------------- list, project, choices */

const json_t *oc_app_listed(oc_app *a) { return a->listed; }
const char *oc_app_project(oc_app *a) { return a->project; }

void oc_app_relist(oc_app *a)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/session");
    oc_buf_query(&q, &first, "limit", "200");
    oc_buf_query(&q, &first, "order", "desc");
    oc_buf_query(&q, &first, "parentID", "null");
    oc_buf_query(&q, &first, "archived", "false");
    /* an exact directory is enough; outside git a sub-directory may be its own project */
    if (*a->location) oc_buf_query(&q, &first, "directory", a->location);
    else if (*a->project) oc_buf_query(&q, &first, "project", a->project);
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

int oc_app_pair(oc_app *a)
{
    a->pair_link[0] = 0;
    return enqueue(a, RQ_PAIR, "POST", "/api/pair", NULL, NULL, NULL);
}

const char *oc_app_pair_link(oc_app *a, double *expires_in)
{
    if (expires_in) *expires_in = a->pair_expires;
    return a->pair_link;
}

int oc_app_set_agent(oc_app *a, const char *agent)
{
    if (!agent || !*agent) return -1;
    if (!*a->selected) { snprintf(a->agent, sizeof a->agent, "%s", agent); return 0; }
    char path[256];
    session_path(path, sizeof path, a->selected, "/agent");
    json_t *b = json_pack("{s:s}", "agent", agent);
    int rc = enqueue(a, RQ_AGENT, "POST", path, b, a->selected, NULL);
    json_decref(b);
    return rc;
}

int oc_app_set_model(oc_app *a, const char *model)
{
    json_t *m = model ? model_ref(model) : NULL;
    if (!m) return -1;
    if (!*a->selected) { snprintf(a->model, sizeof a->model, "%s", model); json_decref(m); return 0; }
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
