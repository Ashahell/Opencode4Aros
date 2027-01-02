/* oc_store.c - client data store (see oc_store.h). Ported from upstream cli-rs
 * crates/store (state.rs, core.rs, sessions.rs, messages.rs, inbox.rs, location.rs).
 * Not ported yet: several locations at once, optimistic creation and prompt admission,
 * older-page loading, jobs, tool-file-data dropping. */
#include "oc_store.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifndef OC_BLOOD  /* under -DOC_BLOOD, blood/glue_store.c provides the whole interface */

const char *const oc_catalog_names[OC_CAT_COUNT] = {
    "info", "vcs", "usageLimits", "agent", "command", "config", "integration", "mcpServer",
    "mcpResource", "model", "provider", "reference", "skill", "shell", "websearch",
};
static const char *const cat_path[OC_CAT_COUNT] = {
    "/api/location", "/api/vcs", "/api/experimental/usage/limits", "/api/agent", "/api/command",
    "/api/config", "/api/integration", "/api/mcp", "/api/mcp/resource", "/api/model", "/api/provider",
    "/api/reference", "/api/skill", "/api/shell", "/api/websearch/provider",
};

#define MESSAGE_PAGE 20
#define REPLAY_LIMIT 256

typedef struct sess {
    char *id;
    json_t *info;         /* SessionInfo or NULL */
    json_t *transcript;   /* array of SessionMessageInfo, NULL until read or written */
    json_t *pending;      /* array of SessionInboxInfo, NULL until read or written */
    json_t *perms;        /* array of PermissionRequest, NULL until read or written */
    json_t *forms;        /* array of FormInfo, NULL until read or written */
    json_t *replay;       /* events that overtook the head read in flight */
    int more, running, missing;
    int stale;            /* a reconnect came since the last head read: events may be missing */
    int info_reads, head_reads;  /* reads in flight */
    uint64_t head_token;
    char *rename;         /* a title that overtook an info read */
    json_t *ix;           /* transcript index: message id -> position, for ix_of at size ix_n */
    json_t *ix_of; size_t ix_n;
    size_t lw;            /* the first lw messages of ix_of have no live tool (has_live_tool) */
} sess;

struct oc_store {
    char *dir;
    sess *ss; int ns, cap;
    json_t *index;        /* id -> integer position in ss */
    json_t *infos;        /* id -> SessionInfo, in arrival order */
    json_t *projects;     /* id -> Project, NULL until read */
    json_t *cat[OC_CAT_COUNT];
    int cat_reads[OC_CAT_COUNT];
    json_t *global_forms;
    int connected, replaying;
    oc_store_req *q; int nq, qcap; uint64_t token;
    uint64_t rev;
    oc_store_change log[OC_STORE_LOG];
    int log_n, log_head;
    /* a run of deltas appends to one string; it is kept here and written back once */
    struct { json_t *obj; char *key; char *buf; size_t len, cap; } hot;
    /* text and reasoning parts counted in one content array (held), up to its first n parts:
       parts are only ever appended, so the count grows with the array */
    struct { json_t *arr; size_t n, text, reasoning; } pc;
};

/* ------------------------------------------------------------------ helpers */
static char *xstrdup(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }
static const char *jstr(json_t *o, const char *k) { return json_string_value(json_object_get(o, k)); }
static json_t *jget(json_t *o, const char *k) { return json_object_get(o, k); }
static void jset(json_t *o, const char *k, json_t *v) { if (v) json_object_set(o, k, v); }

static void flush_hot(oc_store *s)
{
    if (!s->hot.obj) return;
    json_object_set_new(s->hot.obj, s->hot.key, json_stringn(s->hot.buf ? s->hot.buf : "", s->hot.len));
    json_decref(s->hot.obj);
    free(s->hot.key);
    s->hot.obj = NULL; s->hot.key = NULL; s->hot.len = 0;
}

/* Appends `text` to the string obj[key], through the hot buffer. */
static void append_string(oc_store *s, json_t *obj, const char *key, const char *text)
{
    if (!text || !*text) return;
    if (s->hot.obj != obj || strcmp(s->hot.key, key)) {
        flush_hot(s);
        const char *cur = jstr(obj, key);
        size_t n = cur ? strlen(cur) : 0;
        s->hot.obj = json_incref(obj);
        s->hot.key = xstrdup(key);
        if (s->hot.cap < n + 1) { s->hot.cap = n + 64; s->hot.buf = realloc(s->hot.buf, s->hot.cap); }
        if (n) memcpy(s->hot.buf, cur, n);
        s->hot.len = n;
    }
    size_t add = strlen(text);
    if (s->hot.len + add + 1 > s->hot.cap) {
        size_t c = s->hot.cap * 2; if (c < s->hot.len + add + 1) c = s->hot.len + add + 64;
        s->hot.buf = realloc(s->hot.buf, c); s->hot.cap = c;
    }
    memcpy(s->hot.buf + s->hot.len, text, add);
    s->hot.len += add;
}

static void touch(oc_store *s, unsigned what, const char *session)
{
    s->rev++;
    int last = (s->log_head + s->log_n - 1) % OC_STORE_LOG;
    if (s->log_n && s->log[last].rev == s->rev - 1 && s->log[last].what == what &&
        !strcmp(s->log[last].session, session ? session : "")) {
        s->log[last].rev = s->rev;              /* adjacent same change: one entry */
        return;
    }
    int at;
    if (s->log_n < OC_STORE_LOG) at = (s->log_head + s->log_n++) % OC_STORE_LOG;
    else { at = s->log_head; s->log_head = (s->log_head + 1) % OC_STORE_LOG; }
    s->log[at].rev = s->rev;
    s->log[at].what = what;
    snprintf(s->log[at].session, sizeof s->log[at].session, "%s", session ? session : "");
}

static sess *find(oc_store *s, const char *id)
{
    json_t *i = json_object_get(s->index, id);
    return i ? &s->ss[json_integer_value(i)] : NULL;
}

static sess *entry(oc_store *s, const char *id)
{
    sess *r = find(s, id);
    if (r) return r;
    if (s->ns == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 16;
        s->ss = realloc(s->ss, s->cap * sizeof *s->ss);
    }
    r = &s->ss[s->ns];
    memset(r, 0, sizeof *r);
    r->id = xstrdup(id);
    json_object_set_new(s->index, id, json_integer(s->ns++));
    return r;
}

/* "evt_9010" -> "msg_9010" (messages.rs from_event) */
static json_t *from_event(json_t *event)
{
    const char *id = jstr(event, "id");
    if (!id) return json_string("msg_");
    const char *u = strchr(id, '_');
    char buf[128];
    snprintf(buf, sizeof buf, "msg_%s", u ? u + 1 : id);
    return json_string(buf);
}

/* Forgets the transcript index (see tfind). */
static void ix_drop(sess *r)
{
    json_decref(r->ix);
    r->ix = NULL; r->ix_of = NULL; r->ix_n = 0; r->lw = 0;
}

/* Ids are unique in each list; search from the end, where events land (the newest message
 * of a long transcript is found at once). */
static int find_id(json_t *arr, const char *id)
{
    if (!id) return -1;             /* a malformed event: an item without an id */
    for (size_t i = json_array_size(arr); i-- > 0;) {
        const char *x = jstr(json_array_get(arr, i), "id");
        if (x && !strcmp(x, id)) return (int)i;
    }
    return -1;
}

/* ------------------------------------------------------------------ requests */
static oc_store_req *queue(oc_store *s, int kind, const char *session)
{
    if (s->replaying) return NULL;
    if (s->nq == s->qcap) {
        s->qcap = s->qcap ? s->qcap * 2 : 16;
        s->q = realloc(s->q, s->qcap * sizeof *s->q);
    }
    oc_store_req *r = &s->q[s->nq++];
    memset(r, 0, sizeof *r);
    r->kind = kind;
    r->method = "GET";
    r->token = ++s->token;
    if (session) snprintf(r->session, sizeof r->session, "%s", session);
    return r;
}

