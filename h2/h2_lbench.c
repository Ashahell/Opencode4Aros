/* h2_lbench.c - see h2_lbench.h. */
#include "h2_lbench.h"
#include "h2_oc.h"
#include "h2_proposer.h"
#include "h2_srv.h"
#include "h2_tree.h"
#include "h2_util.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int h2_lbench_load(h2_lbench *b, const char *text, char **err)
{
    json_error_t je;
    b->doc = json_loads(text, 0, &je);
    if (!json_is_object(b->doc)) {
        h2_sb e = { 0 };
        h2_sb_printf(&e, "bench: not a JSON object (%s)", je.text);
        *err = h2_sb_take(&e);
        return -1;
    }
    if (!json_array_size(json_object_get(b->doc, "tasks"))) { *err = strdup("bench: no tasks"); return -1; }
    return h2_bench_from_json(&b->bp, json_object_get(b->doc, "prompts"), err);
}

void h2_lbench_free(h2_lbench *b)
{
    h2_bench_free(&b->bp);
    json_decref(b->doc);
    b->doc = NULL;
}

const json_t *h2_lbench_task(const h2_lbench *b, const char *id)
{
    size_t i;
    json_t *t;
    json_array_foreach(json_object_get(b->doc, "tasks"), i, t)
        if (!strcmp(json_string_value(json_object_get(t, "id")) ? json_string_value(json_object_get(t, "id")) : "", id)) return t;
    return NULL;
}

/* run ids hold '/'; a file or directory name gets "__" */
static char *safe(const char *run_id)
{
    h2_sb s = { 0 };
    for (const char *p = run_id; *p; p++) {
        if (*p == '/') h2_sb_put(&s, "__");
        else if (*p == ':' || *p == ' ') h2_sb_put(&s, "_");
        else h2_sb_putn(&s, p, 1);
    }
    return h2_sb_take(&s);
}

static char *cache_path(const h2_lbench *b, const char *run_id)
{
    if (!b->runs_dir) return NULL;
    char *s = safe(run_id);
    h2_sb p = { 0 };
    h2_sb_printf(&p, "%s/%s.json", b->runs_dir, s);
    free(s);
    return h2_sb_take(&p);
}

static json_t *dead(const char *label, const char *run_id, const char *ws, const char *error)
{
    h2_sb t = { 0 };
    h2_sb_printf(&t, "RuntimeError: %s", error);
    json_t *r = json_pack("{s:s,s:s,s:s,s:b,s:b,s:s,s:s,s:f,s:f}", "label", label, "run_id", run_id, "workspace",
                          ws ? ws : "", "ok", 0, "delivered", 0, "error", error, "trajectory_error", h2_sb_take(&t),
                          "cost_usd", 0.0, "wall_s", 0.0);
    free(t.p);
    return r;
}

static double cost_of(const json_t *ms)
{
    double c = 0;
    size_t i;
    json_t *m;
    json_array_foreach(ms, i, m) {
        const char *ty = json_string_value(json_object_get(m, "type"));
        if (ty && !strcmp(ty, "assistant") && json_is_number(json_object_get(m, "cost")))
            c += json_number_value(json_object_get(m, "cost"));
    }
    return c;
}

/* Run the isolation script (lock or open) in the workspace; 0, or -1 when it failed. */
static int isolate(h2_lbench *b, const char *ws, const char *what)
{
    if (!b->isolate) return 0;
    h2_sb c = { 0 };
    char *out = NULL;
    h2_sb_printf(&c, "sh '%s' %s '%s'", b->isolate, what, ws);
    int ex = h2_srv_shell(b->n, ws, h2_sb_take(&c), 120, &out);
    if (ex) fprintf(stderr, "h2: isolate %s: exit %d: %.300s\n", what, ex, out ? out : "");
    free(c.p);
    free(out);
    return ex ? -1 : 0;
}

