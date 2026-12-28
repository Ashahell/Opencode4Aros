/* h2_select.h - choose one anonymised final output (a port of harness2/core/selection.py and
 * judge.py, google-research/harness2 1cfe254, Copyright 2026 Google LLC, Apache License 2.0).
 *
 * A candidate is a json object {label, run_id, ok, delivered, deliverable?}; the deliverable is
 * the artifact as text. Candidates are given in pool order (c1..ck). Not ported: rendered
 * assets per candidate, the state-deliverable (trajectory) fallback, and reflect_adoption /
 * the experience distillation, which feed the improvement library (H5). */
#ifndef H2_SELECT_H
#define H2_SELECT_H

#include <jansson.h>
#include "h2_prompts.h"
#include "h2_proposer.h"

typedef struct h2_selection {
    char *task_id, *mode;
    int k;
    char *chosen_id, *chosen_label, *chosen_run_id, *why, *error;
    int chosen_is_base, n_candidates, ok, fallback, trivial;
    json_t *id_map;                 /* anon id -> label, in id order */
    json_t *dropped;                /* labels left out of the pool */
    double usd;
    const char *evidence;           /* "deliverable" */
} h2_selection;

/* "A".."Z", "AA".. for index 0.. (malloc'd) */
char   *h2_anon_id(int index);
/* sorted(labels) shuffled by random.Random(int(sha1(f"{task_id}|{k}|{mode}")[:12], 16)):
 * {anon: label} */
json_t *h2_assign_ids(const json_t *labels, const char *task_id, int k, const char *mode);
/* the first ```choice block's id (malloc'd) or NULL; *why gets <why>..</why> stripped, at
 * most 2000 code points ("" when absent) */
char   *h2_parse_choice(const char *reply, char **why);
/* the selector's mission for these ids, without rendered assets */
char   *h2_selection_mission(const h2_bench *bp, int n, const char *pool_kind, const char *ids, char **err);
/* candidates/<anon>.md: the header and the text (malloc'd) */
char   *h2_candidate_file(const char *anon, const char *text);

/* run_selection in two halves around the selector session: prepare renders the pool, assigns
 * ids and builds the context files and mission (-1 with sel->error when there is nothing to
 * choose or the context is refused); finish parses the reply (NULL: the session failed with
 * proposer_error) and falls back as the Python does. */
typedef struct h2_sel_job { json_t *pool, *files; char *mission, *ids; } h2_sel_job;
int     h2_selection_prepare(const h2_bench *bp, const char *task_id, const char *task_text, const json_t *source,
                             const json_t *leak_globs, int k, const char *mode, const json_t *candidates,
                             const char *pool_kind, h2_selection *sel, h2_sel_job *job);
int     h2_selection_finish(h2_selection *sel, const h2_sel_job *job, const char *pool_kind, const char *reply,
                            const char *proposer_error, double usd);
void    h2_sel_job_free(h2_sel_job *job);
/* run_selection. 0 when a choice (or a fallback) was made, -1 otherwise (sel->error).
 * source: rel -> text or NULL; leak_globs: as for the context. Writes nothing locally;
 * h2_selection_dict gives the selection.json record. */
int     h2_run_selection(oc_net *n, const h2_channel *ch, const h2_bench *bp, const char *task_id,
                         const char *task_text, const json_t *source, const json_t *leak_globs, int k,
                         const char *mode, const json_t *candidates, const char *pool_kind, h2_selection *sel);

/* the evidence of an experience session, rel -> text: task.md, adoption.json, harness/ (the
 * adopted one), base_harness/, pool/<label>/harness/ (every other stage), deliverables/<label>.md
 * (every run), decisions/<label>.md. runs: label -> record, trees: label -> tree. */
json_t *h2_reflect_context(const char *task_id, const char *task_text, const char *mode, int k,
                           const char *chosen_label, const char *why, const json_t *candidates,
                           const json_t *runs, const json_t *trees, const json_t *base_tree,
                           const json_t *decisions);
/* reflect_adoption: one experience session for the adopted choice. Puts h2_reflect_context's
 * evidence on the server and asks the proposer to distil cue/lesson/evidence/confidence plus
 * per-component edit rows (a port of reflect_adoption/_distil in selection.py).
 * Returns the experience object {cue, lesson, evidence, confidence?, edits?} (possibly {})
 * or NULL with *err when the session failed. */
json_t *h2_reflect_adoption(oc_net *n, const h2_channel *ch, const h2_bench *bp,
                            const char *task_id, const char *task_text,
                            const char *mode, int k,
                            const char *chosen_label, const char *why,
                            const json_t *candidates, const json_t *runs, const json_t *trees,
                            const json_t *base_tree, const json_t *decisions,
                            char **err);
/* trivial_selection: the single k=1 final, no session */
int     h2_trivial_selection(const char *task_id, int k, const char *mode, const json_t *candidates,
                             h2_selection *sel);
json_t *h2_selection_dict(const h2_selection *sel);
void    h2_selection_free(h2_selection *sel);

#endif
