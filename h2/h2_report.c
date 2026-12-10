/* h2_report.c - see h2_report.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0. */
#include "h2_report.h"
#include "h2_util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct h2_sum {
    char *mode;
    int k;
    int n, n_ungraded;
    double score_sum, all_pass_sum;
    int kept_base, chose_final, chose_candidate;
    int fell_back;
    double usd;
    json_t *metrics;          /* accumulated raw.metric strings (deduped at the end) */
} h2_sum;

static const char *mode_name(const char *mode)
{
    if (!strcmp(mode, "agg")) return "parallel";
    if (!strcmp(mode, "seq")) return "sequential";
    return mode;
}

/* aggN is always a composed final; cN is one exactly while N <= k. */
static int is_final(const char *mode, int k, const char *label)
{
    if (!strcmp(mode, "agg")) return !strncmp(label, "agg", 3);
    if (!strcmp(mode, "seq") && label[0] == 'c' && label[1]) {
        char *end = NULL;
        long n = strtol(label + 1, &end, 10);
        return *end == '\0' && n >= 1 && n <= k;
    }
    return 0;
}

static int sum_find(h2_sum *v, size_t n, const char *mode, int k)
{
    for (size_t i = 0; i < n; i++)
        if (!strcmp(v[i].mode, mode) && v[i].k == k) return (int)i;
    return -1;
}

/* summarise returns entries ordered by (mode, k), like Python's summarise. */
static int sum_cmp(const void *a, const void *b)
{
    const h2_sum *x = a, *y = b;
    int c = strcmp(x->mode, y->mode);
    return c ? c : (x->k < y->k ? -1 : x->k > y->k);
}

/* render orders entries by (k, mode). */
static int render_cmp(const json_t *a, const json_t *b)
{
    json_int_t ka = json_integer_value(json_object_get(a, "k"));
    json_int_t kb = json_integer_value(json_object_get(b, "k"));
    if (ka != kb) return ka < kb ? -1 : 1;
    return strcmp(json_string_value(json_object_get(a, "mode")),
                  json_string_value(json_object_get(b, "mode")));
}

/* insertion sort of an array of json_t * by render_cmp */
static void sort_summaries(json_t *a)
{
    size_t n = json_array_size(a);
    for (size_t i = 1; i < n; i++) {
        json_t *key = json_incref(json_array_get(a, i));
        size_t j = i;
        while (j > 0 && render_cmp(json_array_get(a, j - 1), key) > 0) {
            json_array_set_new(a, j, json_incref(json_array_get(a, j - 1)));
            j--;
        }
        json_array_set_new(a, j, key);
    }
}

/* insertion sort of an array of strings */
static void sort_strings(json_t *a)
{
    size_t n = json_array_size(a);
    for (size_t i = 1; i < n; i++) {
        json_t *key = json_incref(json_array_get(a, i));
        size_t j = i;
        while (j > 0 && strcmp(json_string_value(json_array_get(a, j - 1)), json_string_value(key)) > 0) {
            json_array_set_new(a, j, json_incref(json_array_get(a, j - 1)));
            j--;
        }
        json_array_set_new(a, j, key);
    }
}

static void sum_metrics_add(h2_sum *s, const json_t *raw)
{
    if (!json_is_object(raw)) return;
    const char *key;
    json_t *val;
    json_object_foreach((json_t *)raw, key, val) {
        if (strcmp(key, "metric")) continue;
        const char *m = json_string_value(val);
        if (!m || !*m) continue;
        size_t i;
        json_t *e;
        json_array_foreach(s->metrics, i, e) if (!strcmp(json_string_value(e), m)) return;
        json_array_append_new(s->metrics, json_string(m));
    }
}

