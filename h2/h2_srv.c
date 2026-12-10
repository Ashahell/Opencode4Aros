/* h2_srv.c - see h2_srv.h. */
#include "h2_srv.h"
#include "oc_rt.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/dos.h>
void h2_nap(long ms) { Delay(ms / 20 > 0 ? ms / 20 : 1); }
#else
#include <unistd.h>
void h2_nap(long ms) { usleep((useconds_t)ms * 1000); }
#endif

json_t *h2_srv_call(oc_net *n, const char *method, const char *path, const char *ctype,
                    const void *body, size_t len, long *status)
{
    oc_net_reply *r = oc_net_call(n, method, path, NULL, ctype, body, len);
    if (status) *status = r ? r->status : 0;
    if (!r) { fprintf(stderr, "h2: %s %s: out of memory\n", method, path); return NULL; }
    json_t *j = NULL;
    if (r->err || r->status < 200 || r->status > 299)
        fprintf(stderr, "h2: %s %s: %s %ld %.300s\n", method, path, r->err ? r->error : "HTTP", r->status, r->body ? r->body : "");
    else {
        j = r->len ? json_loadb(r->body, r->len, JSON_DECODE_ANY, NULL) : json_null();
        if (!j) fprintf(stderr, "h2: %s %s: reply is not JSON\n", method, path);
    }
    oc_net_reply_free(r);
    return j;
}

static char *join(const char *ws, const char *rel)
{
    oc_buf p = { 0 };
    oc_buf_put(&p, ws);
    if (*ws && ws[strlen(ws) - 1] != '/') oc_buf_put(&p, "/");
    oc_buf_put(&p, rel);
    return p.p;
}

int h2_srv_write(oc_net *n, const char *ws, const char *rel, const char *text, size_t len)
{
    char *p = join(ws, rel);
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/experimental/fs/write");
    oc_buf_query(&q, &first, "path", p);
    json_t *j = h2_srv_call(n, "POST", q.p, "application/octet-stream", text, len, NULL);
    oc_buf_free(&q);
    free(p);
    json_decref(j);
    return j ? 0 : -1;
}

/* rel with each segment escaped, '/' kept */
static void put_rel(oc_buf *q, const char *rel)
{
    while (*rel) {
        size_t l = strcspn(rel, "/");
        char *seg = strndup(rel, l);
        oc_buf_put_escaped(q, seg);
        free(seg);
        rel += l;
        if (*rel == '/') { oc_buf_put(q, "/"); rel++; }
    }
}

char *h2_srv_read(oc_net *n, const char *ws, const char *rel, size_t *len)
{
    return h2_srv_read_status(n, ws, rel, len, NULL);
}

char *h2_srv_read_status(oc_net *n, const char *ws, const char *rel, size_t *len, long *status)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/fs/read/");
    put_rel(&q, rel);
    oc_buf_query(&q, &first, "location[directory]", ws);
    oc_net_reply *r = oc_net_call(n, "GET", q.p, NULL, NULL, NULL, 0);
    oc_buf_free(&q);
    char *out = NULL;
    if (status) *status = r && !r->err ? r->status : 0;
    if (r && !r->err && r->status >= 200 && r->status <= 299) {
        out = malloc(r->len + 1);
        if (out) { memcpy(out, r->body ? r->body : "", r->len); out[r->len] = 0; if (len) *len = r->len; }
    }
    oc_net_reply_free(r);
    return out;
}

static int list(oc_net *n, const char *ws, const char *dir, const char *root, json_t *out, int depth)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/fs/list");
    oc_buf_query(&q, &first, "location[directory]", ws);
    oc_buf_query(&q, &first, "path", dir);
    long st = 0;
    json_t *j = h2_srv_call(n, "GET", q.p, NULL, NULL, 0, &st);
    oc_buf_free(&q);
    if (!j) return -1;
    size_t i;
    json_t *e;
    size_t rl = strlen(root);
    json_array_foreach(json_object_get(j, "data"), i, e) {
        const char *p = json_string_value(json_object_get(e, "path"));
        const char *t = json_string_value(json_object_get(e, "type"));
        if (!p || !t) continue;
        /* the path is relative to the location; keep what is below root */
        const char *rel = !strncmp(p, root, rl) && p[rl] == '/' ? p + rl + 1 : p;
        if (!strcmp(t, "directory")) { if (depth < 16) list(n, ws, p, root, out, depth + 1); continue; }
        size_t len = 0;
        char *body = h2_srv_read(n, ws, p, &len);
        json_t *v = body ? json_stringn(body, len) : NULL;     /* NULL: not UTF-8 */
        if (body) json_object_set_new(out, rel, v ? v : json_string(""));
        free(body);
    }
    json_decref(j);
    return 0;
}

json_t *h2_srv_files(oc_net *n, const char *ws, const char *dir)
{
    json_t *out = json_object();
    if (list(n, ws, dir, dir, out, 0)) { json_decref(out); return NULL; }
    return out;
}

char *h2_srv_project_dir(oc_net *n, const char *ws)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/location");
    oc_buf_query(&q, &first, "location[directory]", ws);
    json_t *j = h2_srv_call(n, "GET", q.p, NULL, NULL, 0, NULL);
    oc_buf_free(&q);
    const char *d = json_string_value(json_object_get(json_object_get(j, "project"), "directory"));
    char *r = d ? strdup(d) : NULL;
    json_decref(j);
    return r;
}

