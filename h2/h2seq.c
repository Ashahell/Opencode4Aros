/* h2seq.c - Harness² end to end on a local benchmark through an OpenCode server: for each task,
 * k shared base rollouts, the sequential recursion (k rounds of INV, DOM and a composition),
 * selection among the finals c1..ck, and the judge on the chosen run.
 *
 *   h2seq BASE PASSWORD BENCH.json BASETREE WORKROOT OUTDIR [task=ID] [k=2] [model=P/M]
 *         [pmodel=P/M] [secs=600] [psecs=3600] [steps=120] [audit=DIR] [subagents=0|1]
 *         [checksecs=120] [library=DIR] [domain=NAME] [isolate=PATH]
 *
 * isolate=PATH is h2isolate.sh on the server's machine: it hides the other workspaces and empties
 * the shared temporary directories while a rollout runs.
 * library=DIR keeps the improvement library: before each task the proposer reads the earlier
 * tasks' adopted harnesses and lessons in DIR/<domain>, and after selection the adopted
 * harness and a distilled lesson are added. checksecs limits each judge check and setup.
 * BENCH.json (see h2_lbench.h) and BASETREE are on this machine; WORKROOT is an absolute
 * directory on the server's machine outside any git project. model is the solver, pmodel the
 * proposer and selector (default: model). OUTDIR/<task>/ gets mode.json, selection.json,
 * judge.json and harnesses/<label>/; OUTDIR/runs/ caches the rollouts, so a rerun resumes.
 * The bases are also judged, as a reference the method never sees.
 * Exit: 0 every task selected and judged, 5 some task did not, 10 bad arguments, 20 network.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_lbench.h"
#include "h2_lib.h"
#include "h2_seq.h"
#include "h2_select.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *opt(int argc, char **argv, const char *key, const char *dflt)
{
    size_t n = strlen(key);
    for (int i = 7; i < argc; i++)
        if (!strncmp(argv[i], key, n) && argv[i][n] == '=') return argv[i] + n + 1;
    return dflt;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    h2_sb b = { 0 };
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) h2_sb_putn(&b, buf, n);
    fclose(f);
    return h2_sb_take(&b);
}

static json_t *exec_cb(void *self, const char *label, const json_t *tree, const char *run_id)
{
    h2_lbench *b = self;
    return h2_lbench_execute(b, b->doc ? json_string_value(json_object_get(b->doc, "_task")) : "", label, tree, run_id);
}

static void dump(const char *dir, const char *name, const json_t *j)
{
    h2_sb p = { 0 };
    h2_sb_printf(&p, "%s/%s", dir, name);
    if (json_dump_file(j, h2_sb_take(&p), JSON_INDENT(2))) fprintf(stderr, "h2seq: cannot write %s\n", p.p);
    free(p.p);
}

/* judge_one: a Scored record */
static json_t *judge(h2_lbench *b, const char *task_id, int k, const char *label, const json_t *run, int is_base)
{
    json_t *got = run ? h2_lbench_score(b, task_id, run) : NULL;
    json_t *s = json_pack("{s:s,s:s,s:i,s:s,s:s,s:b}", "task_id", task_id, "mode", "seq", "k", k, "label", label,
                          "run_id", json_string_value(json_object_get(run, "run_id")) ? json_string_value(json_object_get(run, "run_id")) : "",
                          "chosen_is_base", is_base);
    if (!got) {
        json_object_set_new(s, "n_passed", json_null());
        json_object_set_new(s, "n_criteria", json_null());
        json_object_set_new(s, "all_pass", json_false());
        json_object_set_new(s, "raw", json_object());
        json_object_set_new(s, "error", json_string("judge returned nothing"));
        json_object_set_new(s, "frac", json_null());
        json_object_set_new(s, "graded", json_false());
        return s;
    }
    json_int_t np = json_integer_value(json_object_get(got, "n_passed")), nc = json_integer_value(json_object_get(got, "n_criteria"));
    json_object_set_new(s, "n_passed", json_integer(np));
    json_object_set_new(s, "n_criteria", json_integer(nc));
    json_object_set(s, "all_pass", json_object_get(got, "all_pass"));
    json_object_set_new(s, "raw", got);
    json_object_set_new(s, "error", json_string(""));
    json_object_set_new(s, "frac", nc > 0 ? json_real((double)np / (double)nc) : json_null());
    json_object_set_new(s, "graded", json_boolean(nc > 0));
    return s;
}

