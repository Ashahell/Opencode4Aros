/* h2_lbench.h - a small local benchmark for Harness² on an OpenCode server: each task is a
 * prompt, optional source files, the file the agent must write, and check commands that judge
 * it. A rollout installs a harness tree and the source files into a fresh workspace on the
 * server's machine, runs one session there and keeps the trajectory and the deliverable; the
 * judge runs each check command in a shell located in that workspace (exit 0 = pass).
 *
 *   {"name": "local", "prompts": {BenchPrompts fields}, "leak_globs": [...],
 *    "tasks": [{"id", "prompt", "source": {rel: text}, "setup": "cmd", "deliverable": "answer.md",
 *               "checks": [{"name", "cmd"}]}]}
 *
 * setup (optional) runs once in a shell in the fresh workspace after the source files are
 * written and before the session starts, e.g. to unpack a repository snapshot; a non-zero exit
 * makes the rollout fail. It and the checks are limited to check_secs (setup: 600 when unset).
 *
 * A rollout record (json) is {label, run_id, workspace, ok, delivered, error, trajectory |
 * trajectory_error, deliverable, cost_usd, wall_s}; delivered records are cached in runs_dir by
 * run id, so a rerun reuses them (execute is idempotent by run_id, as the adapter contract asks)
 * and retries the rest. "inputs" in the record is a digest of the prompt, setup, model, source and
 * harness; a cached record with another digest is not reused. A session that ran out of time ends
 * its trajectory with an [ERROR] line. */
#ifndef H2_LBENCH_H
#define H2_LBENCH_H

#include <jansson.h>
#include "h2_prompts.h"
#include "oc_net.h"

typedef struct h2_lbench {
    json_t *doc;
    h2_bench bp;
    json_t *base_tree;          /* the c1..c8 tree every task starts from */
    oc_net *n;
    const char *workroot;       /* absolute, on the server's machine, outside any git project */
    const char *runs_dir;       /* local cache of rollout records, or NULL */
    const char *model;          /* the solver's "provider/model", or NULL */
    const char *isolate;        /* tools/h2/h2isolate.sh on the server's machine, run around each rollout, or NULL */
    long secs, obs, maxc, args, check_secs;
} h2_lbench;

/* 0, or -1 with *err (malloc'd) */
int     h2_lbench_load(h2_lbench *b, const char *json_text, char **err);
void    h2_lbench_free(h2_lbench *b);
const json_t *h2_lbench_task(const h2_lbench *b, const char *task_id);
/* execute: one rollout of tree (NULL: the base tree); never NULL */
json_t *h2_lbench_execute(h2_lbench *b, const char *task_id, const char *label, const json_t *tree,
                          const char *run_id);
/* score: {n_passed, n_criteria, all_pass, checks: [{name, exit, pass, output}]}, or NULL when
 * the judge failed (no workspace, or no check finished) */
json_t *h2_lbench_score(h2_lbench *b, const char *task_id, const json_t *run);

#endif