json_t *h2_lbench_execute(h2_lbench *b, const char *task_id, const char *label, const json_t *tree,
                          const char *run_id)
{
    const json_t *task = h2_lbench_task(b, task_id);
    if (!task) return dead(label, run_id, NULL, "unknown task");
    if (!tree) tree = b->base_tree;
    const char *setup = json_string_value(json_object_get(task, "setup"));
    const char *prompt = json_string_value(json_object_get(task, "prompt"));
    json_t *files = json_object();
    json_object_update(files, json_object_get(task, "source"));
    json_t *rendered = h2_render_workspace(tree, NULL);
    json_object_update(files, rendered);
    json_decref(rendered);
    /* what the rollout is made from: the prompt, the setup, the model, the source and the harness */
    char *inputs = h2_call_key("rollout", prompt, setup, b->model, files);

    char *cp = cache_path(b, run_id);
    if (cp) {
        FILE *f = fopen(cp, "rb");
        if (f) {
            fclose(f);
            json_t *r = json_load_file(cp, 0, NULL);
            /* a record from before "inputs" was kept has nothing to compare and is reused */
            const char *had = json_string_value(json_object_get(r, "inputs"));
            int same = !had || (inputs && !strcmp(had, inputs));
            if (json_is_object(r) && json_is_true(json_object_get(r, "delivered")) && same) {
                json_object_set_new(r, "label", json_string(label));
                free(cp);
                free(inputs);
                json_decref(files);
                return r;
            }
            if (!same) fprintf(stderr, "h2: %s: its task or harness changed, so it runs again\n", run_id);
            json_decref(r);
        }
    }

    /* a fresh workspace: workroot/runs/<run id>.<time> */
    char *s = safe(run_id);
    h2_sb wsb = { 0 };
    h2_sb_printf(&wsb, "%s/runs/%s.%ld", b->workroot, s, (long)time(NULL));
    free(s);
    const char *ws = h2_sb_take(&wsb);

    /* the reference permission fence: this workspace only */
    h2_sb all = { 0 };
    h2_sb_printf(&all, "%s/**", ws);
    json_t *oc = json_pack("{s:s,s:{s:{s:s,s:s,s:s}}}", "$schema", "https://opencode.ai/config.json", "permission",
                           "external_directory", "*", "deny", ws, "allow", h2_sb_take(&all), "allow");
    char *ocs = json_dumps(oc, JSON_INDENT(2));
    json_object_set_new(files, "opencode.json", json_string(ocs));
    free(ocs);
    json_decref(oc);
    free(all.p);

    json_t *r = NULL;
    const char *rel;
    json_t *v;
    json_object_foreach(files, rel, v)
        if (h2_srv_write(b->n, ws, rel, json_string_value(v), json_string_length(v))) {
            r = dead(label, run_id, ws, "could not write the workspace");
            break;
        }
    json_decref(files);
    int locked = !r && b->isolate;
    if (locked && isolate(b, ws, "lock")) r = dead(label, run_id, ws, "could not isolate the workspace");
    /* the task's setup command (e.g. unpack a repository snapshot), in a shell in the workspace */
    if (!r && setup && *setup) {
        char *out = NULL;
        int ex = h2_srv_shell(b->n, ws, setup, b->check_secs > 0 ? b->check_secs : 600, &out);
        if (ex != 0) {
            h2_sb e = { 0 };
            h2_sb_printf(&e, "setup exited %d: %.300s", ex, out ? out : "");
            r = dead(label, run_id, ws, h2_sb_take(&e));
            free(e.p);
        }
        free(out);
    }
    char *proj = r ? NULL : h2_srv_project_dir(b->n, ws);
    if (!r && (!proj || strcmp(proj, ws))) {
        h2_sb e = { 0 };
        h2_sb_printf(&e, "workspace %s is inside the project %s, so it is not isolated", ws, proj ? proj : "?");
        r = dead(label, run_id, ws, h2_sb_take(&e));
        free(e.p);
    }
    free(proj);
    char *sid = r ? NULL : h2_srv_session(b->n, ws, run_id, b->model);
    if (!r && !sid) r = dead(label, run_id, ws, "no session");
    if (!r && h2_srv_prompt(b->n, sid, prompt)) r = dead(label, run_id, ws, "prompt refused");
    if (!r) {
        int64_t t0 = oc_now_ms();
        json_t *ms = NULL;
        int idle = h2_srv_wait(b->n, sid, b->secs > 0 ? b->secs : 600, &ms);
        double wall = (double)(oc_now_ms() - t0) / 1000.0;
        char *traj = h2_render_messages(ms, b->obs > 0 ? b->obs : 2000, b->maxc > 0 ? b->maxc : 100000,
                                        b->args > 0 ? b->args : 400);
        if (!idle) {        /* the proposer reads the trajectory, not "error" */
            h2_sb t = { 0 };
            h2_sb_printf(&t, "%s%s[ERROR] timed out after %lds; the session was still running", traj ? traj : "",
                         traj && *traj ? "\n" : "", b->secs > 0 ? b->secs : 600);
            free(traj);
            traj = strdup(h2_sb_take(&t));
            free(t.p);
        }
        const char *drel = json_string_value(json_object_get(task, "deliverable"));
        size_t dl = 0;
        char *d = h2_srv_read(b->n, ws, drel ? drel : "answer.md", &dl);
        char *ds = h2_strip(d ? d : "");
        r = json_pack("{s:s,s:s,s:s,s:s,s:b,s:b,s:s,s:s,s:s,s:f,s:f}", "label", label, "run_id", run_id, "workspace", ws,
                      "session", sid, "ok", 1, "delivered", *ds != 0, "error", idle ? "" : "timed out", "trajectory", traj,
                      "deliverable", d ? d : "", "cost_usd", cost_of(ms), "wall_s", wall);
        if (!json_is_object(r)) r = dead(label, run_id, ws, "the reply was not UTF-8");
        free(ds);
        free(d);
        free(traj);
        json_decref(ms);
    }
    free(sid);
    if (locked) isolate(b, ws, "open");
    if (inputs) json_object_set_new(r, "inputs", json_string(inputs));
    free(inputs);
    /* only a delivered run is kept: a session the provider refused (quota, outage) is retried */
    if (cp && json_is_true(json_object_get(r, "delivered"))) json_dump_file(r, cp, JSON_INDENT(1));
    free(cp);
    free((char *)ws);
    return r;
}