static void query(oc_store_req *r, const char *k, const char *v)
{
    if (r->nq >= OC_STORE_QUERY) return;
    int i = r->nq++;
    while (i > 0 && strcmp(r->qk[i - 1], k) > 0) {         /* sorted by key */
        r->qk[i] = r->qk[i - 1];
        memcpy(r->qv[i], r->qv[i - 1], sizeof r->qv[i]);
        i--;
    }
    r->qk[i] = k;
    snprintf(r->qv[i], sizeof r->qv[i], "%s", v);
}

static void read_session(oc_store *s, const char *id)
{
    oc_store_req *r = queue(s, OC_READ_SESSION, id);
    if (!r) return;
    snprintf(r->path, sizeof r->path, "/api/session/%s", id);
    entry(s, id)->info_reads++;
}

static void read_head(oc_store *s, const char *id)
{
    oc_store_req *r = queue(s, OC_READ_MESSAGES, id);
    if (!r) return;
    snprintf(r->path, sizeof r->path, "/api/session/%s/message", id);
    char n[8]; snprintf(n, sizeof n, "%d", MESSAGE_PAGE);
    query(r, "limit", n);
    query(r, "order", "desc");
    sess *x = entry(s, id);
    x->head_reads++;
    x->head_token = r->token;
    json_decref(x->replay);
    x->replay = json_array();
}

static void read_catalog(oc_store *s, int c)
{
    oc_store_req *r = queue(s, OC_READ_CATALOG, NULL);
    if (!r) return;
    r->catalog = c;
    snprintf(r->path, sizeof r->path, "%s", cat_path[c]);
    query(r, "location[directory]", s->dir);
    s->cat_reads[c]++;
}

/* A catalog is read again only when something has read it before. */
static void refresh(oc_store *s, int c)
{
    if (s->cat[c] || s->cat_reads[c]) read_catalog(s, c);
}

static void read_plain(oc_store *s, int kind, const char *session, const char *fmt, const char *message)
{
    oc_store_req *r = queue(s, kind, session);
    if (!r) return;
    snprintf(r->path, sizeof r->path, fmt, session ? session : "", message ? message : "");
    if (message) snprintf(r->message, sizeof r->message, "%s", message);
}

void oc_store_req_line(const oc_store_req *rq, char *buf, size_t n)
{
    int k = snprintf(buf, n, "%s %s", rq->method, rq->path);
    for (int i = 0; i < rq->nq && k > 0 && (size_t)k < n; i++)
        k += snprintf(buf + k, n - k, "%c%s=%s", i ? '&' : '?', rq->qk[i], rq->qv[i]);
}

static size_t esc(char *o, size_t n, const char *s, int keep_slash)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t k = 0;
    for (; *s && k + 4 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~' || (keep_slash && c == '/'))
            o[k++] = (char)c;
        else { o[k++] = '%'; o[k++] = hex[c >> 4]; o[k++] = hex[c & 15]; }
    }
    o[k] = 0;
    return k;
}

void oc_store_req_url(const oc_store_req *rq, char *buf, size_t n)
{
    size_t k = esc(buf, n, rq->path, 1);
    for (int i = 0; i < rq->nq && k + 2 < n; i++) {
        buf[k++] = i ? '&' : '?';
        k += esc(buf + k, n - k, rq->qk[i], 0);
        if (k + 1 < n) buf[k++] = '=';
        k += esc(buf + k, n - k, rq->qv[i], 0);
    }
    buf[k < n ? k : n - 1] = 0;
}

int oc_store_take_request(oc_store *s, oc_store_req *out)
{
    if (!s->nq) return 0;
    *out = s->q[0];
    memmove(s->q, s->q + 1, (--s->nq) * sizeof *s->q);
    return 1;
}

/* ------------------------------------------------------------------ sessions */
static void set_info(oc_store *s, sess *r, json_t *info)
{
    if (r->info == info) return;
    json_decref(r->info);
    r->info = json_incref(info);
    if (info) json_object_set(s->infos, r->id, info);
    else json_object_del(s->infos, r->id);
    touch(s, OC_TOUCH_SESSION, r->id);
}

/* Edits a loaded session's info in place. */
static json_t *edit_info(oc_store *s, const char *id)
{
    sess *r = find(s, id);
    if (!r || !r->info) return NULL;
    touch(s, OC_TOUCH_SESSION, id);
    return r->info;
}

static int is_missing(oc_store *s, const char *id) { sess *r = find(s, id); return r && r->missing; }

static void revalidate(oc_store *s, const char *id)
{
    sess *r = find(s, id);
    if (r && (r->info || r->info_reads)) read_session(s, id);
}

static void mark_deleted(oc_store *s, const char *id)
{
    sess *r = entry(s, id);
    r->missing = 1;
    set_info(s, r, NULL);
    ix_drop(r);
    json_decref(r->transcript); r->transcript = NULL;
    json_decref(r->pending); r->pending = NULL;
    json_decref(r->perms); r->perms = NULL;
    json_decref(r->forms); r->forms = NULL;
    r->more = 0; r->running = 0;
    touch(s, OC_TOUCH_ALL, id);
}

/* ------------------------------------------------------------------ transcripts */
/* The transcript index keeps lookups and appends O(1) in long sessions. It is valid while
 * the transcript is the same array with the same length; appends through tappend() keep it,
 * any other change of length makes the next lookup rebuild it. */
static int tfind(sess *r, const char *id)
{
    json_t *t = r->transcript;
    if (!t || !id) return -1;
    size_t n = json_array_size(t);
    if (r->ix_of != t || r->ix_n != n) {
        ix_drop(r);
        r->ix = json_object();
        for (size_t i = 0; i < n; i++) {
            const char *x = jstr(json_array_get(t, i), "id");
            if (x) json_object_set_new(r->ix, x, json_integer((json_int_t)i));
        }
        r->ix_of = t; r->ix_n = n;
    }
    json_t *v = json_object_get(r->ix, id);
    if (!v) return -1;
    int i = (int)json_integer_value(v);
    const char *x = jstr(json_array_get(t, i), "id");
    if (x && !strcmp(x, id)) return i;
    ix_drop(r);                     /* stale: an element changed in place */
    return find_id(t, id);
}

static void tappend(sess *r, json_t *row)
{
    json_t *t = r->transcript;
    size_t n = json_array_size(t);
    int ok = r->ix && r->ix_of == t && r->ix_n == n;
    json_array_append(t, row);
    if (!ok) { ix_drop(r); return; }
    if (jstr(row, "id")) json_object_set_new(r->ix, jstr(row, "id"), json_integer((json_int_t)n));
    r->ix_n = n + 1;
}

static json_t *transcript(oc_store *s, const char *id)
{
    sess *r = entry(s, id);
    if (!r->transcript) r->transcript = json_array();
    return r->transcript;
}

/* Appends unless present (`insertMessage`); a missing session shows nothing. */
static void insert_message(oc_store *s, const char *session, json_t *row)
{
    if (!is_missing(s, session)) {
        sess *r = entry(s, session);
        transcript(s, session);
        if (tfind(r, jstr(row, "id")) < 0) {
            tappend(r, row);
            touch(s, OC_TOUCH_MESSAGES, session);
        }
    }
    json_decref(row);
}

static json_t *message(oc_store *s, const char *session, const char *id)
{
    sess *r = find(s, session);
    if (!r || !r->transcript || !id) return NULL;
    int i = tfind(r, id);
    if (i >= 0 && r->lw > (size_t)i) r->lw = (size_t)i;     /* the caller may change it */
    return i < 0 ? NULL : json_array_get(r->transcript, i);
}

/* The assistant message an event edits; NULL when it is not loaded. */
static json_t *assistant(oc_store *s, json_t *data)
{
    const char *session = jstr(data, "sessionID");
    json_t *m = message(s, session, jstr(data, "assistantMessageID"));
    if (!m || !jstr(m, "type") || strcmp(jstr(m, "type"), "assistant")) return NULL;
    touch(s, OC_TOUCH_MESSAGES, session);
    return m;
}

static json_t *content(json_t *m)
{
    json_t *c = jget(m, "content");
    if (!json_is_array(c)) { c = json_array(); json_object_set_new(m, "content", c); }
    return c;
}

