/* h2_seq.h - the sequential (DEPTH) recursion mode on one task: k rounds, each with an INV and
 * a DOM stage over the same shared base evidence, their rollouts, and a composition c<t> that
 * becomes the next round's harness (a port of run_sequential in harness2/core/recursion.py,
 * google-research/harness2 1cfe254, Copyright 2026 Google LLC, Apache License 2.0).
 * Stages and rollouts run one after another; the ledger records them in the same order the
 * Python records them after its concurrent phases. */
#ifndef H2_SEQ_H
#define H2_SEQ_H

#include <jansson.h>
#include "h2_ledger.h"
#include "h2_prompts.h"
#include "h2_proposer.h"

/* One rollout of tree (NULL: the base tree) as a record {label, run_id, ok, delivered, error,
 * trajectory | trajectory_error, deliverable}; never NULL. */
typedef json_t *(*h2_exec_fn)(void *self, const char *label, const json_t *tree, const char *run_id);

typedef struct h2_seq_in {
    oc_net *n;
    const h2_channel *ch;
    const h2_bench *bp;
    const char *task_id, *task;     /* the id and the task as the agent received it */
    const json_t *source, *leak_globs;
    int k, allow_subagents;
    const json_t *base;             /* the k shared base rollout records */
    const json_t *base_tree;
    const char *ns;                 /* run id = ns/task_id/label */
    const json_t *library;          /* rel->text of the library domain, or NULL */
    h2_exec_fn exec;
    void *self;
} h2_seq_in;

typedef struct h2_mode {
    json_t *stages;                 /* Stage dicts, in order */
    json_t *trees;                  /* label -> tree */
    json_t *rollouts;               /* label -> record (bases included) */
    json_t *finals;                 /* ["c1", .. "ck"] or ["agg1", .. "aggk"] */
    json_t *errors;
    h2_ledger *ledger;
    json_t *similarity;             /* h2_tree.diversity over the finals (parallel only) */
} h2_mode;

/* 0 when the ledger identity holds, -1 otherwise (the BudgetError in errors). */
int     h2_run_sequential(const h2_seq_in *in, h2_mode *m);
/* ModeResult.to_dict(); mode is "seq" or "agg" */
json_t *h2_mode_dict(const h2_mode *m, const char *mode, const char *task_id, int k);
void    h2_mode_free(h2_mode *m);

/* {label: notes or error} over the stages so far (a fresh object) */
json_t *h2_mode_decisions(const h2_mode *m);

#endif