json_t *h2_lbench_score(h2_lbench *b, const char *task_id, const json_t *run)
{
    const json_t *task = h2_lbench_task(b, task_id);
    const char *ws = json_string_value(json_object_get(run, "workspace"));
    if (!task || !ws || !*ws) return NULL;
    json_t *checks = json_array(), *c;
    int passed = 0, ran = 0;
    size_t i;
    json_array_foreach(json_object_get(task, "checks"), i, c) {
        const char *cmd = json_string_value(json_object_get(c, "cmd"));
        char *out = NULL;
        int ex = cmd ? h2_srv_shell(b->n, ws, cmd, b->check_secs > 0 ? b->check_secs : 120, &out) : -1;
        ran += ex >= 0;
        passed += ex == 0;
        json_t *o = json_string(out ? out : "");
        json_array_append_new(checks, json_pack("{s:O?,s:i,s:b,s:o}", "name", json_object_get(c, "name"), "exit", ex,
                                                "pass", ex == 0, "output", o ? o : json_string("")));
        free(out);
    }
    if (!ran) { json_decref(checks); return NULL; }
    long n = (long)json_array_size(checks);
    return json_pack("{s:i,s:I,s:b,s:o}", "n_passed", passed, "n_criteria", (json_int_t)n, "all_pass", passed == n,
                     "checks", checks);
}