static json_t *last_part(json_t *m, const char *type, int open_reasoning)
{
    json_t *c = content(m);
    for (size_t i = json_array_size(c); i-- > 0;) {
        json_t *p = json_array_get(c, i);
        if (!jstr(p, "type") || strcmp(jstr(p, "type"), type)) continue;
        if (open_reasoning && jget(jget(p, "time"), "completed")) continue;
        return p;
    }
    return NULL;
}

static json_t *tool_part(json_t *m, const char *id)
{
    if (!id) return NULL;
    json_t *c = content(m);
    for (size_t i = json_array_size(c); i-- > 0;) {
        json_t *p = json_array_get(c, i);
        if (jstr(p, "type") && !strcmp(jstr(p, "type"), "tool") && jstr(p, "id") && !strcmp(jstr(p, "id"), id))
            return p;
    }
    return NULL;
}

static size_t count_parts(oc_store *s, json_t *m, const char *type)
{
    json_t *c = content(m);
    size_t n = json_array_size(c);
    if (s->pc.arr != c || s->pc.n > n) {
        json_decref(s->pc.arr);
        s->pc.arr = json_incref(c);
        s->pc.n = s->pc.text = s->pc.reasoning = 0;
    }
    for (; s->pc.n < n; s->pc.n++) {
        const char *t = jstr(json_array_get(c, s->pc.n), "type");
        if (t && !strcmp(t, "text")) s->pc.text++;
        else if (t && !strcmp(t, "reasoning")) s->pc.reasoning++;
    }
    return !strcmp(type, "text") ? s->pc.text : s->pc.reasoning;
}

static json_t *time_of(json_t *o)
{
    json_t *t = jget(o, "time");
    if (!json_is_object(t)) { t = json_object(); json_object_set_new(o, "time", t); }
    return t;
}

/* The last assistant message that has not completed. */
static json_t *active_assistant(json_t *t)
{
    for (size_t i = json_array_size(t); i-- > 0;) {
        json_t *m = json_array_get(t, i);
        if (jstr(m, "type") && !strcmp(jstr(m, "type"), "assistant") && !jget(jget(m, "time"), "completed"))
            return m;
    }
    return NULL;
}

static int live_tool_in(json_t *m)
{
    if (!jstr(m, "type") || strcmp(jstr(m, "type"), "assistant")) return 0;
    size_t j; json_t *p;
    json_array_foreach(jget(m, "content"), j, p) {
        const char *st = jstr(jget(p, "state"), "status");
        if (jstr(p, "type") && !strcmp(jstr(p, "type"), "tool") && st &&
            (!strcmp(st, "streaming") || !strcmp(st, "running")))
            return 1;
    }
    return 0;
}

/* Any loaded assistant message with a streaming or running tool. Messages before r->lw were
 * found without one and have not been looked up for a change since (message() lowers lw), so
 * each finished turn scans only the newer ones. tfind() keeps the index (and lw) for this
 * transcript array; a new or replaced array starts over. */
static int has_live_tool(oc_store *s, const char *session)
{
    sess *r = find(s, session);
    if (!r || !r->transcript) return 0;
    json_t *t = r->transcript;
    size_t n = json_array_size(t);
    tfind(r, "");                   /* rebuilds the index, and starts lw over, after other changes */
    if (r->lw > n) r->lw = n;
    for (size_t i = r->lw; i < n; i++) {
        if (live_tool_in(json_array_get(t, i))) { r->lw = i; return 1; }
        r->lw = i + 1;
    }
    return 0;
}

static json_t *row(const char *type, json_t *id, json_t *created)
{
    json_t *r = json_object();
    json_object_set_new(r, "id", id);
    json_object_set_new(r, "type", json_string(type));
    json_t *t = json_object();
    jset(t, "created", created);
    json_object_set_new(r, "time", t);
    return r;
}

/* A user inbox item shows as a user row (`inboxRow`). */
static json_t *inbox_row(json_t *item)
{
    if (!jstr(item, "type") || strcmp(jstr(item, "type"), "user")) return NULL;
    json_t *r = row("user", json_incref(jget(item, "id")), jget(jget(item, "time"), "created"));
    jset(r, "text", jget(jget(item, "payload"), "text"));
    jset(r, "files", jget(jget(item, "payload"), "files"));
    return r;
}

/* Pending user items not on the page show after it. */
static void project_pending(oc_store *s, sess *r)
{
    if (!r->pending || !r->transcript) return;
    size_t i; json_t *item;
    json_array_foreach(r->pending, i, item) {
        json_t *ur = inbox_row(item);
        if (!ur) continue;
        if (tfind(r, jstr(item, "id")) < 0) tappend(r, ur);
        json_decref(ur);
    }
}

/* ------------------------------------------------------------------ events */
static void on_step_started(oc_store *s, json_t *ev, json_t *d)
{
    const char *session = jstr(d, "sessionID");
    if (is_missing(s, session)) return;
    json_t *t = transcript(s, session);
    json_t *m = message(s, session, jstr(d, "assistantMessageID"));
    if (m && jstr(m, "type") && !strcmp(jstr(m, "type"), "assistant")) {
        jset(m, "agent", jget(d, "agent"));
        jset(m, "model", jget(d, "model"));
        const char *drop[] = { "retry", "error", "finish", "rawFinish", "native" };
        for (int i = 0; i < 5; i++) json_object_del(m, drop[i]);
        json_t *tm = json_object();
        jset(tm, "created", jget(d, "started"));
        json_object_set_new(m, "time", tm);
        if (jget(d, "snapshot")) {
            json_t *sn = jget(m, "snapshot");
            if (!json_is_object(sn)) { sn = json_object(); json_object_set_new(m, "snapshot", sn); }
            jset(sn, "start", jget(d, "snapshot"));
        }
        touch(s, OC_TOUCH_MESSAGES, session);
        return;
    }
    json_t *cur = active_assistant(t);
    if (cur) {
        json_object_del(cur, "retry");
        jset(time_of(cur), "completed", jget(ev, "created"));
    }
    json_t *a = row("assistant", json_incref(jget(d, "assistantMessageID")), jget(d, "started"));
    jset(a, "agent", jget(d, "agent"));
    jset(a, "model", jget(d, "model"));
    jset(a, "metadata", jget(ev, "metadata"));
    json_object_set_new(a, "content", json_array());
    if (jget(d, "snapshot")) {
        json_t *sn = json_object();
        jset(sn, "start", jget(d, "snapshot"));
        json_object_set_new(a, "snapshot", sn);
    }
    insert_message(s, session, a);
}

static void on_step_ended(oc_store *s, json_t *ev, json_t *d, int failed)
{
    json_t *m = assistant(s, d);
    if (!m) return;
    jset(time_of(m), "completed", jget(ev, "created"));
    if (failed) {
        json_t *f = jget(d, "finish");
        json_object_set_new(m, "finish", f ? json_incref(f) : json_string("error"));
        jset(m, "error", jget(d, "error"));
        json_object_del(m, "retry");
        if (jget(d, "cost") && jget(d, "tokens")) { jset(m, "cost", jget(d, "cost")); jset(m, "tokens", jget(d, "tokens")); }
    } else {
        jset(m, "finish", jget(d, "finish"));
        jset(m, "cost", jget(d, "cost"));
        jset(m, "tokens", jget(d, "tokens"));
        if (jget(d, "snapshot")) {
            json_t *sn = jget(m, "snapshot");
            if (!json_is_object(sn)) { sn = json_object(); json_object_set_new(m, "snapshot", sn); }
            jset(sn, "end", jget(d, "snapshot"));
        }
    }
    if (jget(d, "rawFinish")) jset(m, "rawFinish", jget(d, "rawFinish")); else json_object_del(m, "rawFinish");
    if (jget(d, "native")) jset(m, "native", jget(d, "native")); else json_object_del(m, "native");
}

