/* h2_stage.h - one improvement stage: build the evidence, run a proposer session that edits
 * context/harness/, take the edited tree back, repair and validate it, and retry an invalid
 * proposal once (a port of _run_stage and _accept_tree in harness2/core/recursion.py,
 * google-research/harness2 1cfe254, Copyright 2026 Google LLC, Apache License 2.0). */
#ifndef H2_STAGE_H
#define H2_STAGE_H

#include "h2_context.h"
#include "h2_proposer.h"

typedef struct h2_stage {
    char *label, *dim;
    json_t *tree;                   /* the accepted tree, or a copy of the fallback */
    int kept_base, fell_back, attempts, cached;
    int execution_failed;           /* no proposer session finished: not a rejected proposal */
    char *error, *notes;
    double usd;
} h2_stage;

#define H2_STAGE_ATTEMPTS 2
#define H2_TRANSPORT_ATTEMPTS 2

/* Repairs (autotrigger) then validates `tree` (changed); NULL when accepted, with *kept set
 * when it equals the fallback, else the error (malloc'd). */
char *h2_accept_tree(json_t *tree, const json_t *fallback, int allow_subagents, const char *label, int *kept);

/* in->harness is the fallback tree. Always fills st; returns 0 accepted, -1 fell back. */
int  h2_run_stage(oc_net *n, const h2_channel *ch, const char *label, const char *dim, const char *job,
                  const h2_ctx_in *in, int allow_subagents, h2_stage *st);
void h2_stage_free(h2_stage *st);

#endif
