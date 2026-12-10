/* h2_par.h - the parallel (AGG) recursion mode on one task: 2k independent INV/DOM propose
 * stages over the shared base evidence, their rollouts, then k independent AGG compositions
 * over the whole candidate pool (a port of run_parallel in harness2/core/recursion.py,
 * google-research/harness2 1cfe254, Copyright 2026 Google LLC, Apache License 2.0).
 * Stages and rollouts run one after another on AROS (no threads); the ledger records them in
 * the order the Python records them after its concurrent phases.
 *
 * The input shape is h2_seq_in (shared base evidence, k rollouts, an exec callback); only the
 * stage shape differs from the sequential mode. */
#ifndef H2_PAR_H
#define H2_PAR_H

#include "h2_seq.h"

/* h2_par_in is h2_seq_in under its parallel name: the same fields, read by run_parallel. */
typedef h2_seq_in h2_par_in;

/* 0 when the ledger identity holds (R=4k, P=3k), -1 otherwise (the BudgetError in errors).
 * Mode result: m is an h2_mode with mode "agg" and finals agg1..aggk. */
int h2_run_parallel(const h2_par_in *in, h2_mode *m);

#endif