static void on_tool_done(oc_store *s, json_t *ev, json_t *d, int failed)
{
    json_t *m = assistant(s, d);
    json_t *p = m ? tool_part(m, jstr(d, "id")) : NULL;
    if (!p) return;
    json_t *st = jget(p, "state");
    const char *status = jstr(st, "status");
    if (!status) return;
    json_t *input;
    if (!strcmp(status, "running")) input = json_incref(jget(st, "input"));
    else if (failed && !strcmp(status, "streaming")) input = json_object();
    else return;
    json_t *ns = json_object();
    json_object_set_new(ns, "status", json_string(failed ? "error" : "completed"));
    if (failed) jset(ns, "error", jget(d, "error"));
    json_object_set_new(ns, "input", input ? input : json_null());
    jset(ns, "metadata", jget(d, "metadata"));
    jset(ns, "content", jget(d, "content"));
    json_object_set_new(p, "state", ns);
    int executed = json_is_true(jget(d, "executed")) || json_is_true(jget(p, "executed"));
    json_object_set_new(p, "executed", json_boolean(executed));
    if (jget(d, "native")) {
        json_t *n = jget(p, "native");
        if (json_is_object(n) && json_is_object(jget(d, "native"))) json_object_update(n, jget(d, "native"));
        else jset(p, "native", jget(d, "native"));
    }
    jset(time_of(p), "completed", jget(ev, "created"));
}

static int running_compaction(json_t *t)
{
    for (size_t i = json_array_size(t); i-- > 0;) {
        json_t *m = json_array_get(t, i);
        if (jstr(m, "type") && !strcmp(jstr(m, "type"), "compaction") && jstr(m, "status") &&
            !strcmp(jstr(m, "status"), "running"))
            return (int)i;
    }
    return -1;
}

static void on_compaction_end(oc_store *s, json_t *ev, json_t *d, int failed)
{
    const char *session = jstr(d, "sessionID");
    sess *r = find(s, session);
    int i = r && r->transcript ? running_compaction(r->transcript) : -1;
    if (i >= 0) {
        json_t *m = json_array_get(r->transcript, i);
        flush_hot(s);
        json_object_set_new(m, "status", json_string(failed ? "failed" : "completed"));
        if (failed) { jset(m, "error", jget(d, "error")); json_object_del(m, "summary"); }
        else {
            jset(m, "summary", jget(d, "text"));
            jset(m, "cost", jget(d, "cost"));
            jset(m, "tokens", jget(d, "tokens"));
        }
        touch(s, OC_TOUCH_MESSAGES, session);
        return;
    }
    json_t *c = row("compaction", from_event(ev), jget(ev, "created"));
    json_object_set_new(c, "status", json_string(failed ? "failed" : "completed"));
    jset(c, "reason", jget(d, "reason"));
    if (failed) jset(c, "error", jget(d, "error"));
    else { jset(c, "summary", jget(d, "text")); jset(c, "cost", jget(d, "cost")); jset(c, "tokens", jget(d, "tokens")); }
    insert_message(s, session, c);
}

static void on_execution_ended(oc_store *s, json_t *ev, json_t *d, const char *outcome)
{
    const char *session = jstr(d, "sessionID");
    sess *r = entry(s, session);
    if (r->running) { r->running = 0; touch(s, OC_TOUCH_STATUS, session); }
    json_t *cur = r->transcript ? active_assistant(r->transcript) : NULL;
    if (cur && jget(cur, "retry")) { json_object_del(cur, "retry"); touch(s, OC_TOUCH_MESSAGES, session); }
    if (!strcmp(outcome, "interrupted") && jstr(d, "reason") && !strcmp(jstr(d, "reason"), "shutdown")) return;
    json_t *idle = row("idle", from_event(ev), jget(ev, "created"));
    json_object_set_new(idle, "outcome", json_string(outcome));
    if (!strcmp(outcome, "failed")) jset(idle, "error", jget(d, "error"));
    insert_message(s, session, idle);
    if (has_live_tool(s, session)) read_head(s, session);
    revalidate(s, session);
}

static void remove_from(oc_store *s, json_t *arr, const char *id, unsigned what, const char *session)
{
    int i = arr && id ? find_id(arr, id) : -1;
    if (i < 0) return;
    json_array_remove(arr, i);
    touch(s, what, session);
}

static int own_location(oc_store *s, json_t *ev)
{
    const char *d = jstr(jget(ev, "location"), "directory");
    return !d || !strcmp(d, s->dir);
}

static void catalog_event(oc_store *s, const char *type, json_t *ev, json_t *d)
{
    if (!own_location(s, ev)) return;
    static const struct { const char *type; int cat; } simple[] = {
        { "provider.updated", OC_CAT_PROVIDER }, { "model.updated", OC_CAT_MODEL },
        { "agent.updated", OC_CAT_AGENT }, { "command.updated", OC_CAT_COMMAND },
        { "skill.updated", OC_CAT_SKILL }, { "reference.updated", OC_CAT_REFERENCE },
        { "vcs.branch.updated", OC_CAT_VCS }, { "mcp.status.changed", OC_CAT_MCP },
        { "mcp.resources.changed", OC_CAT_MCP_RESOURCE }, { "websearch.updated", OC_CAT_WEBSEARCH },
    };
    for (size_t i = 0; i < sizeof simple / sizeof *simple; i++)
        if (!strcmp(type, simple[i].type)) { refresh(s, simple[i].cat); return; }
    if (!strcmp(type, "credential.updated")) { refresh(s, OC_CAT_USAGE); refresh(s, OC_CAT_INTEGRATION); }
    else if (!strcmp(type, "integration.updated")) {
        refresh(s, OC_CAT_USAGE); refresh(s, OC_CAT_INTEGRATION); refresh(s, OC_CAT_MODEL); refresh(s, OC_CAT_PROVIDER);
    } else if (!strcmp(type, "credential.switched")) {
        refresh(s, OC_CAT_USAGE);
        /* the switched credential leads its integration's connections at once */
        size_t i, j; json_t *in, *c;
        json_array_foreach(s->cat[OC_CAT_INTEGRATION], i, in) {
            if (!jstr(in, "id") || !jstr(d, "integrationID") || strcmp(jstr(in, "id"), jstr(d, "integrationID"))) continue;
            json_t *conns = jget(in, "connections");
            json_array_foreach(conns, j, c) {
                if (j && jstr(c, "id") && jstr(d, "credentialID") && !strcmp(jstr(c, "id"), jstr(d, "credentialID"))) {
                    json_incref(c);
                    json_array_remove(conns, j);
                    json_array_insert_new(conns, 0, c);
                    touch(s, OC_TOUCH_LOCATION, NULL);
                    break;
                }
            }
        }
        refresh(s, OC_CAT_MODEL); refresh(s, OC_CAT_PROVIDER);
    } else if (!strcmp(type, "config.updated")) { refresh(s, OC_CAT_CONFIG); refresh(s, OC_CAT_WEBSEARCH); }
    else if (!strcmp(type, "shell.created")) {
        json_t *info = jget(d, "info");
        if (!info || !jstr(info, "id")) return;
        json_t *sh = s->cat[OC_CAT_SHELL];
        if (!sh) sh = s->cat[OC_CAT_SHELL] = json_array();
        if (find_id(sh, jstr(info, "id")) < 0) { json_array_append(sh, info); touch(s, OC_TOUCH_LOCATION, NULL); }
    } else if (!strcmp(type, "shell.exited") || !strcmp(type, "shell.deleted"))
        remove_from(s, s->cat[OC_CAT_SHELL], jstr(d, "id"), OC_TOUCH_LOCATION, NULL);
    else if (!strcmp(type, "form.created")) {
        json_t *form = jget(d, "form");
        const char *owner = jstr(form, "sessionID");
        if (!owner) return;
        json_t **list;
        if (!strcmp(owner, "global")) list = &s->global_forms;
        else { if (is_missing(s, owner)) return; list = &entry(s, owner)->forms; }
        if (!*list) *list = json_array();
        if (find_id(*list, jstr(form, "id")) < 0) {
            json_array_append(*list, form);
            touch(s, OC_TOUCH_FORMS, strcmp(owner, "global") ? owner : NULL);
        }
    }
}