static int run_task(h2_lbench *b, const h2_channel *ch, h2_lib *lib, const char *domain,
                    const char *task_id, int k, int subagents, const char *outdir)
{
    const json_t *task = h2_lbench_task(b, task_id);
    json_object_set_new(b->doc, "_task", json_string(task_id));
    h2_sb td = { 0 };
    h2_sb_printf(&td, "%s/%s", outdir, task_id);
    h2_mkdirs(h2_sb_take(&td));
    printf("h2seq: task %s, k=%d\n", task_id, k);
    fflush(stdout);

    /* k shared base rollouts (the agg namespace, as schedule.run_task names them) */
    json_t *base = json_array();
    int any = 0;
    for (int i = 1; i <= k; i++) {
        char label[32];
        snprintf(label, sizeof label, "base%d", i);
        h2_sb rid = { 0 };
        h2_sb_printf(&rid, "local-oc-agg%d/%s/%s", k, task_id, label);
        printf("h2seq: rollout %s\n", label);
        fflush(stdout);
        json_t *rv = h2_lbench_execute(b, task_id, label, NULL, h2_sb_take(&rid));
        any |= json_is_true(json_object_get(rv, "ok"));
        json_array_append_new(base, rv);
        free(rid.p);
    }
    if (!any) {
        fprintf(stderr, "h2seq: %s: no base rollout produced anything\n", task_id);
        json_decref(base);
        free(td.p);
        return -1;
    }

    h2_sb ns = { 0 };
    h2_sb_printf(&ns, "local-oc-seq%d", k);
    h2_seq_in in = { .n = b->n, .ch = ch, .bp = &b->bp, .task_id = task_id,
                     .task = json_string_value(json_object_get(task, "prompt")), .source = json_object_get(task, "source"),
                     .leak_globs = json_object_get(b->doc, "leak_globs"), .k = k, .allow_subagents = subagents,
                     .base = base, .base_tree = b->base_tree, .ns = h2_sb_take(&ns),
                     .library = lib ? h2_lib_read_domain(lib) : NULL, .exec = exec_cb, .self = b };
    h2_mode m;
    int rc = h2_run_sequential(&in, &m);
    json_t *md = h2_mode_dict(&m, "seq", task_id, k);
    dump(td.p, "mode.json", md);
    json_decref(md);
    const char *label;
    json_t *tree;
    json_object_foreach(m.trees, label, tree) {
        h2_sb hd = { 0 };
        h2_sb_printf(&hd, "%s/harnesses/%s", td.p, label);
        h2_write_tree(&h2_opencode_surface, tree, h2_sb_take(&hd), 1);
        free(hd.p);
    }

    /* selection among the finals */
    json_t *cands = json_array(), *f;
    size_t i;
    json_array_foreach(m.finals, i, f) {
        const json_t *rv = json_object_get(m.rollouts, json_string_value(f));
        if (!rv) continue;
        json_array_append_new(cands, json_pack("{s:O,s:O,s:O,s:O,s:O?}", "label", f, "run_id", json_object_get(rv, "run_id"),
                                               "ok", json_object_get(rv, "ok"), "delivered", json_object_get(rv, "delivered"),
                                               "deliverable", json_object_get(rv, "deliverable")));
    }
    h2_selection sel;
    int srs = rc ? -1
              : k == 1 ? h2_trivial_selection(task_id, k, "seq", cands, &sel)
                       : h2_run_selection(b->n, ch, &b->bp, task_id, in.task, in.source, in.leak_globs, k, "seq", cands,
                                          "finals", &sel);
    if (rc) {
        memset(&sel, 0, sizeof sel);
        sel.error = strdup("the recursion did not complete");
    }
    json_t *sd = rc ? json_pack("{s:s,s:b,s:s}", "task_id", task_id, "ok", 0, "error", sel.error) : h2_selection_dict(&sel);
    const json_t *chosen = sel.chosen_label ? json_object_get(m.rollouts, sel.chosen_label) : NULL;
    json_object_set_new(sd, "chosen_run_dir", json_string(chosen ? json_string_value(json_object_get(chosen, "workspace")) : ""));
    dump(td.p, "selection.json", sd);
    printf("h2seq: selection %s%s%s (%s)\n", srs ? "failed" : "chose ", srs ? "" : sel.chosen_label,
           sel.fallback ? " by fallback" : "", sel.error && *sel.error ? sel.error : sel.why ? sel.why : "");
    fflush(stdout);

    /* the library: distill a lesson from the adopted choice and store it */
    if (lib && sel.ok && sel.chosen_label) {
        char *err = NULL;
        json_t *decisions = h2_mode_decisions(&m);
        json_t *exp = h2_reflect_adoption(b->n, ch, &b->bp, task_id, in.task, "seq", k,
                                          sel.chosen_label, sel.why ? sel.why : "", cands, m.rollouts, m.trees,
                                          b->base_tree, decisions, &err);
        json_decref(decisions);
        if (exp) {
            const json_t *chosen_run = json_object_get(m.rollouts, sel.chosen_label);
            const char *run_id = json_string_value(json_object_get(chosen_run, "run_id"));
            const json_t *chosen_tree = json_object_get(m.trees, sel.chosen_label);
            json_t *none = json_object();
            char *lerr = h2_lib_add(lib, task_id, chosen_tree ? chosen_tree : none,
                                    sel.why ? sel.why : "", sel.chosen_label, run_id, exp);
            json_decref(none);
            if (lerr) fprintf(stderr, "h2seq: library: %s\n", lerr);
            else if (h2_lib_has_experience(exp)) printf("h2seq: library: stored the lesson for %s\n", task_id);
            free(lerr);
        }
        if (err) { fprintf(stderr, "h2seq: reflection: %s\n", err); free(err); }
        json_decref(exp);
    }

    /* the judge: the chosen run; the bases as a reference */
    json_t *jd = json_object(), *refs = json_array();
    json_object_set_new(jd, "selection", srs ? json_pack("{s:s,s:s}", "task_id", task_id, "error", "selection did not complete successfully")
                                             : judge(b, task_id, k, sel.chosen_label, chosen, sel.chosen_is_base));
    json_array_foreach(base, i, f) json_array_append_new(refs, judge(b, task_id, k, json_string_value(json_object_get(f, "label")), f, 1));
    json_object_set_new(jd, "bases", refs);
    dump(td.p, "judge.json", jd);
    json_t *js = json_object_get(jd, "selection");
    if (json_is_integer(json_object_get(js, "n_criteria")))
        printf("h2seq: judge %s: %s %lld/%lld", task_id, sel.chosen_label, (long long)json_integer_value(json_object_get(js, "n_passed")),
               (long long)json_integer_value(json_object_get(js, "n_criteria")));
    else
        printf("h2seq: judge %s: not graded", task_id);
    json_array_foreach(refs, i, f)
        printf(", %s %lld/%lld", json_string_value(json_object_get(f, "label")),
               (long long)json_integer_value(json_object_get(f, "n_passed")), (long long)json_integer_value(json_object_get(f, "n_criteria")));
    printf("\n");
    fflush(stdout);
    printf("h2seq: ledger R=%d P=%d usd %.6f\n", h2_ledger_R(m.ledger), h2_ledger_P(m.ledger), h2_ledger_usd(m.ledger, -1));
    int out = srs || !json_is_integer(json_object_get(js, "n_criteria")) ? -1 : 0;
    json_decref(jd);
    json_decref(sd);
    if (!rc) h2_selection_free(&sel);
    else free(sel.error);
    json_decref(cands);
    h2_mode_free(&m);
    free(ns.p);
    json_decref((json_t *)in.library);
    json_decref(base);
    free(td.p);
    return out;
}

