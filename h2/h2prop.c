/* h2prop.c - one Harness² improvement stage on an OpenCode server: an INV or DOM proposer
 * session reads the evidence (the task, the rollouts, the current harness) and edits the
 * harness; the edited tree is validated and written out.
 *
 *   h2prop BASE PASSWORD TREE TASKFILE WORKROOT BENCH.json OUTDIR
 *          [dim=INV|DOM] [k=1] [index=1] [round=0] [rollout=LABEL=FILE]... [deliverable=LABEL=FILE]...
 *          [model=PROVIDER/MODEL] [audit=DIR] [secs=N] [steps=N] [subagents=0|1]
 *
 * TREE, TASKFILE, the rollout files (trajectories, e.g. from h2run) and BENCH.json (the
 * BenchPrompts fields) are on this machine; WORKROOT is an absolute directory on the server's
 * machine. Exit: 0 accepted (OUTDIR holds the new tree), 5 fell back (OUTDIR holds the old
 * tree), 10 bad arguments, 20 server or network failure.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_ledger.h"
#include "h2_prompts.h"
#include "h2_stage.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *opt(int argc, char **argv, const char *key, const char *dflt)
{
    size_t n = strlen(key);
    for (int i = 8; i < argc; i++)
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

/* LABEL=FILE options named key into {label: text} (in order) */
static json_t *labelled(int argc, char **argv, const char *key, int *bad)
{
    json_t *o = json_object();
    size_t n = strlen(key);
    for (int i = 8; i < argc; i++) {
        if (strncmp(argv[i], key, n) || argv[i][n] != '=') continue;
        const char *eq = strchr(argv[i] + n + 1, '=');
        if (!eq) { fprintf(stderr, "h2prop: %s needs LABEL=FILE\n", argv[i]); *bad = 1; continue; }
        char *label = strndup(argv[i] + n + 1, (size_t)(eq - argv[i] - n - 1));
        char *text = slurp(eq + 1);
        if (!text) { fprintf(stderr, "h2prop: cannot read %s\n", eq + 1); *bad = 1; }
        else {
            json_t *t = json_string(text);          /* NULL: not UTF-8 */
            json_object_set_new(o, label, t ? t : json_string(""));
        }
        free(text);
        free(label);
    }
    return o;
}

