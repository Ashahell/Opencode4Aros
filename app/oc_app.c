/* oc_app.c - see oc_app.h. */
#include "oc_app.h"
#include "oc_view.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RQ_CREATE, RQ_PROMPT, RQ_ABORT, RQ_PERMIT, RQ_LIST, RQ_AGENT, RQ_MODEL, RQ_COMMAND, RQ_FORM, RQ_FIND, RQ_DIFF, RQ_REVERT, RQ_DIR, RQ_READ, RQ_INFO, RQ_MCP, RQ_DEFMODEL };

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
    free(a->file_buf);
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

static int enqueue(oc_app *a, int kind, const char *method, const char *path, json_t *body,
                const char *session, const char *text);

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
        a->def_next = 0;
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

static int info_get(oc_app *a, const char *key, const char *path);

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
                                        "agent", "model", "command", "form", "file search", "diff", "revert", "folder", "file", "status", "MCP", "default model" };
    if (p->kind == RQ_DEFMODEL && !ok) a->def_pending = 0;
    if (p->kind == RQ_DEFMODEL && !ok) {
        /* quietly: the picker keeps saying "default model" */
    } else if (p->kind == RQ_INFO) {
        /* each part stands alone: one that fails shows its error in place, without a notice */
        if (p->gen == a->info_gen) {
            json_t *j = ok ? json_loadb(r->body, r->len, 0, NULL) : NULL;
            json_t *d = json_object_get(j, "data");
            if (ok && j) json_object_set(a->info, p->text, d ? d : json_null());
            else json_object_set_new(a->info, p->text, json_string(ok ? "bad answer" : reply_error(r, why, sizeof why)));
            json_decref(j);
            a->extra |= OC_APP_INFO;
        }
    } else if (!ok) {
        char m[240];
        snprintf(m, sizeof m, "%s failed: %s", what[p->kind], reply_error(r, why, sizeof why));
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
        json_t *j = json_loadb(r->body, r->len, 0, NULL);
        json_t *d = json_object_get(j, "data");
        const char *pid = json_string_value(json_object_get(d, "providerID"));
        const char *mid = json_string_value(json_object_get(d, "modelID"));
        if (!mid) mid = json_string_value(json_object_get(d, "id"));
        const char *name = json_string_value(json_object_get(d, "name"));
        if (pid && mid) {
            snprintf(a->def_model, sizeof a->def_model, "%s/%s", pid, mid);
            snprintf(a->def_model_name, sizeof a->def_model_name, "%s", name ? name : mid);
            a->extra |= OC_APP_CATALOG;
        }
        json_decref(j);
    } else if (p->kind == RQ_MCP) {
        info_get(a, "mcp", "/api/mcp");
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
    if (kind == RQ_DIFF) p->gen = a->diff_gen;
    if (kind == RQ_DIR) p->gen = a->dir_gen;
    if (kind == RQ_READ) p->gen = a->file_gen;
    if (kind == RQ_INFO) p->gen = a->info_gen;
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
    if (*a->search) oc_buf_query(&q, &first, "search", a->search);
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

int oc_app_diff_turn(oc_app *a, const char *from)
{
    if (!*a->selected) return -1;
    char path[256];
    session_path(path, sizeof path, a->selected, "/diff");
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, path);
    if (from && *from) oc_buf_query(&q, &first, "from", from);
    oc_buf_query(&q, &first, "context", "3");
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
    int first = 1;
    oc_buf_put(&q, "/api/vcs/diff");
    oc_buf_query(&q, &first, "location[directory]", dir);
    oc_buf_query(&q, &first, "mode", "working");
    oc_buf_query(&q, &first, "context", "3");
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
    json_t *b = json_pack("{s:s,s:b}", "messageID", message, "files", 1);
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
    int first = 1;
    oc_buf_put(&q, path);
    oc_buf_query(&q, &first, "location[directory]", dir);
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

const char *oc_app_default_model(oc_app *a, const char **name)
{
    if (name) *name = a->def_model_name;
    return a->def_model;
}

int oc_app_mcp(oc_app *a, const char *server, int connect)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir || !server || !*server) return -1;
    oc_buf q = { 0 }, e = { 0 };
    int first = 1;
    oc_buf_put_escaped(&e, server);
    oc_buf_put(&q, "/api/experimental/mcp/");
    oc_buf_put(&q, e.p);
    oc_buf_put(&q, connect ? "/connect" : "/disconnect");
    oc_buf_query(&q, &first, "location[directory]", dir);
    int rc = enqueue(a, RQ_MCP, "POST", q.p, NULL, NULL, NULL);
    oc_buf_free(&q);
    oc_buf_free(&e);
    return rc;
}

/* ---------------------------------------------------------------- files */

int oc_app_list_dir(oc_app *a, const char *path)
{
    const char *dir = oc_app_work_directory(a);
    if (!dir) return -1;
    snprintf(a->dir_path, sizeof a->dir_path, "%s", path ? path : "");
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/fs/list");
    oc_buf_query(&q, &first, "location[directory]", dir);
    if (*a->dir_path) oc_buf_query(&q, &first, "path", a->dir_path);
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
    int first = 1;
    oc_buf_put(&q, "/api/fs/read/");
    oc_buf u = { 0 };
    file_url(&u, "", path);                 /* "file:///path": reuse its escaping */
    const char *rel = u.p + strlen("file://");
    while (*rel == '/') rel++;
    oc_buf_put(&q, rel);
    oc_buf_free(&u);
    oc_buf_query(&q, &first, "location[directory]", dir);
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
    json_t *b = json_pack("{s:s}", "agent", agent);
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