static void apply(oc_store *s, json_t *ev);

void oc_store_apply(oc_store *s, json_t *ev)
{
    if (!json_is_object(ev)) return;
    /* an event about a transcript whose head read is in flight is kept for the page */
    const char *session = jstr(jget(ev, "data"), "sessionID");
    const char *type = jstr(ev, "type");
    if (session && type && !strncmp(type, "session.", 8)) {
        sess *r = find(s, session);
        if (r && r->head_reads && r->replay && json_array_size(r->replay) < REPLAY_LIMIT)
            json_array_append(r->replay, ev);
    }
    apply(s, ev);
}

static void apply(oc_store *s, json_t *ev)
{
    const char *type = jstr(ev, "type");
    json_t *d = jget(ev, "data");
    if (!type) return;
    const char *sid = jstr(d, "sessionID");
    if (!strncmp(type, "session.", 8) && (!sid || !*sid)) return;   /* malformed: every session event names one */
    int delta = strstr(type, ".delta") != NULL;
    if (!delta) flush_hot(s);

    if (!strcmp(type, "server.connected")) {
        if (!s->connected) {
            read_catalog(s, OC_CAT_INFO);
            read_plain(s, OC_READ_PROJECTS, NULL, "/api/project", NULL);
            read_catalog(s, OC_CAT_VCS);
        } else {
            read_catalog(s, OC_CAT_INFO);
            /* what the old stream left is stale (upstream invalidates every read); the views
               read again what they show (oc_store_stale) */
            for (int k = 0; k < s->ns; k++) s->ss[k].stale = 1;
            touch(s, OC_TOUCH_ALL, NULL);
        }
        read_plain(s, OC_READ_ACTIVE, NULL, "/api/session/active", NULL);
        s->connected = 1;
    } else if (!strcmp(type, "session.created")) {
        json_t *info = jget(d, "info");
        sess *r = entry(s, sid);
        r->missing = 0;
        if (info) set_info(s, r, info);
        if (!r->transcript) r->transcript = json_array();     /* a new session starts empty */
        read_session(s, sid);
    } else if (!strcmp(type, "session.deleted")) mark_deleted(s, sid);
    else if (!strcmp(type, "session.usage.updated")) {
        json_t *i = edit_info(s, sid);
        if (i) { jset(i, "cost", jget(d, "cost")); jset(i, "tokens", jget(d, "tokens")); }
    } else if (!strcmp(type, "session.agent.selected")) {
        json_t *i = edit_info(s, sid);
        json_t *prev = i ? json_incref(jget(i, "agent")) : NULL;
        if (i) jset(i, "agent", jget(d, "agent"));
        json_t *r = row("agent-switched", from_event(ev), jget(ev, "created"));
        jset(r, "agent", jget(d, "agent"));
        if (prev) json_object_set_new(r, "previous", prev);
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.model.selected")) {
        json_t *i = edit_info(s, sid);
        /* previous is the old model, taken before the update (upstream on_model_selected,
         * sessions.rs; the TS client's proxy bug is deviation O89, fixed there for 2.7.0) */
        json_t *prev = jget(d, "previous");
        if (!prev && i) prev = jget(i, "model");
        if (prev) prev = json_incref(prev);     /* owned: the update below may free the old value */
        if (i) jset(i, "model", jget(d, "model"));
        sess *x = find(s, sid);
        if (!x || !(x->transcript || x->head_reads) || x->missing) { json_decref(prev); return; }
        json_t *r = row("model-switched", from_event(ev), jget(ev, "created"));
        jset(r, "model", jget(d, "model"));
        jset(r, "previous", prev);
        json_decref(prev);
        char mid[96]; snprintf(mid, sizeof mid, "%s", jstr(r, "id"));
        insert_message(s, sid, r);
        read_plain(s, OC_READ_MESSAGE, sid, "/api/session/%s/message/%s", mid);
    } else if (!strcmp(type, "session.moved")) {
        json_t *i = edit_info(s, sid);
        if (!i) return;
        json_t *prev = json_object();
        jset(prev, "location", jget(i, "location"));
        jset(prev, "projectID", jget(i, "projectID"));
        jset(prev, "subpath", jget(i, "subpath"));
        json_t *loc = json_object();
        jset(loc, "directory", jget(jget(d, "location"), "directory"));
        json_object_set(i, "location", loc);
        jset(i, "projectID", jget(d, "projectID"));
        if (jget(d, "subpath")) jset(i, "subpath", jget(d, "subpath")); else json_object_del(i, "subpath");
        json_t *r = row("location-switched", from_event(ev), jget(ev, "created"));
        jset(r, "projectID", jget(d, "projectID"));
        jset(r, "subpath", jget(d, "subpath"));
        json_object_set_new(r, "location", loc);
        json_object_set_new(r, "previous", prev);
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.renamed")) {
        /* upstream (driver/requests.rs renamed): the live title lands after the session read,
           so a read already in flight cannot put an older title back */
        json_t *i = edit_info(s, sid);
        if (i) jset(i, "title", jget(d, "title"));
        if (!is_missing(s, sid)) {
            sess *r = entry(s, sid);
            if (!i || r->info_reads) {
                free(r->rename);
                r->rename = xstrdup(jstr(d, "title") ? jstr(d, "title") : "");
            }
            if (!i) read_session(s, sid);
        }
    } else if (!strcmp(type, "session.permissions")) {
        json_t *i = edit_info(s, sid); if (i) jset(i, "permissions", jget(d, "permissions"));
    } else if (!strcmp(type, "session.metadata.updated")) {
        json_t *i = edit_info(s, sid); if (i) jset(i, "metadata", jget(d, "metadata"));
    } else if (!strcmp(type, "session.archived")) {
        json_t *i = edit_info(s, sid); if (i) jset(time_of(i), "archived", jget(ev, "created"));
    } else if (!strcmp(type, "session.unarchived")) {
        json_t *i = edit_info(s, sid); if (i) json_object_del(time_of(i), "archived");
    } else if (!strcmp(type, "session.revert.staged")) {
        json_t *i = edit_info(s, sid); if (i) jset(i, "revert", jget(d, "revert"));
    } else if (!strcmp(type, "session.revert.cleared")) {
        json_t *i = edit_info(s, sid); if (i) json_object_del(i, "revert");
    } else if (!strcmp(type, "session.revert.committed")) {
        json_t *i = edit_info(s, sid); if (i) json_object_del(i, "revert");
        const char *to = jstr(d, "to");
        sess *r = entry(s, sid);
        if (to && r->pending && json_array_size(r->pending)) {
            for (size_t k = json_array_size(r->pending); k-- > 0;) {
                const char *id = jstr(json_array_get(r->pending, k), "id");
                if (id && strcmp(id, to) >= 0) json_array_remove(r->pending, k);
            }
            touch(s, OC_TOUCH_PENDING, sid);
            /* upstream (sessions.rs, on_revert_committed): the IDs of automation prompts do not
               sort in time order, so after hiding read the inbox again to settle what is left;
               when nothing was waiting there is no read (Effect::Pending -> pending_sync) */
            oc_store_sync_pending(s, sid);
        }
        if (to && r->transcript) {
            size_t n = json_array_size(r->transcript), k;
            for (k = 0; k < n; k++) {
                const char *id = jstr(json_array_get(r->transcript, k), "id");
                if (id && strcmp(id, to) >= 0) break;
            }
            while (json_array_size(r->transcript) > k) json_array_remove(r->transcript, k);
            touch(s, OC_TOUCH_MESSAGES, sid);
        }
    } else if (!strcmp(type, "session.viewed")) revalidate(s, sid);
    else if (!strcmp(type, "session.inbox.enqueued")) {
        if (is_missing(s, sid)) return;
        sess *r = entry(s, sid);
        json_t *it = jget(d, "item");
        json_t *item = json_object();
        jset(item, "id", jget(d, "inboxID"));
        json_object_set_new(item, "sessionID", json_string(sid));
        json_t *t = json_object(); jset(t, "created", jget(ev, "created"));
        json_object_set_new(item, "time", t);
        const char *k; json_t *v;
        json_object_foreach(it, k, v) jset(item, k, v);
        if (!r->pending) r->pending = json_array();
        if (find_id(r->pending, jstr(item, "id")) < 0) json_array_append(r->pending, item);
        touch(s, OC_TOUCH_PENDING, sid);
        json_t *ur = inbox_row(item);
        if (ur) insert_message(s, sid, ur);
        json_decref(item);
    } else if (!strcmp(type, "session.inbox.delivered")) {
        sess *r = find(s, sid);
        if (!r) return;
        remove_from(s, r->pending, jstr(d, "inboxID"), OC_TOUCH_PENDING, sid);
        json_t *m = message(s, sid, jstr(d, "inboxID"));
        if (m) { jset(time_of(m), "created", jget(ev, "created")); touch(s, OC_TOUCH_MESSAGES, sid); }
    } else if (!strcmp(type, "session.inbox.cancelled")) {
        sess *r = find(s, sid);
        if (!r) return;
        remove_from(s, r->pending, jstr(d, "inboxID"), OC_TOUCH_PENDING, sid);
        remove_from(s, r->transcript, jstr(d, "inboxID"), OC_TOUCH_MESSAGES, sid);
    } else if (!strcmp(type, "session.inbox.delivery.changed")) {
        sess *r = find(s, sid);
        int i = r && r->pending ? find_id(r->pending, jstr(d, "inboxID")) : -1;
        if (i >= 0) { jset(json_array_get(r->pending, i), "delivery", jget(d, "delivery")); touch(s, OC_TOUCH_PENDING, sid); }
    } else if (!strcmp(type, "session.instructions.updated")) {
        if (!jget(d, "text")) return;
        char desc[512] = "Instructions updated: ";
        const char *k; json_t *v; int first = 1;
        json_object_foreach(jget(d, "delta"), k, v) {
            if (!first) strncat(desc, ", ", sizeof desc - strlen(desc) - 1);
            strncat(desc, k, sizeof desc - strlen(desc) - 1);
            first = 0;
        }
        json_t *r = row("system", from_event(ev), jget(ev, "created"));
        jset(r, "text", jget(d, "text"));
        json_object_set_new(r, "description", json_string(desc));
        jset(r, "metadata", jget(ev, "metadata"));
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.synthetic")) {
        json_t *r = row("synthetic", from_event(ev), jget(ev, "created"));
        jset(r, "text", jget(d, "text"));
        jset(r, "description", jget(d, "description"));
        jset(r, "metadata", jget(d, "metadata"));
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.shell.started")) {
        json_t *sh = jget(d, "shell");
        json_t *r = row("shell", from_event(ev), jget(ev, "created"));
        jset(r, "shellID", jget(sh, "id"));
        jset(r, "command", jget(sh, "command"));
        jset(r, "status", jget(sh, "status"));
        jset(r, "exit", jget(sh, "exit"));
        if (json_is_true(jget(jget(sh, "metadata"), "background"))) {
            json_t *md = json_object(); json_object_set_new(md, "background", json_true());
            json_object_set_new(r, "metadata", md);
        }
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.shell.ended")) {
        sess *r = find(s, sid);
        json_t *sh = jget(d, "shell");
        if (!r || !r->transcript || !jstr(sh, "id")) return;
        for (size_t k = json_array_size(r->transcript); k-- > 0;) {
            json_t *m = json_array_get(r->transcript, k);
            if (!jstr(m, "type") || strcmp(jstr(m, "type"), "shell") || !jstr(m, "shellID") ||
                strcmp(jstr(m, "shellID"), jstr(sh, "id")))
                continue;
            jset(m, "status", jget(sh, "status"));
            if (jget(sh, "exit")) jset(m, "exit", jget(sh, "exit")); else json_object_del(m, "exit");
            jset(m, "output", jget(d, "output"));
            jset(time_of(m), "completed", jget(ev, "created"));
            touch(s, OC_TOUCH_MESSAGES, sid);
            break;
        }
    } else if (!strcmp(type, "session.step.started")) on_step_started(s, ev, d);
    else if (!strcmp(type, "session.step.first-token")) { json_t *m = assistant(s, d); if (m) jset(time_of(m), "firstToken", jget(ev, "created")); }
    else if (!strcmp(type, "session.step.streamed")) { json_t *m = assistant(s, d); if (m) jset(time_of(m), "streamed", jget(ev, "created")); }
    else if (!strcmp(type, "session.step.ended")) on_step_ended(s, ev, d, 0);
    else if (!strcmp(type, "session.step.failed")) {
        on_step_ended(s, ev, d, 1);
        const char *et = jstr(jget(d, "error"), "type");
        if (et && (!strcmp(et, "provider.budget-limit") || !strcmp(et, "provider.model-budget-limit")) && own_location(s, ev))
            refresh(s, OC_CAT_USAGE);
    } else if (!strcmp(type, "session.text.started") || !strcmp(type, "session.reasoning.started")) {
        int text = type[8] == 't';
        json_t *m = assistant(s, d);
        if (!m) return;
        if ((json_int_t)count_parts(s, m, text ? "text" : "reasoning") > json_integer_value(jget(d, "ordinal"))) return;
        json_t *p = json_object();
        json_object_set_new(p, "type", json_string(text ? "text" : "reasoning"));
        json_object_set_new(p, "text", json_string(""));
        if (!text) {
            jset(p, "native", jget(d, "native"));
            json_t *t = json_object(); jset(t, "created", jget(ev, "created"));
            json_object_set_new(p, "time", t);
        }
        json_array_append_new(content(m), p);
    } else if (!strcmp(type, "session.text.ended")) {
        json_t *m = assistant(s, d);
        json_t *p = m ? last_part(m, "text", 0) : NULL;
        if (p) jset(p, "text", jget(d, "text"));
    } else if (!strcmp(type, "session.reasoning.ended")) {
        json_t *m = assistant(s, d);
        json_t *p = m ? last_part(m, "reasoning", 1) : NULL;
        if (!p) return;
        jset(p, "text", jget(d, "text"));
        jset(time_of(p), "completed", jget(ev, "created"));
        if (!jget(jget(p, "time"), "created")) jset(jget(p, "time"), "created", jget(ev, "created"));
        if (jget(d, "native")) jset(p, "native", jget(d, "native"));
    } else if (!strcmp(type, "session.text.delta") || !strcmp(type, "session.reasoning.delta")) {
        int text = type[8] == 't';
        json_t *m = assistant(s, d);
        json_t *p = m ? last_part(m, text ? "text" : "reasoning", !text) : NULL;
        if (p) append_string(s, p, "text", jstr(d, "delta"));
    } else if (!strcmp(type, "session.tool.input.started")) {
        json_t *m = assistant(s, d);
        if (!m || tool_part(m, jstr(d, "id"))) return;
        json_t *p = json_object();
        json_object_set_new(p, "type", json_string("tool"));
        jset(p, "id", jget(d, "id"));
        jset(p, "name", jget(d, "name"));
        json_t *t = json_object(); jset(t, "created", jget(ev, "created"));
        json_object_set_new(p, "time", t);
        json_t *st = json_object();
        json_object_set_new(st, "status", json_string("streaming"));
        json_object_set_new(st, "input", json_string(""));
        json_object_set_new(p, "state", st);
        json_array_append_new(content(m), p);
    } else if (!strcmp(type, "session.tool.input.delta") || !strcmp(type, "session.tool.input.ended")) {
        json_t *m = assistant(s, d);
        json_t *p = m ? tool_part(m, jstr(d, "id")) : NULL;
        json_t *st = p ? jget(p, "state") : NULL;
        if (!st || !jstr(st, "status") || strcmp(jstr(st, "status"), "streaming")) return;
        if (!strcmp(type, "session.tool.input.delta")) append_string(s, st, "input", jstr(d, "delta"));
        else jset(st, "input", jget(d, "text"));
    } else if (!strcmp(type, "session.tool.called")) {
        json_t *m = assistant(s, d);
        json_t *p = m ? tool_part(m, jstr(d, "id")) : NULL;
        if (!p) return;
        jset(time_of(p), "ran", jget(ev, "created"));
        jset(p, "executed", jget(d, "executed"));
        if (jget(d, "native")) jset(p, "native", jget(d, "native")); else json_object_del(p, "native");
        json_t *st = json_object();
        json_object_set_new(st, "status", json_string("running"));
        jset(st, "input", jget(d, "input"));
        json_object_set_new(st, "metadata", json_object());
        json_object_set_new(p, "state", st);
    } else if (!strcmp(type, "session.tool.progress")) {
        json_t *m = assistant(s, d);
        json_t *p = m ? tool_part(m, jstr(d, "id")) : NULL;
        json_t *st = p ? jget(p, "state") : NULL;
        if (st && jstr(st, "status") && !strcmp(jstr(st, "status"), "running")) jset(st, "metadata", jget(d, "metadata"));
    } else if (!strcmp(type, "session.tool.success")) on_tool_done(s, ev, d, 0);
    else if (!strcmp(type, "session.tool.failed")) on_tool_done(s, ev, d, 1);
    else if (!strcmp(type, "session.retry.scheduled")) {
        json_t *m = assistant(s, d);
        if (!m) return;
        json_t *r = json_object();
        jset(r, "attempt", jget(d, "attempt"));
        jset(r, "at", jget(d, "at"));
        jset(r, "error", jget(d, "error"));
        json_object_set_new(m, "retry", r);
    } else if (!strcmp(type, "session.execution.started")) {
        sess *r = entry(s, sid);
        if (!r->running) { r->running = 1; touch(s, OC_TOUCH_STATUS, sid); }
        revalidate(s, sid);
    } else if (!strcmp(type, "session.execution.succeeded")) on_execution_ended(s, ev, d, "succeeded");
    else if (!strcmp(type, "session.execution.failed")) on_execution_ended(s, ev, d, "failed");
    else if (!strcmp(type, "session.execution.interrupted")) on_execution_ended(s, ev, d, "interrupted");
    else if (!strcmp(type, "session.compaction.started")) {
        json_t *r = row("compaction", json_incref(jget(d, "inputID")), jget(ev, "created"));
        json_object_set_new(r, "status", json_string("running"));
        jset(r, "reason", jget(d, "reason"));
        json_object_set_new(r, "summary", json_string(""));
        insert_message(s, sid, r);
    } else if (!strcmp(type, "session.compaction.delta")) {
        sess *r = find(s, sid);
        int i = r && r->transcript ? running_compaction(r->transcript) : -1;
        if (i < 0) return;
        append_string(s, json_array_get(r->transcript, i), "summary", jstr(d, "text"));
        touch(s, OC_TOUCH_MESSAGES, sid);
    } else if (!strcmp(type, "session.compaction.ended")) on_compaction_end(s, ev, d, 0);
    else if (!strcmp(type, "session.compaction.failed")) on_compaction_end(s, ev, d, 1);
    else if (!strcmp(type, "permission.asked")) {
        if (!sid || is_missing(s, sid)) return;
        sess *r = entry(s, sid);
        if (!r->perms) r->perms = json_array();
        if (find_id(r->perms, jstr(d, "id")) < 0) json_array_append(r->perms, d);
        touch(s, OC_TOUCH_PERMS, sid);
    } else if (!strcmp(type, "permission.replied")) {
        sess *r = find(s, sid);
        if (r) remove_from(s, r->perms, jstr(d, "requestID"), OC_TOUCH_PERMS, sid);
    } else if (!strcmp(type, "form.replied") || !strcmp(type, "form.cancelled")) {
        if (!sid) return;
        if (!strcmp(sid, "global")) remove_from(s, s->global_forms, jstr(d, "id"), OC_TOUCH_FORMS, NULL);
        else { sess *r = find(s, sid); if (r) remove_from(s, r->forms, jstr(d, "id"), OC_TOUCH_FORMS, sid); }
    } else if (!strcmp(type, "project.updated")) {
        if (!jstr(d, "id")) return;
        if (!s->projects) s->projects = json_object();
        json_object_set(s->projects, jstr(d, "id"), d);
        touch(s, OC_TOUCH_PROJECTS, NULL);
    } else catalog_event(s, type, ev, d);
}

