/* h2run.c - runs one task with a Harness² tree on an OpenCode server (the "oc" substrate's
 * workspace_agents_md install, done through the server instead of a local checkout):
 *
 *   h2run BASE PASSWORD TREE WORKSPACE TASK [out=FILE] [secs=N] [slots=FILE] [title=T]
 *         [obs=N] [max=N] [args=N] [model=PROVIDER/MODEL] [keep=1]
 *
 *   1. reads and validates TREE (a directory on this machine);
 *   2. renders it (AGENTS.md, .opencode/skills, .opencode/agent, scripts, .opencode/plugin, and
 *      an opencode.json fencing the session to WORKSPACE) and installs it below WORKSPACE (an
 *      absolute directory on the server's machine), guarded (h2_guard.h): WORKSPACE inside a
 *      git project but not its root is refused, and so is any file that would replace different
 *      content already there; either way nothing is written. To run against a repository, use
 *      tools/h2/h2dispatch.sh: a clone in a fresh workspace, a sandboxed server, a patch back;
 *   3. opens a session located in WORKSPACE and sends TASK as its prompt;
 *   4. waits (secs, default 600) until the session goes idle after the reply with no background
 *      job still open (a background shell or subagent resumes the session when it finishes);
 *   5. writes the whole trajectory in the shared grammar to out (default: standard output);
 *   6. removes the files step 2 created (not keep=1), also after a timeout or a server error.
 *
 * Exit: 0 done, 5 timed out, 10 bad tree or arguments or refused install, 20 server error.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_oc.h"
#include "h2_guard.h"
#include "h2_srv.h"
#include "h2_tree.h"
#include "oc_net.h"
#include "oc_rt.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: h2run BASE PASSWORD TREE WORKSPACE TASK [out=FILE] [secs=N] [slots=FILE] "
                        "[title=T] [obs=N] [max=N] [args=N] [model=PROVIDER/MODEL] [keep=1]\n");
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

    /* 2. the workspace, guarded */
    json_t *files = h2_render_workspace(tree, slots);
    if (!json_object_get(files, "opencode.json")) {
        char *fence = h2_fence_config(ws);
        json_object_set_new(files, "opencode.json", json_string(fence ? fence : "{}"));
        free(fence);
    }
    int keep = atoi(opt(argc, argv, "keep", "0")) != 0;
    oc_net_cfg c = { .base = base, .user = "opencode", .password = pw, .request_timeout_ms = 60000 };
    oc_net *n = oc_net_new(&c);
    if (!n || oc_net_start(n)) { fprintf(stderr, "h2run: network task did not start\n"); return 20; }
    int rc = 20;
    const char *rel;
    json_t *v;
    char sid[128] = "";
    json_t *existing = json_object(), *created = NULL;
    char *proj = h2_srv_project_dir(n, ws);
    if (!proj || strcmp(proj, ws)) {
        fprintf(stderr, "h2run: refused: workspace %s is inside the project %s; use its root or a directory "
                        "outside any git repository\n", ws, proj ? proj : "(unknown)");
        free(proj);
        rc = 10;
        goto done;
    }
    free(proj);
    json_object_foreach(files, rel, v) {
        if (!h2_rel_safe(rel)) continue;                /* h2_collisions reports it */
        long st = 0;
        size_t len = 0;
        char *was = h2_srv_read_status(n, ws, rel, &len, &st);
        if (was) {
            json_t *t = json_stringn(was, len);
            json_object_set_new(existing, rel, t ? t : json_string("\x01(not UTF-8)"));
        } else if (st != 404) {
            fprintf(stderr, "h2run: cannot tell whether %s/%s exists (HTTP %ld)\n", ws, rel, st);
            free(was);
            goto done;
        }
        free(was);
    }
    json_t *coll = h2_collisions(files, existing);
    if (json_array_size(coll)) {
        size_t i;
        json_array_foreach(coll, i, v)
            fprintf(stderr, "h2run: refused: %s/%s exists with other content (or leaves the workspace)\n", ws,
                    json_string_value(v));
        fprintf(stderr, "h2run: nothing written; install into a fresh directory (tools/h2/h2dispatch.sh stages one)\n");
        json_decref(coll);
        rc = 10;
        goto done;
    }
    json_decref(coll);
    created = h2_created(files, existing);
    json_object_foreach(files, rel, v)
        if (!json_object_get(existing, rel) && h2_srv_write(n, ws, rel, json_string_value(v), json_string_length(v)))
            goto done;
    printf("h2run: %zu files in %s (%ld always-on chars, %ld skills, %ld subagents, %ld scripts, %ld plugins)\n",
           json_object_size(files), ws, (long)json_integer_value(json_object_get(census, "always_on_chars")),
           (long)json_integer_value(json_object_get(census, "skills")), (long)json_integer_value(json_object_get(census, "sub_agents")),
           (long)json_integer_value(json_object_get(census, "scripts")), (long)json_integer_value(json_object_get(census, "plugins")));

    /* 3. the session and the task */
    char *id = h2_srv_session(n, ws, title, opt(argc, argv, "model", NULL));
    if (!id) { fprintf(stderr, "h2run: no session\n"); goto done; }
    snprintf(sid, sizeof sid, "%s", id);
    free(id);
    printf("h2run: session %s\n", sid);
    fflush(stdout);
    if (h2_srv_prompt(n, sid, task)) goto done;

    /* 4. wait */
    json_t *ms = NULL;
    int ok = h2_srv_wait(n, sid, secs, &ms);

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
    if (created && json_array_size(created)) {
        if (keep) printf("h2run: keep=1, the %zu installed files stay in %s\n", json_array_size(created), ws);
        else {
            char *cmd = h2_cleanup_command(created);
            int x = h2_srv_shell(n, ws, cmd, 60, NULL);
            if (x == 0) printf("h2run: removed the %zu installed files from %s\n", json_array_size(created), ws);
            else {
                fprintf(stderr, "h2run: cleanup did not finish (%d); remove by hand in %s: %s\n", x, ws, cmd);
                if (rc == 0) rc = 20;
            }
            free(cmd);
        }
    }
    json_decref(created);
    json_decref(existing);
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
