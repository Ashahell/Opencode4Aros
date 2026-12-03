/* h2run.c - runs one task with a Harness² tree on an OpenCode server (the "oc" substrate's
 * workspace_agents_md install, done through the server instead of a local checkout):
 *
 *   h2run BASE PASSWORD TREE WORKSPACE TASK [out=FILE] [secs=N] [slots=FILE] [title=T]
 *         [obs=N] [max=N] [args=N]
 *
 *   1. reads and validates TREE (a directory on this machine);
 *   2. renders it (AGENTS.md, .opencode/skills, .opencode/agent, scripts, .opencode/plugin) and
 *      writes each file below WORKSPACE (an absolute directory on the server's machine);
 *   3. opens a session located in WORKSPACE and sends TASK as its prompt;
 *   4. waits (secs, default 600) until the session goes idle after the reply;
 *   5. writes the trajectory in the shared grammar to out (default: standard output).
 *
 * Exit: 0 done, 5 timed out, 10 bad tree or arguments, 20 server error.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_oc.h"
#include "h2_tree.h"
#include "oc_net.h"
#include "oc_rt.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/dos.h>
#define nap(ms) Delay((ms) / 20)
#else
#include <unistd.h>
#define nap(ms) usleep((ms) * 1000)
#endif

static const char *opt(int argc, char **argv, const char *key, const char *dflt)
{
    size_t n = strlen(key);
    for (int i = 6; i < argc; i++)
        if (!strncmp(argv[i], key, n) && argv[i][n] == '=') return argv[i] + n + 1;
    return dflt;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, len = 0, r;
    char *p = malloc(cap);
    while (p && (r = fread(p + len, 1, cap - len - 1, f)) > 0) {
        len += r;
        if (len + 1 >= cap) { char *q = realloc(p, cap *= 2); if (!q) { free(p); p = NULL; } else p = q; }
    }
    fclose(f);
    if (p) p[len] = 0;
    return p;
}

/* a 2xx JSON answer, or NULL with the reason printed */
static json_t *call(oc_net *n, const char *method, const char *path, const char *ctype, const char *body, size_t len)
{
    oc_net_reply *r = oc_net_call(n, method, path, NULL, ctype, body, len);
    if (!r) { fprintf(stderr, "h2run: %s %s: out of memory\n", method, path); return NULL; }
    json_t *j = NULL;
    if (r->err || r->status < 200 || r->status > 299)
        fprintf(stderr, "h2run: %s %s: %s %ld %.300s\n", method, path, r->err ? r->error : "HTTP", r->status, r->body ? r->body : "");
    else {
        j = r->len ? json_loadb(r->body, r->len, JSON_DECODE_ANY, NULL) : json_null();
        if (!j) fprintf(stderr, "h2run: %s %s: reply is not JSON\n", method, path);
    }
    oc_net_reply_free(r);
    return j;
}

static json_t *call_json(oc_net *n, const char *method, const char *path, json_t *body)
{
    char *b = json_dumps(body, JSON_COMPACT);
    json_t *j = call(n, method, path, "application/json", b, b ? strlen(b) : 0);
    free(b);
    return j;
}

/* the session's messages, oldest first (the newest 200) */
static json_t *messages(oc_net *n, const char *sid)
{
    oc_buf q = { 0 };
    int first = 1;
    oc_buf_put(&q, "/api/session/");
    oc_buf_put_escaped(&q, sid);
    oc_buf_put(&q, "/message");
    oc_buf_query(&q, &first, "limit", "200");
    oc_buf_query(&q, &first, "order", "desc");
    json_t *j = call(n, "GET", q.p, NULL, NULL, 0);
    oc_buf_free(&q);
    json_t *d = json_is_array(j) ? j : json_object_get(j, "data");
    json_t *out = json_array();
    for (size_t i = json_array_size(d); i-- > 0;) json_array_append(out, json_array_get(d, i));
    json_decref(j);
    return out;
}