/* ------------------------------------------------------------------ completions */
static json_t *data_of(json_t *body) { json_t *d = jget(body, "data"); return d ? d : body; }

void oc_store_complete(oc_store *s, const oc_store_req *rq, long status, json_t *body)
{
    flush_hot(s);
    int ok = status >= 200 && status < 300 && body;
    sess *r = rq->session[0] ? entry(s, rq->session) : NULL;
    switch (rq->kind) {
    case OC_READ_SESSION: case OC_READ_MESSAGES: case OC_READ_MESSAGE: case OC_READ_PENDING:
    case OC_READ_PERMISSIONS: case OC_READ_FORMS:
        if (!r) return;             /* a read about no session (a malformed event asked for it) */
        break;
    default: break;
    }
    switch (rq->kind) {
    case OC_READ_SESSION: {
        if (r->info_reads) r->info_reads--;
        if (!ok) {
            if (status == 404 && jstr(body, "_tag") && !strcmp(jstr(body, "_tag"), "SessionNotFoundError")) mark_deleted(s, rq->session);
            break;
        }
        if (r->missing) break;
        json_t *info = json_deep_copy(data_of(body));
        if (r->rename && !r->info_reads) {
            json_object_set_new(info, "title", json_string(r->rename));
            free(r->rename); r->rename = NULL;
        }
        set_info(s, r, info);
        json_decref(info);
        break;
    }
    case OC_READ_MESSAGES: {
        if (r->head_reads) r->head_reads--;
        if (!ok || rq->token != r->head_token || r->missing) break;
        json_t *page = data_of(body);
        json_t *t = json_array();
        for (size_t i = json_array_size(page); i-- > 0;)         /* newest first -> oldest first */
            json_array_append_new(t, json_deep_copy(json_array_get(page, i)));
        ix_drop(r);
        json_decref(r->transcript);
        r->transcript = t;
        r->stale = 0;
        r->more = jstr(jget(body, "cursor"), "next") != NULL;
        project_pending(s, r);
        touch(s, OC_TOUCH_MESSAGES, rq->session);
        /* events that overtook the read are applied again onto the page */
        json_t *replay = r->replay; r->replay = NULL;
        s->replaying = 1;
        size_t i; json_t *ev;
        json_array_foreach(replay, i, ev) apply(s, ev);
        flush_hot(s);
        s->replaying = 0;
        json_decref(replay);
        break;
    }
    case OC_READ_MESSAGE: {
        if (!ok || r->missing || !r->transcript) break;
        json_t *m = data_of(body);
        int i = tfind(r, jstr(m, "id"));
        if (i >= 0) { json_array_set_new(r->transcript, i, json_deep_copy(m)); if (r->lw > (size_t)i) r->lw = (size_t)i; }
        else { json_t *c = json_deep_copy(m); tappend(r, c); json_decref(c); }
        touch(s, OC_TOUCH_MESSAGES, rq->session);
        break;
    }
    case OC_READ_PENDING:
        if (!ok || r->missing) break;
        json_decref(r->pending);
        r->pending = json_deep_copy(data_of(body));
        project_pending(s, r);
        touch(s, OC_TOUCH_PENDING | OC_TOUCH_MESSAGES, rq->session);
        break;
    case OC_READ_PERMISSIONS:
        if (!ok || r->missing) break;
        json_decref(r->perms);
        r->perms = json_deep_copy(data_of(body));
        touch(s, OC_TOUCH_PERMS, rq->session);
        break;
    case OC_READ_FORMS:
        if (!ok || r->missing) break;
        json_decref(r->forms);
        r->forms = json_deep_copy(data_of(body));
        touch(s, OC_TOUCH_FORMS, rq->session);
        break;
    case OC_READ_GLOBAL_FORMS: {
        if (!ok) break;
        json_t *data = data_of(body);
        if (!json_is_array(data)) break;
        /* /api/form lists every pending form of the location, the session ones included (the
         * 2.6.7 fixtures; the route never filtered, and the v2.4.5 store did it in its driver:
         * filter(session_id == GLOBAL)). Sort the answer by owner as upstream's store does
         * (cli-rs asks.rs, Pending::publish): a form with a real session belongs to that
         * session, one without - or "global" - is a global form. A session the answer names
         * takes the answer's forms for it, so a form gone from the answer is gone from the
         * store; a session it does not name keeps its list, read from its own route. */
        json_t *glob = json_array(), *by = json_object();
        size_t i; json_t *f;
        json_array_foreach(data, i, f) {
            const char *owner = jstr(f, "sessionID");
            json_t *list;
            if (!owner || !*owner || !strcmp(owner, "global")) {
                json_array_append_new(glob, json_deep_copy(f));
                continue;
            }
            list = json_object_get(by, owner);
            if (!list) { list = json_array(); json_object_set_new(by, owner, list); }
            json_array_append_new(list, json_deep_copy(f));
        }
        json_decref(s->global_forms);
        s->global_forms = glob;
        touch(s, OC_TOUCH_FORMS, NULL);
        const char *k; json_t *v;
        json_object_foreach(by, k, v) {
            if (is_missing(s, k)) continue;     /* a session the store found missing shows nothing */
            sess *r = entry(s, k);
            json_incref(v);
            json_decref(r->forms);
            r->forms = v;
            touch(s, OC_TOUCH_FORMS, k);
        }
        json_decref(by);
        break;
    }
    case OC_READ_ACTIVE: {
        if (!ok) break;
        const char *id; json_t *st;
        json_object_foreach(data_of(body), id, st) {
            sess *x = entry(s, id);
            const char *t = json_is_string(st) ? json_string_value(st) : jstr(st, "type");
            int run = t && strcmp(t, "idle");
            if (x->running != run) { x->running = run; touch(s, OC_TOUCH_STATUS, id); }
        }
        break;
    }
    case OC_READ_PROJECTS: {
        if (!ok) break;
        json_t *p = json_object();
        size_t i; json_t *v;
        json_array_foreach(data_of(body), i, v) if (jstr(v, "id")) json_object_set(p, jstr(v, "id"), v);
        json_decref(s->projects);
        s->projects = p;
        touch(s, OC_TOUCH_PROJECTS, NULL);
        break;
    }
    case OC_READ_CATALOG: {
        int c = rq->catalog;
        if (s->cat_reads[c]) s->cat_reads[c]--;
        if (!ok) break;
        json_t *v = c == OC_CAT_INFO || c == OC_CAT_CONFIG ? body : data_of(body);
        if (c == OC_CAT_MCP_RESOURCE) v = jget(v, "resources") ? jget(v, "resources") : json_array();
        json_decref(s->cat[c]);
        s->cat[c] = json_deep_copy(v);
        if (!s->cat[c]) s->cat[c] = json_null();
        touch(s, OC_TOUCH_LOCATION, NULL);
        break;
    }
    }
}