char *h2_srv_session(oc_net *n, const char *ws, const char *title, const char *model)
{
    json_t *b = json_pack("{s:s,s:{s:s}}", "title", title, "location", "directory", ws);
    const char *slash = model ? strchr(model, '/') : NULL;
    if (slash && slash > model && slash[1])
        json_object_set_new(b, "model", json_pack("{s:s%,s:s}", "providerID", model, (size_t)(slash - model), "id", slash + 1));
    char *body = json_dumps(b, JSON_COMPACT);
    json_decref(b);
    json_t *s = h2_srv_call(n, "POST", "/api/session", "application/json", body, body ? strlen(body) : 0, NULL);
    free(body);
    const char *id = json_string_value(json_object_get(s, "id"));
    if (!id) id = json_string_value(json_object_get(json_object_get(s, "data"), "id"));
    char *r = id ? strdup(id) : NULL;
    json_decref(s);
    return r;
}

int h2_srv_prompt(oc_net *n, const char *sid, const char *text)
{
    oc_buf q = { 0 };
    oc_buf_put(&q, "/api/session/");
    oc_buf_put_escaped(&q, sid);
    oc_buf_put(&q, "/prompt");
    json_t *b = json_pack("{s:s}", "text", text);
    char *body = json_dumps(b, JSON_COMPACT);
    json_decref(b);
    json_t *j = h2_srv_call(n, "POST", q.p, "application/json", body, body ? strlen(body) : 0, NULL);
    free(body);
    oc_buf_free(&q);
    json_decref(j);
    return j ? 0 : -1;
}

json_t *h2_srv_messages(oc_net *n, const char *sid)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/session/");
    oc_buf_put_escaped(&q, sid);
    oc_buf_put(&q, "/message");
    oc_buf_query(&q, &first, "limit", "200");
    oc_buf_query(&q, &first, "order", "desc");
    json_t *j = h2_srv_call(n, "GET", q.p, NULL, NULL, 0, NULL);
    oc_buf_free(&q);
    json_t *d = json_is_array(j) ? j : json_object_get(j, "data");
    json_t *out = json_array();
    for (size_t i = json_array_size(d); i-- > 0;) json_array_append(out, json_array_get(d, i));
    json_decref(j);
    return out;
}

int h2_srv_finished(const json_t *ms)
{
    size_t i, user = 0;
    int seen = 0;
    json_t *m;
    json_array_foreach(ms, i, m) {
        const char *t = json_string_value(json_object_get(m, "type"));
        if (t && !strcmp(t, "user")) { user = i; seen = 1; }
    }
    json_array_foreach(ms, i, m) {
        const char *t = json_string_value(json_object_get(m, "type"));
        if (seen && i > user && t && !strcmp(t, "idle")) return 1;
    }
    return 0;
}

int h2_srv_wait(oc_net *n, const char *sid, long secs, json_t **out)
{
    int64_t until = oc_now_ms() + secs * 1000;
    json_t *ms = NULL;
    int ok = 0;
    for (;;) {
        json_decref(ms);
        ms = h2_srv_messages(n, sid);
        if (h2_srv_finished(ms)) { ok = 1; break; }
        if (oc_now_ms() >= until) break;
        h2_nap(1000);
    }
    if (out) *out = ms;
    else json_decref(ms);
    return ok;
}

int h2_srv_shell(oc_net *n, const char *ws, const char *command, long secs, char **output)
{
    if (output) *output = NULL;
    char *sid = h2_srv_session(n, ws, "check", NULL);
    if (!sid) return -1;
    oc_buf q = { 0 };
    oc_buf_put(&q, "/api/session/");
    oc_buf_put_escaped(&q, sid);
    oc_buf_put(&q, "/shell");
    json_t *b = json_pack("{s:s}", "command", command);
    char *body = json_dumps(b, JSON_COMPACT);
    json_decref(b);
    json_t *j = h2_srv_call(n, "POST", q.p, "application/json", body, body ? strlen(body) : 0, NULL);
    free(body);
    oc_buf_free(&q);
    int rc = -1;
    if (j) {
        int64_t until = oc_now_ms() + secs * 1000;
        for (int done = 0; !done;) {
            json_t *ms = h2_srv_messages(n, sid), *m;
            size_t i;
            json_array_foreach(ms, i, m) {
                const char *st = json_string_value(json_object_get(m, "status"));
                if (strcmp(json_string_value(json_object_get(m, "type")) ? json_string_value(json_object_get(m, "type")) : "", "shell") ||
                    !st || !strcmp(st, "running"))
                    continue;
                json_t *ex = json_object_get(m, "exit");
                rc = json_is_number(ex) ? (int)json_number_value(ex) : 255;
                if (output) {
                    const char *o = json_string_value(json_object_get(json_object_get(m, "output"), "output"));
                    *output = strdup(o ? o : "");
                }
                done = 1;
            }
            json_decref(ms);
            if (!done && oc_now_ms() >= until) break;
            if (!done) h2_nap(500);
        }
    }
    json_decref(j);
    free(sid);
    return rc;
}
