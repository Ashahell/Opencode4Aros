/* h2_prompts.h - every prompt Harness² sends to a proposer, composer or selector session (a port
 * of harness2/core/prompts.py, google-research/harness2 1cfe254, Copyright 2026 Google LLC,
 * Apache License 2.0). The fixed text is generated verbatim (h2_prompts_text.c); only the
 * OpenCode surface and the "adapt" prompt pack are ported ("tts" is refused).
 *
 *   h2_bench bp;  char *err = NULL;
 *   h2_bench_from_json(&bp, json, &err);          // BenchPrompts, checked as in __post_init__
 *   char *job = h2_prompt_propose(&bp, "INV", 1, 1, 0, &err);
 *   h2_bench_free(&bp); */
#ifndef H2_PROMPTS_H
#define H2_PROMPTS_H

#include <jansson.h>

typedef struct h2_bench {
    char *work, *domain_word, *inv_levers, *dom_levers, *yardstick, *deliverable_word,
         *domain_guidance, *selection_checks, *selection_lead, *selection_conformance, *prompt_pack;
} h2_bench;

/* Fields by their Python names; missing ones take the dataclass defaults. 0, or -1 with *err. */
int   h2_bench_from_json(h2_bench *bp, const json_t *j, char **err);
void  h2_bench_free(h2_bench *bp);

/* The jobs (malloc'd), or NULL with *err (malloc'd). */
char *h2_prompt_propose(const h2_bench *bp, const char *dim, int k, int index, int round_t, char **err);
char *h2_prompt_aggregate(const h2_bench *bp, int k, int index, char **err);
char *h2_prompt_compose_round(const h2_bench *bp, int t, int k, char **err);
char *h2_prompt_select(const h2_bench *bp, int n, const char *pool_kind, const char *assets_note, char **err);
char *h2_prompt_experience(const h2_bench *bp, char **err);

/* generated text (h2_prompts_text.c) */
extern const char h2_txt_version[], h2_txt_answer_free[], h2_txt_answer_free_select[],
    h2_txt_evidence_boundary[], h2_txt_evidence_boundary_select[], h2_txt_pool_mixed_select[],
    h2_txt_pool_finals_select[], h2_txt_generalize[], h2_txt_keep_base[], h2_txt_conformance[],
    h2_txt_value_tail[], h2_txt_surface_oc[], h2_txt_inv_oc[], h2_txt_dom_oc[];
extern const char *const h2_grader_markers[];   /* NULL-terminated */
extern const char *const h2_marker_suffixes[];  /* NULL-terminated, "" included */

#endif