/* ------------------------------------------------------------------ syncs */
void oc_store_sync_session(oc_store *s, const char *id) { read_session(s, id); }
void oc_store_sync_messages(oc_store *s, const char *id) { read_head(s, id); }
void oc_store_sync_pending(oc_store *s, const char *id) { read_plain(s, OC_READ_PENDING, id, "/api/session/%s/inbox", NULL); }
void oc_store_sync_permissions(oc_store *s, const char *id) { read_plain(s, OC_READ_PERMISSIONS, id, "/api/session/%s/permission", NULL); }
void oc_store_sync_forms(oc_store *s, const char *id)
{
    if (id) { read_plain(s, OC_READ_FORMS, id, "/api/session/%s/form", NULL); return; }
    oc_store_req *r = queue(s, OC_READ_GLOBAL_FORMS, NULL);
    if (!r) return;
    snprintf(r->path, sizeof r->path, "/api/form");
    query(r, "location[directory]", s->dir);
}
void oc_store_sync_catalog(oc_store *s, int c) { if (c >= 0 && c < OC_CAT_COUNT) read_catalog(s, c); }
void oc_store_sync_location(oc_store *s)
{
    for (int c = 0; c < OC_CAT_COUNT; c++) read_catalog(s, c);
    oc_store_sync_forms(s, NULL);
}