/* idle after the last user message */
static int finished(const json_t *ms)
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

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: h2run BASE PASSWORD TREE WORKSPACE TASK [out=FILE] [secs=N] [slots=FILE] "
                        "[title=T] [obs=N] [max=N] [args=N]\n");
        return 10;
    }
    const char *base = argv[1], *pw = argv[2], *tdir = argv[3], *ws = argv[4], *task = argv[5];
    const char *out = opt(argc, argv, "out", NULL), *slotf = opt(argc, argv, "slots", NULL);
    long secs = atol(opt(argc, argv, "secs", "600"));
    long obs = atol(opt(argc, argv, "obs", "2000")), maxc = atol(opt(argc, argv, "max", "100000"));
    long args = atol(opt(argc, argv, "args", "400"));
    const char *title = opt(argc, argv, "title", "Harness2 task");
    if (ws[0] != '/') { fprintf(stderr, "h2run: WORKSPACE must be absolute on the server: %s\n", ws); return 10; }

    /* 1. the tree */
    json_t *rejected = json_array();
    json_t *tree = h2_read_tree(&h2_opencode_surface, tdir, rejected);
    if (!tree) { fprintf(stderr, "h2run: cannot read %s\n", tdir); return 10; }
    if (json_array_size(rejected)) {
        char *r = json_dumps(rejected, JSON_COMPACT);
        fprintf(stderr, "h2run: off the surface, ignored: %s\n", r);
        free(r);
    }
    char *err = NULL;
    json_t *census = h2_validate(&h2_opencode_surface, tree, 1, 0, &err);
    if (!census) { fprintf(stderr, "h2run: invalid tree: %s\n", err ? err : "?"); return 10; }
    json_t *slots = NULL;
    if (slotf) {
        char *s = slurp(slotf);
        slots = s ? json_loads(s, 0, NULL) : NULL;
        free(s);
        if (!json_is_object(slots)) { fprintf(stderr, "h2run: slots %s is not a JSON object\n", slotf); return 10; }
    }

    /* 2. the workspace */
    json_t *files = h2_render_workspace(tree, slots);
    oc_net_cfg c = { .base = base, .user = "opencode", .password = pw, .request_timeout_ms = 60000 };
    oc_net *n = oc_net_new(&c);
    if (!n || oc_net_start(n)) { fprintf(stderr, "h2run: network task did not start\n"); return 20; }
    int rc = 20;
    const char *rel;
    json_t *v;
    char sid[128] = "";
    json_object_foreach(files, rel, v) {
        oc_buf q = { 0 }, p = { 0 };
        int first = 1;
        oc_buf_put(&p, ws);
        if (ws[strlen(ws) - 1] != '/') oc_buf_put(&p, "/");
        oc_buf_put(&p, rel);
        oc_buf_put(&q, "/api/experimental/fs/write");
        oc_buf_query(&q, &first, "path", p.p);
        json_t *j = call(n, "POST", q.p, "application/octet-stream", json_string_value(v), json_string_length(v));
        oc_buf_free(&q);
        oc_buf_free(&p);
        if (!j) goto done;
        json_decref(j);
    }
    printf("h2run: %zu files in %s (%ld always-on chars, %ld skills, %ld subagents, %ld scripts, %ld plugins)\n",
           json_object_size(files), ws, (long)json_integer_value(json_object_get(census, "always_on_chars")),
           (long)json_integer_value(json_object_get(census, "skills")), (long)json_integer_value(json_object_get(census, "sub_agents")),
           (long)json_integer_value(json_object_get(census, "scripts")), (long)json_integer_value(json_object_get(census, "plugins")));

    /* 3. the session and the task */
    json_t *b = json_pack("{s:s,s:{s:s}}", "title", title, "location", "directory", ws);
    json_t *s = call_json(n, "POST", "/api/session", b);
    json_decref(b);
    const char *id = json_string_value(json_object_get(s, "id"));
    if (!id) id = json_string_value(json_object_get(json_object_get(s, "data"), "id"));
    if (!id) { fprintf(stderr, "h2run: no session id\n"); json_decref(s); goto done; }
    snprintf(sid, sizeof sid, "%s", id);
    json_decref(s);
    printf("h2run: session %s\n", sid);
    fflush(stdout);
    oc_buf q = { 0 };
    oc_buf_put(&q, "/api/session/");
    oc_buf_put_escaped(&q, sid);
    oc_buf_put(&q, "/prompt");
    b = json_pack("{s:s}", "text", task);
    json_t *j = call_json(n, "POST", q.p, b);
    json_decref(b);
    oc_buf_free(&q);
    if (!j) goto done;
    json_decref(j);

    /* 4. wait */
    int64_t until = oc_now_ms() + secs * 1000;
    json_t *ms = NULL;
    int ok = 0;
    for (;;) {
        json_decref(ms);
        ms = messages(n, sid);
        if (finished(ms)) { ok = 1; break; }
        if (oc_now_ms() >= until) break;
        nap(1000);
    }

    /* 5. the trajectory */
    char *t = h2_render_messages(ms, obs, maxc, args);
    FILE *f = out ? fopen(out, "w") : stdout;
    if (f) {
        fputs(t, f);
        fputs("\n", f);
        if (out) fclose(f);
        else fflush(stdout);
    } else fprintf(stderr, "h2run: cannot write %s\n", out);
    printf("h2run: %s, %zu messages, %ld trajectory chars%s%s\n", ok ? "idle" : "timed out", json_array_size(ms),
           h2_chars(t), out ? " -> " : "", out ? out : "");
    free(t);
    json_decref(ms);
    rc = ok ? 0 : 5;
done:
    oc_net_stop(n);
    oc_net_free(n);
    json_decref(files);
    json_decref(census);
    json_decref(slots);
    json_decref(tree);
    json_decref(rejected);
    free(err);
    return rc;
}
