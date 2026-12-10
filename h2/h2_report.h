/* h2_report.h - judged selections -> the figure each benchmark reports (a port of
 * harness2/core/report.py, google-research/harness2 1cfe254, Copyright 2026 Google LLC,
 * Apache License 2.0). Ungraded rows are counted but excluded from the denominator.
 *
 *   json_t *summaries = h2_summarise(rows, fell_back, usd);
 *   char *text = h2_report_render(summaries, "Harness² sweep", "local");
 *
 * rows: judged score objects {mode, k, label, n_passed, n_criteria, all_pass, graded, raw:{metric?}}.
 * fell_back / usd: {"<mode>|<k>": n} or NULL. */
#ifndef H2_REPORT_H
#define H2_REPORT_H

#include <jansson.h>

/* One Summary per (mode, k), as h2_report_dict entries. */
typedef struct {
    char *mode;        /* "agg" or "seq" */
    int k;
    int n, n_ungraded;        /* graded rows, and rows without a grade */
    double score;             /* percent, 0..100, or -1 when n == 0 */
    double all_pass;          /* percent, or -1 when n == 0 */
    int kept_base;            /* selection chose a reference output */
    int chose_final;          /* selection chose one of the mode's own finals */
    int chose_candidate;      /* selection chose a non-final, non-base output */
    int fell_back;            /* stages that fell back to the inherited harness */
    double usd;               /* spend, rounded to 2 dp */
    json_t *metrics;          /* array of scoring unit strings */
} h2_summary;

/* One summary per (mode, k) present in rows; caller frees with json_decref. */
json_t *h2_summarise(const json_t *rows, const json_t *fell_back, const json_t *usd);
/* The printable summary block (malloc'd, caller frees). bench == "lab" reports
 * partial credit + all-criteria pass, everything else one score. */
char   *h2_report_render(const json_t *summaries, const char *title, const char *bench);
#endif