/* ------------------------------------------------------------------ reading */
json_t *oc_store_sessions(oc_store *s) { return s->infos; }
json_t *oc_store_session(oc_store *s, const char *id) { sess *r = find(s, id); return r ? r->info : NULL; }
int oc_store_missing(oc_store *s, const char *id) { return is_missing(s, id); }
int oc_store_running(oc_store *s, const char *id) { sess *r = find(s, id); return r && r->running; }
json_t *oc_store_messages(oc_store *s, const char *id) { flush_hot(s); sess *r = find(s, id); return r && !r->missing ? r->transcript : NULL; }
int oc_store_more(oc_store *s, const char *id) { sess *r = find(s, id); return r && r->more; }
int oc_store_stale(oc_store *s, const char *id) { sess *r = find(s, id); return r && r->stale; }
json_t *oc_store_pending(oc_store *s, const char *id) { sess *r = find(s, id); return r ? r->pending : NULL; }
json_t *oc_store_permissions(oc_store *s, const char *id) { sess *r = find(s, id); return r ? r->perms : NULL; }
json_t *oc_store_forms(oc_store *s, const char *owner)
{
    if (!strcmp(owner, "global")) return s->global_forms;
    sess *r = find(s, owner);
    return r ? r->forms : NULL;
}
json_t *oc_store_projects(oc_store *s) { return s->projects; }
json_t *oc_store_catalog(oc_store *s, int c) { flush_hot(s); return c >= 0 && c < OC_CAT_COUNT ? s->cat[c] : NULL; }
json_t *oc_store_shells(oc_store *s) { return s->cat[OC_CAT_SHELL]; }

/* The family root: follow parentID through the sessions the store knows. */
static const char *root_of(oc_store *s, const char *id)
{
    for (int depth = 0; depth < 64; depth++) {
        sess *r = find(s, id);
        const char *p = r && r->info ? jstr(r->info, "parentID") : NULL;
        if (!p) return id;
        id = p;
    }
    return id;
}

json_t *oc_store_family(oc_store *s, const char *id)
{
    json_t *out = json_array();
    const char *root = root_of(s, id);
    const char *k; json_t *v;
    json_object_foreach(s->infos, k, v)
        if (!strcmp(root_of(s, k), root)) json_array_append_new(out, json_string(k));
    return out;
}

uint64_t oc_store_revision(oc_store *s) { return s->rev; }

int oc_store_changes_since(oc_store *s, uint64_t rev, void (*fn)(void *, const oc_store_change *), void *ctx)
{
    if (s->log_n == OC_STORE_LOG && rev + 1 < s->log[s->log_head].rev) return -1;
    for (int i = 0; i < s->log_n; i++) {
        const oc_store_change *c = &s->log[(s->log_head + i) % OC_STORE_LOG];
        if (c->rev > rev) fn(ctx, c);
    }
    return 0;
}

/* ------------------------------------------------------------------ life */
oc_store *oc_store_new(const char *directory)
{
    oc_store *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->dir = xstrdup(directory ? directory : "");
    s->index = json_object();
    s->infos = json_object();
    return s;
}

void oc_store_free(oc_store *s)
{
    if (!s) return;
    flush_hot(s);
    free(s->hot.buf);
    json_decref(s->pc.arr);
    for (int i = 0; i < s->ns; i++) {
        sess *r = &s->ss[i];
        free(r->id); free(r->rename);
        ix_drop(r);
        json_decref(r->info); json_decref(r->transcript); json_decref(r->pending);
        json_decref(r->perms); json_decref(r->forms); json_decref(r->replay);
    }
    free(s->ss);
    for (int c = 0; c < OC_CAT_COUNT; c++) json_decref(s->cat[c]);
    json_decref(s->index); json_decref(s->infos); json_decref(s->projects); json_decref(s->global_forms);
    free(s->q); free(s->dir);
    free(s);
}
#endif /* OC_BLOOD */