json_t *h2_summarise(const json_t *rows, const json_t *fell_back, const json_t *usd)
{
    h2_sum *v = NULL;
    size_t n = 0;
    size_t i;
    json_t *r;
    json_array_foreach(rows, i, r) {
        const char *mode = json_string_value(json_object_get(r, "mode"));
        json_int_t kjson = json_integer_value(json_object_get(r, "k"));
        int k = (int)kjson;
        if (!mode) mode = "";
        int idx = sum_find(v, n, mode, k);
        if (idx < 0) {
            h2_sum s = { .mode = strdup(mode), .k = k, .metrics = json_array() };
            v = realloc(v, (n + 1) * sizeof *v);
            v[n++] = s;
            idx = (int)(n - 1);
        }
        h2_sum *s = &v[idx];
        if (json_is_true(json_object_get(r, "graded"))) {
            s->n++;
            const json_t *frac = json_object_get(r, "frac");
            if (json_is_real(frac)) s->score_sum += json_number_value(frac);
            if (json_is_true(json_object_get(r, "all_pass"))) s->all_pass_sum += 1.0;
            const char *label = json_string_value(json_object_get(r, "label"));
            if (json_is_true(json_object_get(r, "chosen_is_base"))) s->kept_base++;
            else if (is_final(mode, k, label ? label : "")) s->chose_final++;
            else s->chose_candidate++;
            sum_metrics_add(s, json_object_get(r, "raw"));
        } else s->n_ungraded++;
    }
    qsort(v, n, sizeof *v, sum_cmp);

    json_t *out = json_array();
    for (i = 0; i < n; i++) {
        h2_sum *s = &v[i];
        char key[64];
        snprintf(key, sizeof key, "%s|%d", s->mode, s->k);
        const json_t *fb = fell_back ? json_object_get(fell_back, key) : NULL;
        const json_t *u = usd ? json_object_get(usd, key) : NULL;
        double score = -1.0, all_pass = -1.0;
        if (s->n) {
            score = round(100.0 * s->score_sum / (double)s->n * 100.0) / 100.0;
            all_pass = round(100.0 * s->all_pass_sum / (double)s->n * 100.0) / 100.0;
        }
        sort_strings(s->metrics);
        json_t *metrics = json_array();
        size_t j;
        json_t *e;
        json_array_foreach(s->metrics, j, e) json_array_append_new(metrics, json_string(json_string_value(e)));
        json_t *o = json_pack("{s:s,s:i,s:i,s:i,s:f,s:f,s:i,s:i,s:i,s:i,s:f,s:O}",
                              "mode", s->mode, "k", s->k, "n", s->n, "n_ungraded", s->n_ungraded,
                              "score", score, "all_pass", all_pass, "kept_base", s->kept_base,
                              "chose_final", s->chose_final, "chose_candidate", s->chose_candidate,
                              "fell_back", fb ? json_integer_value(fb) : 0, "usd",
                              u ? json_number_value(u) : 0.0, "metrics", metrics);
        json_decref(metrics);
        json_array_append_new(out, o);
        free(s->mode);
        json_decref(s->metrics);
    }
    free(v);
    return out;
}

/* Append text, prefixing a line separator when the buffer already holds a finished line.
 * Python's render joins lines with "\n" and adds no trailing newline; no text passed here
 * starts with "\n". */
/* Append a line, prefixing a single "\n" separator when the previous content
 * did not end with one. Mirrors Python's "
".join over non-empty lines. */
static void line(h2_sb *b, const json_t *s, const char *bench)
{
    const char *mode = json_string_value(json_object_get(s, "mode"));
    json_int_t k = json_integer_value(json_object_get(s, "k"));
    json_int_t n = json_integer_value(json_object_get(s, "n"));
    h2_sb_printf(b, "  %s k=%d: n= %2d | ", mode_name(mode), (int)k, (int)n);
    if (!n) {
        h2_sb_put(b, "no graded task");
        return;
    }
    double score = json_number_value(json_object_get(s, "score"));
    double all_pass = json_number_value(json_object_get(s, "all_pass"));
    if (bench && !strcmp(bench, "lab"))
        h2_sb_printf(b, "partial %6.2f%% | pass %5.1f%%", score, all_pass);
    else
        h2_sb_printf(b, "score %6.2f%%", score);
    h2_sb_printf(b, " | picked output: final %d / candidate %d / base %d",
                 (int)json_integer_value(json_object_get(s, "chose_final")),
                 (int)json_integer_value(json_object_get(s, "chose_candidate")),
                 (int)json_integer_value(json_object_get(s, "kept_base")));
    json_int_t fb = json_integer_value(json_object_get(s, "fell_back"));
    if (fb) h2_sb_printf(b, " | fell back %lld", (long long)fb);
    json_int_t ug = json_integer_value(json_object_get(s, "n_ungraded"));
    if (ug) h2_sb_printf(b, " | ungraded %lld", (long long)ug);
}

static void put_line(h2_sb *b, int *need_sep, const char *s)
{
    if (*need_sep && b->len > 0) h2_sb_put(b, "\n");
    h2_sb_put(b, s);
    *need_sep = strlen(s) > 0 && s[strlen(s) - 1] != '\n';
}

/* Insert Python's empty-list-element ("") before a block: a blank line. */
static void put_blank(h2_sb *b, int *need_sep)
{
    if (*need_sep && b->len > 0) h2_sb_put(b, "\n");
    h2_sb_put(b, "\n");
    *need_sep = 0;
}