int main(int argc, char **argv)
{
    if (argc < 8) {
        fprintf(stderr, "usage: h2prop BASE PASSWORD TREE TASKFILE WORKROOT BENCH.json OUTDIR [dim=INV|DOM] [k=1] "
                        "[index=1] [round=0] [rollout=LABEL=FILE]... [deliverable=LABEL=FILE]... [model=P/M] "
                        "[audit=DIR] [secs=N] [steps=N] [subagents=0|1]\n");
        return 10;
    }
    const char *base = argv[1], *pw = argv[2], *tdir = argv[3], *workroot = argv[5], *outdir = argv[7];
    const char *dim = opt(argc, argv, "dim", "INV");
    int k = atoi(opt(argc, argv, "k", "1")), index = atoi(opt(argc, argv, "index", "1"));
    int round_t = atoi(opt(argc, argv, "round", "0")), subagents = atoi(opt(argc, argv, "subagents", "1"));
    if (workroot[0] != '/') { fprintf(stderr, "h2prop: WORKROOT must be absolute on the server: %s\n", workroot); return 10; }

    char *task = slurp(argv[4]), *bj = slurp(argv[6]);
    if (!task || !bj) { fprintf(stderr, "h2prop: cannot read %s\n", task ? argv[6] : argv[4]); return 10; }
    json_t *bjson = json_loads(bj, 0, NULL);
    free(bj);
    h2_bench bp;
    char *err = NULL;
    if (h2_bench_from_json(&bp, bjson, &err)) { fprintf(stderr, "h2prop: %s\n", err); return 10; }
    char *job = h2_prompt_propose(&bp, dim, k, index, round_t, &err);
    if (!job) { fprintf(stderr, "h2prop: %s\n", err); return 10; }

    json_t *rejected = json_array();
    json_t *read = h2_read_tree(&h2_opencode_surface, tdir, rejected);
    /* as the recursion holds a tree: written out (always-on files present) and read back */
    json_t *tree = h2_tree_files(&h2_opencode_surface, read, 0);
    json_decref(read);
    if (json_array_size(rejected)) fprintf(stderr, "h2prop: off the surface, ignored: %zu file(s)\n", json_array_size(rejected));
    int bad = 0;
    json_t *trajs = labelled(argc, argv, "rollout", &bad), *delivs = labelled(argc, argv, "deliverable", &bad);
    if (bad) return 10;
    json_t *rolls = json_array();
    const char *label;
    json_t *v;
    json_object_foreach(trajs, label, v) {
        json_t *d = json_object_get(delivs, label);
        json_array_append_new(rolls, json_pack("{s:s,s:O,s:O?}", "label", label, "trajectory", v, "deliverable", d));
    }

    oc_net_cfg c = { .base = base, .user = "opencode", .password = pw, .request_timeout_ms = 60000 };
    oc_net *n = oc_net_new(&c);
    if (!n || oc_net_start(n)) { fprintf(stderr, "h2prop: network task did not start\n"); return 20; }
    h2_channel ch = { .model = opt(argc, argv, "model", NULL), .workroot = workroot, .audit_dir = opt(argc, argv, "audit", NULL),
                      .steps = atoi(opt(argc, argv, "steps", "120")), .timeout = atol(opt(argc, argv, "secs", "3600")),
                      .retry_ms = -1 };
    h2_ctx_in in = { .task = task, .rollouts = rolls, .harness = tree };
    h2_sb lab = { 0 };
    for (const char *p = dim; *p; p++) { char ch1 = (char)(*p >= 'A' && *p <= 'Z' ? *p - 'A' + 'a' : *p); h2_sb_putn(&lab, &ch1, 1); }
    if (round_t) h2_sb_printf(&lab, "_r%d", round_t);
    h2_sb_printf(&lab, "%d", index);
    printf("h2prop: %s stage %s, %zu rollout(s), %zu harness file(s)\n", dim, h2_sb_take(&lab), json_array_size(rolls),
           json_object_size(tree));
    fflush(stdout);

    h2_stage st;
    int rc = h2_run_stage(n, &ch, lab.p, dim, job, &in, subagents, &st);
    h2_ledger *l = h2_ledger_new(round_t ? "seq" : "par", "task", k);
    h2_ledger_session(l, st.label, st.usd, st.cached, st.attempts);
    json_t *d = h2_diff_summary(&h2_opencode_surface, tree, st.tree);
    json_t *ld = h2_ledger_dict(l);
    char *ds = json_dumps(d, JSON_COMPACT), *ls = json_dumps(ld, JSON_COMPACT);
    json_decref(ld);
    if (h2_write_tree(&h2_opencode_surface, st.tree, outdir, 1)) fprintf(stderr, "h2prop: cannot write %s\n", outdir);
    printf("h2prop: %s%s, attempts %d, cached %d, usd %.6f\n", rc ? "fell back: " : "accepted",
           rc ? st.error : (st.kept_base ? " (KEEP_BASE)" : ""), st.attempts, st.cached, st.usd);
    printf("h2prop: diff %s\nh2prop: ledger %s\nh2prop: tree -> %s\n--- notes ---\n%s\n", ds, ls, outdir,
           st.notes ? st.notes : "");
    free(ds);
    free(ls);
    json_decref(d);
    h2_ledger_free(l);
    h2_stage_free(&st);
    oc_net_stop(n);
    oc_net_free(n);
    free(lab.p);
    json_decref(rolls);
    json_decref(trajs);
    json_decref(delivs);
    json_decref(tree);
    json_decref(rejected);
    json_decref(bjson);
    h2_bench_free(&bp);
    free(job);
    free(task);
    free(err);
    return rc ? 5 : 0;
}