int main(int argc, char **argv)
{
    if (argc < 7) {
        fprintf(stderr, "usage: h2seq BASE PASSWORD BENCH.json BASETREE WORKROOT OUTDIR [task=ID] [k=2] [model=P/M] "
                        "[pmodel=P/M] [secs=600] [psecs=3600] [steps=120] [audit=DIR] [subagents=0|1] "
                        "[checksecs=120] [library=DIR] [domain=NAME] [isolate=PATH]\n");
        return 10;
    }
    const char *base = argv[1], *pw = argv[2], *workroot = argv[5], *outdir = argv[6];
    const char *library = opt(argc, argv, "library", NULL);
    const char *domain = opt(argc, argv, "domain", "local");
    if (workroot[0] != '/') { fprintf(stderr, "h2seq: WORKROOT must be absolute on the server: %s\n", workroot); return 10; }
    int k = atoi(opt(argc, argv, "k", "2"));
    if (k < 1) { fprintf(stderr, "h2seq: k must be at least 1\n"); return 10; }
    char *bj = slurp(argv[3]), *err = NULL;
    if (!bj) { fprintf(stderr, "h2seq: cannot read %s\n", argv[3]); return 10; }
    h2_lbench b = { 0 };
    if (h2_lbench_load(&b, bj, &err)) { fprintf(stderr, "h2seq: %s\n", err); return 10; }
    free(bj);
    json_t *rejected = json_array();
    json_t *read = h2_read_tree(&h2_opencode_surface, argv[4], rejected);
    if (!read) { fprintf(stderr, "h2seq: cannot read %s\n", argv[4]); return 10; }
    b.base_tree = h2_tree_files(&h2_opencode_surface, read, 0);
    json_decref(read);
    json_t *census = h2_validate(&h2_opencode_surface, b.base_tree, 1, 0, &err);
    if (!census) { fprintf(stderr, "h2seq: invalid base tree: %s\n", err ? err : "?"); return 10; }
    json_decref(census);

    h2_sb rd = { 0 };
    h2_sb_printf(&rd, "%s/runs", outdir);
    if (h2_mkdirs(h2_sb_take(&rd))) { fprintf(stderr, "h2seq: cannot make %s\n", rd.p); return 10; }
    oc_net_cfg c = { .base = base, .user = "opencode", .password = pw, .request_timeout_ms = 60000 };
    oc_net *n = oc_net_new(&c);
    if (!n || oc_net_start(n)) { fprintf(stderr, "h2seq: network task did not start\n"); return 20; }
    const char *model = opt(argc, argv, "model", NULL);
    b.n = n;
    b.workroot = workroot;
    b.runs_dir = rd.p;
    b.model = model;
    b.isolate = opt(argc, argv, "isolate", NULL);
    b.secs = atol(opt(argc, argv, "secs", "600"));
    b.check_secs = atol(opt(argc, argv, "checksecs", "120"));
    h2_sb pr = { 0 };
    h2_sb_printf(&pr, "%s/proposer", workroot);
    h2_channel ch = { .model = opt(argc, argv, "pmodel", model), .workroot = h2_sb_take(&pr), .audit_dir = opt(argc, argv, "audit", NULL),
                      .steps = atoi(opt(argc, argv, "steps", "120")), .timeout = atol(opt(argc, argv, "psecs", "3600")),
                      .retry_ms = -1 };
    int subagents = atoi(opt(argc, argv, "subagents", "1"));
    const char *only = opt(argc, argv, "task", NULL);
    int bad = 0, ran = 0;
    size_t i;
    json_t *t;
    h2_lib *lib = library ? h2_lib_new(library, domain, &h2_opencode_surface) : NULL;
    json_t *tasks = json_deep_copy(json_object_get(b.doc, "tasks"));
    json_array_foreach(tasks, i, t) {
        const char *id = json_string_value(json_object_get(t, "id"));
        if (!id || (only && strcmp(only, id))) continue;
        ran++;
        bad |= run_task(&b, &ch, lib, domain, id, k, subagents, outdir) != 0;
    }
    json_decref(tasks);
    if (!ran) { fprintf(stderr, "h2seq: no task %s\n", only ? only : ""); bad = 1; }
    oc_net_stop(n);
    oc_net_free(n);
    free(pr.p);
    free(rd.p);
    json_decref(b.base_tree);
    json_decref(rejected);
    h2_lbench_free(&b);
    h2_lib_free(lib);
    free(err);
    return ran ? (bad ? 5 : 0) : 10;
}