char *h2_report_render(const json_t *summaries, const char *title, const char *bench)
{
    /* render orders lines by (k, mode); summarise returns (mode, k) order. */
    sort_summaries((json_t *)summaries);

    h2_sb b = { 0 };
    int need_sep = 0;
    if (title && *title) {
        put_line(&b, &need_sep, title);
        {
            long pad = 40L > (long)strlen(title) ? 40L : (long)strlen(title);
            char *rule = calloc(pad + 1, 1);
            for (long i = 0; i < pad; i++) rule[i] = '=';
            put_line(&b, &need_sep, rule);
            free(rule);
        }
    }
    size_t i;
    json_t *s;
    /* lines, sorted by (k, mode) */
    json_array_foreach(summaries, i, s) {
        h2_sb l = { 0 };
        line(&l, s, bench);
        char *lt = h2_sb_take(&l);
        put_line(&b, &need_sep, lt);
        free(lt);
    }

    /* NOTE at k=1: agg and seq are the same procedure there, so any gap is a noise floor. */
    {
        double agg_score = -1, seq_score = -1;
        int have = 0;
        json_array_foreach(summaries, i, s) {
            json_int_t k = json_integer_value(json_object_get(s, "k"));
            json_t *sc = json_object_get(s, "score");
            if (k != 1 || json_is_null(sc)) continue;
            const char *mode = json_string_value(json_object_get(s, "mode"));
            double v = json_number_value(sc);
            if (!strcmp(mode, "agg")) { agg_score = v; have++; }
            else if (!strcmp(mode, "seq")) { seq_score = v; have++; }
        }
        if (have == 2) {
            double gap = fabs(agg_score - seq_score);
            put_blank(&b, &need_sep);
            put_line(&b, &need_sep,
                     "  NOTE  at k=1 the parallel and sequential modes are the same procedure "
                     "(one INVARIANT draw, one DOMAIN draw, one composition).");
            h2_sb nb = { 0 };
            h2_sb_printf(&nb, "        The %.2f pt between them is therefore a NOISE FLOOR, not a "
                              "result -- an effect at k>=2 has to clear it.", gap);
            char *nt = h2_sb_take(&nb);
            put_line(&b, &need_sep, nt);
            free(nt);
        }
    }

    /* Warning loop 1: chose_final too rarely (mode-major order, as summarise returns). */
    json_array_foreach(summaries, i, s) {
        const char *mode = json_string_value(json_object_get(s, "mode"));
        json_int_t k = json_integer_value(json_object_get(s, "k"));
        json_int_t n = json_integer_value(json_object_get(s, "n"));
        json_int_t cf = json_integer_value(json_object_get(s, "chose_final"));
        if (n && (double)cf <= 0.25 * (double)n) {
            h2_sb wb = { 0 };
            h2_sb_printf(&wb, "  WARNING  %s k=%d: the mode's own final was chosen on only "
                             "%lld/%lld tasks. These records include outputs outside the "
                             "published pool of %d composed finals.", mode_name(mode), (int)k,
                             (long long)cf, (long long)n, (int)k);
            put_blank(&b, &need_sep);
            char *wt = h2_sb_take(&wb);
            put_line(&b, &need_sep, wt);
            free(wt);
        }
    }
    /* Warning loop 2: kept_base too often. */
    json_array_foreach(summaries, i, s) {
        const char *mode = json_string_value(json_object_get(s, "mode"));
        json_int_t k = json_integer_value(json_object_get(s, "k"));
        json_int_t n = json_integer_value(json_object_get(s, "n"));
        json_int_t kb = json_integer_value(json_object_get(s, "kept_base"));
        if (n && (double)kb >= 0.8 * (double)n) {
            h2_sb wb = { 0 };
            h2_sb_printf(&wb, "  WARNING  %s k=%d: selection chose a reference output on "
                             "%lld/%lld tasks, outside the published pool of %d composed outputs.",
                         mode_name(mode), (int)k, (long long)kb, (long long)n, (int)k);
            put_blank(&b, &need_sep);
            char *wt = h2_sb_take(&wb);
            put_line(&b, &need_sep, wt);
            free(wt);
        }
    }
    /* Warning loop 3: fell_back stages. */
    json_array_foreach(summaries, i, s) {
        const char *mode = json_string_value(json_object_get(s, "mode"));
        json_int_t k = json_integer_value(json_object_get(s, "k"));
        json_int_t fb = json_integer_value(json_object_get(s, "fell_back"));
        if (fb) {
            h2_sb wb = { 0 };
            h2_sb_printf(&wb, "  WARNING  %s k=%d: %lld stage(s) fell back to the inherited "
                             "harness. Inspect the stage errors when interpreting these results.",
                         mode_name(mode), (int)k, (long long)fb);
            put_blank(&b, &need_sep);
            char *wt = h2_sb_take(&wb);
            put_line(&b, &need_sep, wt);
            free(wt);
        }
    }
    /* Warning loop 4: mixed scoring units. */
    json_array_foreach(summaries, i, s) {
        const char *mode = json_string_value(json_object_get(s, "mode"));
        json_int_t k = json_integer_value(json_object_get(s, "k"));
        json_t *metrics = json_object_get(s, "metrics");
        if (json_is_array(metrics) && json_array_size(metrics) > 1) {
            h2_sb mb = { 0 };
            h2_sb_put(&mb, "  WARNING  ");
            h2_sb_put(&mb, mode_name(mode));
            h2_sb_printf(&mb, " k=%d: graded rows carry MIXED scoring units (", (int)k);
            size_t j;
            json_t *e;
            json_array_foreach(metrics, j, e) {
                if (j) h2_sb_put(&mb, ", ");
                h2_sb_put(&mb, json_string_value(e));
            }
            h2_sb_put(&mb, "). The score averages weighted points with unweighted criteria "
                          "counts (about 20 pt apart on JobBench); re-judge the fallback rows "
                          "before comparing this line with any published number.");
            put_blank(&b, &need_sep);
            char *mt = h2_sb_take(&mb);
            put_line(&b, &need_sep, mt);
            free(mt);
        }
    }
    return h2_sb_take(&b);
}
