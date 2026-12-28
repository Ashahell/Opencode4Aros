/* h2_par.c - see h2_par.h. Derived from Harness² (Copyright 2026 Google LLC), Apache License
 * 2.0. */
#include "h2_par.h"
#include "h2_context.h"
#include "h2_stage.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const h2_surface *S = &h2_opencode_surface;

static char *run_id(const h2_par_in *in, const char *label)
{
    h2_sb b = { 0 };
    h2_sb_printf(&b, "%s/%s/%s", in->ns, in->task_id, label);
    return h2_sb_take(&b);
}

/* _roll: a rollout, recorded */
static void roll(const h2_par_in *in, h2_mode *m, const char *label, const json_t *tree)
{
    char *rid = run_id(in, label);
    printf("h2par: rollout %s\n", label);
    fflush(stdout);
    json_t *rv = in->exec(in->self, label, tree, rid);
    printf("h2par: rollout %s %s%s%s\n", label, json_is_true(json_object_get(rv, "delivered")) ? "delivered" : "delivered nothing",
           *(json_string_value(json_object_get(rv, "error")) ? json_string_value(json_object_get(rv, "error")) : "") ? ": " : "",
           json_string_value(json_object_get(rv, "error")) ? json_string_value(json_object_get(rv, "error")) : "");
    fflush(stdout);
    json_object_set_new(m->rollouts, label, rv);
    h2_ledger_rollout(m->ledger, label, 0, 0);
    free(rid);
}

/* a pool entry (label, harness as written, its rollout) */
static json_t *pool_entry(const h2_mode *m, const char *label)
{
    json_t *e = json_pack("{s:s,s:o}", "label", label, "harness", h2_tree_files(S, json_object_get(m->trees, label), 1));
    const json_t *rv = json_object_get(m->rollouts, label);
    if (rv) {
        const json_t *t = json_object_get(rv, "trajectory");
        if (json_is_string(t)) {
            json_object_set(e, "trajectory", (json_t *)t);
            json_object_set(e, "deliverable", json_object_get(rv, "deliverable"));
        } else {
            const char *err = json_string_value(json_object_get(rv, "error"));
            json_object_set_new(e, "error", json_string(err && *err ? err : "no run directory"));
        }
    }
    return e;
}

/* {label: notes or error} over the stages so far */
static json_t *decisions(const h2_mode *m)
{
    json_t *d = json_object(), *s;
    size_t i;
    json_array_foreach(m->stages, i, s) {
        const char *notes = json_string_value(json_object_get(s, "notes"));
        json_object_set_new(d, json_string_value(json_object_get(s, "label")),
                            json_string(notes && *notes ? notes : json_string_value(json_object_get(s, "_error_full"))));
    }
    return d;
}

static void record(h2_mode *m, h2_stage *st)
{
    h2_ledger_session(m->ledger, st->label, st->usd, st->cached, st->attempts);
    const char *e = st->error ? st->error : "";
    size_t i = 0;
    long c = 0;
    for (; e[i]; i++) if (((unsigned char)e[i] & 0xC0) != 0x80 && c++ == 400) break;
    json_t *d = json_pack("{s:s,s:s,s:b,s:b,s:i,s:f,s:b,s:s,s:s%,s:s}", "label", st->label, "dim", st->dim,
                          "fell_back", st->fell_back, "kept_base", st->kept_base, "attempts", st->attempts, "usd", st->usd,
                          "cached", st->cached, "notes", st->notes ? st->notes : "", "error", e, i, "_error_full", e);
    json_object_set_new(d, "execution_failed", json_boolean(st->execution_failed));
    json_array_append_new(m->stages, d);
    json_object_set(m->trees, st->label, st->tree);
    printf("h2par: stage %s %s%s%s\n", st->label,
           st->fell_back ? "fell back" : st->kept_base ? "kept the base" : "edited the harness",
           st->fell_back ? ": " : "", st->fell_back ? e : "");
    fflush(stdout);
}

static int stage(const h2_par_in *in, h2_mode *m, const char *label, const char *dim, const char *job,
                 const json_t *current, const json_t *pool)
{
    json_t *dec = decisions(m);
    h2_ctx_in ci = { .task = in->task, .source = in->source, .decisions = dec, .rollouts = in->base,
                     .harness = current, .leak_globs = in->leak_globs, .pool = pool,
                     .library = in->library };
    printf("h2par: stage %s (%s)\n", label, dim);
    fflush(stdout);
    h2_stage st;
    h2_run_stage(in->n, in->ch, label, dim, job, &ci, in->allow_subagents, &st);
    record(m, &st);
    h2_stage_free(&st);
    json_decref(dec);
    return 0;
}

int h2_run_parallel(const h2_par_in *in, h2_mode *m)
{
    memset(m, 0, sizeof *m);
    m->stages = json_array();
    m->trees = json_object();
    m->rollouts = json_object();
    m->finals = json_array();
    m->errors = json_array();
    m->ledger = h2_ledger_new("agg", in->task_id, in->k);
    size_t i;
    json_t *r;
    json_array_foreach(in->base, i, r) {
        const char *label = json_string_value(json_object_get(r, "label"));
        h2_ledger_rollout(m->ledger, label, 0, 0);
        json_object_set(m->rollouts, label, r);
    }

    /* 2k independent INV/DOM proposals over the shared base evidence */
    json_t *history = json_array();
    for (int t = 1; t <= in->k; t++) {
        char inv[32], dom[32];
        snprintf(inv, sizeof inv, "inv%d", t);
        snprintf(dom, sizeof dom, "dom%d", t);
        const char *labels[2] = { inv, dom }, *dims[2] = { "INV", "DOM" };
        for (int s = 0; s < 2; s++) {
            char *err = NULL, *job = h2_prompt_propose(in->bp, dims[s], in->k, t, 0, &err);
            if (!job) {
                json_array_append_new(m->errors, json_string(err ? err : "no job"));
                free(err);
                json_decref(history);
                return -1;
            }
            stage(in, m, labels[s], dims[s], job, in->base_tree, NULL);
            free(job);
        }
        roll(in, m, inv, json_object_get(m->trees, inv));
        roll(in, m, dom, json_object_get(m->trees, dom));
        json_array_append_new(history, pool_entry(m, inv));
        json_array_append_new(history, pool_entry(m, dom));
    }

    /* k independent AGG compositions over the whole candidate pool */
    for (int t = 1; t <= in->k; t++) {
        char ck[32];
        snprintf(ck, sizeof ck, "agg%d", t);
        char *err = NULL;
        char *job = h2_prompt_aggregate(in->bp, in->k, t, &err);
        if (!job) {
            json_array_append_new(m->errors, json_string(err ? err : "no job"));
            free(err);
            json_decref(history);
            return -1;
        }
        stage(in, m, ck, "AGG", job, in->base_tree, history);
        free(job);
        roll(in, m, ck, json_object_get(m->trees, ck));
        json_array_append_new(history, pool_entry(m, ck));
        json_array_append_new(m->finals, json_string(ck));
    }

    /* line-jaccard diversity among the k composed finals */
    json_t *aggs = json_object();
    for (int t = 1; t <= in->k; t++) {
        char ck[32];
        snprintf(ck, sizeof ck, "agg%d", t);
        json_object_set(aggs, ck, json_object_get(m->trees, ck));
    }
    m->similarity = h2_diversity(aggs);
    json_decref(aggs);
    json_decref(history);

    char *bad = h2_ledger_check(m->ledger);
    if (bad) {
        json_array_append_new(m->errors, json_string(bad));
        free(bad);
        return -1;
    }
    return json_array_size(m->errors) ? -1 : 0;
}
