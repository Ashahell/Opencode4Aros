/* h2_context.h - the evidence tree a proposer session reads, and the mission that points at it
 * (a port of harness2/core/context.py, google-research/harness2 1cfe254, Copyright 2026 Google
 * LLC, Apache License 2.0). The tree is a json object rel -> text below `context/`:
 *
 *   task.md, source/<rel>, decisions/<label>.md, rollouts/<label>.md,
 *   deliverables/<label>.md (or deliverables/<label>/INDEX.md + <file>.txt), harness/<rel>,
 *   pool/<label>/{harness/<rel>, harness.diff, rollout.md, produced.md}, library/<rel>
 *
 * Deliverables are served as contents ("names" mode is not ported). */
#ifndef H2_CONTEXT_H
#define H2_CONTEXT_H

#include <jansson.h>

typedef struct h2_ctx_in {
    const char *task;               /* the task as the agent received it */
    const json_t *source;           /* rel -> text, or NULL; leak_globs paths are left out */
    const json_t *decisions;        /* label -> notes, or NULL */
    /* [{label, trajectory | trajectory_error, deliverable?, deliverable_error?, files?{name: text}}] */
    const json_t *rollouts;
    const json_t *harness;          /* the tree being edited, or NULL */
    const json_t *library;          /* rel -> text, or NULL */
    const json_t *leak_globs;       /* array of fnmatch patterns, or NULL */
    /* candidates, or NULL: [{label, harness?{rel: text as written}, trajectory?, deliverable?,
     * error?}]; trajectory (or error: the rollout could not be read) only when it was rolled */
    const json_t *pool;
} h2_ctx_in;

typedef struct h2_ctx {
    json_t *files;                  /* rel -> text */
    json_t *rollouts, *deliverables, *failed, *pool;   /* arrays of strings */
    long harness_files, source_files, decisions;
    int library;
} h2_ctx;

/* The tree, or NULL with *err (malloc'd): an answer-key path, a grader verdict, or no
 * trajectory at all among the rollouts. */
h2_ctx *h2_context_build(const h2_ctx_in *in, char **err);
void    h2_context_free(h2_ctx *c);
char   *h2_context_layout(const h2_ctx *c);                 /* ContextTree.layout */
char   *h2_context_mission(const h2_ctx *c, const char *job); /* mission(tree, job=) */

/* fnmatch.fnmatch on '/'-paths (case-sensitive: POSIX normcase) */
int     h2_fnmatch(const char *name, const char *pat);
/* The tripwires: NULL, or the ValueError text (malloc'd). */
char   *h2_leak_problem(const json_t *files, const json_t *globs);
char   *h2_verdict_problem(const json_t *files);
char   *h2_tree_verdict_problem(const json_t *tree);

#endif
