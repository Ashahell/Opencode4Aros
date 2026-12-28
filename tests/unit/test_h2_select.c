/* test_h2_select.c - the C selection, unified diff and context pools (h2/h2_select.c,
 * h2/h2_diff.c, h2/h2_context.c) against Harness² selection.py, context.py and CPython's
 * difflib (tests/fixtures-h2/h2_select_golden.json, made by tools/h2/golden_select.py). */
#include "h2_context.h"
#include "h2_diff.h"
#include "h2_select.h"
#include "h2_tree.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void same_text(const char *what, const char *got, const char *want)
{
    size_t i = 0;
    if (got && want) while (got[i] && got[i] == want[i]) i++;
    CHECK(got && want && !strcmp(got, want), "%s (at %zu: got '%.60s' want '%.60s')", what, i,
          got ? got + i : "(null)", want ? want + i : "(null)");
}

static int same_json(const json_t *a, const json_t *b)
{
    if (json_is_number(a) && json_is_number(b)) return json_number_value(a) == json_number_value(b);
    if (json_is_object(a) && json_is_object(b)) {
        if (json_object_size(a) != json_object_size(b)) return 0;
        const char *k;
        json_t *v;
        json_object_foreach((json_t *)a, k, v) if (!same_json(v, json_object_get(b, k))) return 0;
        return 1;
    }
    return json_equal(a, b);
}

static void same_files(const char *what, const json_t *got, const json_t *want)
{
    CHECK(json_object_size(got) == json_object_size(want), "%s: %zu files, want %zu", what, json_object_size(got),
          json_object_size(want));
    const char *f;
    json_t *x;
    json_object_foreach((json_t *)want, f, x) {
        char w[200];
        snprintf(w, sizeof w, "%s %s", what, f);
        same_text(w, json_string_value(json_object_get(got, f)), json_string_value(x));
    }
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_select_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_select");
    size_t i;
    json_t *v;

    json_array_foreach(json_object_get(g, "diffs"), i, v) {
        h2_sb d = { 0 };
        h2_unified_diff(&d, json_string_value(json_array_get(v, 0)), json_string_value(json_array_get(v, 1)), "current/x", "c1/x");
        char what[32];
        snprintf(what, sizeof what, "diff %zu", i);
        same_text(what, h2_sb_take(&d), json_string_value(json_array_get(v, 2)));
        free(d.p);
    }

    json_array_foreach(json_object_get(g, "anon"), i, v) {
        char *a = h2_anon_id((int)json_integer_value(json_array_get(v, 0)));
        same_text("anon id", a, json_string_value(json_array_get(v, 1)));
        free(a);
    }

    json_array_foreach(json_object_get(g, "ids"), i, v) {
        json_t *m = h2_assign_ids(json_object_get(v, "labels"), json_string_value(json_object_get(v, "task")),
                                  (int)json_integer_value(json_object_get(v, "k")), json_string_value(json_object_get(v, "mode")));
        CHECK(json_equal(m, json_object_get(v, "map")), "assign_ids %s", json_string_value(json_object_get(v, "task")));
        json_decref(m);
    }

    json_array_foreach(json_object_get(g, "choices"), i, v) {
        char *why = NULL, *id = h2_parse_choice(json_string_value(json_array_get(v, 0)), &why);
        const char *want = json_string_value(json_array_get(v, 1));
        CHECK(want ? id && !strcmp(id, want) : !id, "choice %zu: got %s want %s", i, id ? id : "None", want ? want : "None");
        same_text("why", why, json_string_value(json_array_get(v, 2)));
        free(id);
        free(why);
    }

    json_array_foreach(json_object_get(g, "selections"), i, v) {
        const char *name = json_string_value(json_object_get(v, "name")), *kind = json_string_value(json_object_get(v, "kind"));
        h2_bench bp;
        char *err = NULL, what[96];
        CHECK(!h2_bench_from_json(&bp, json_object_get(v, "bench"), &err), "bench %s", err ? err : "");
        json_t *globs = json_pack("[s]", "answers/*");
        h2_selection sel;
        h2_sel_job job;
        int rc = h2_selection_prepare(&bp, "t9", "Do task t9.\nCarefully.", json_object_get(v, "source"), globs,
                                      (int)json_integer_value(json_object_get(v, "k")), "seq", json_object_get(v, "candidates"),
                                      kind, &sel, &job);
        json_t *seen = json_object_get(v, "seen");
        snprintf(what, sizeof what, "selection %s", name);
        if (json_is_string(json_object_get(v, "raised"))) {
            CHECK(rc != 0, "%s refused", what);
            same_text(what, sel.error, json_string_value(json_object_get(v, "raised")));
        } else {
            if (json_is_object(seen)) {
                CHECK(rc == 0, "%s prepared: %s", what, sel.error ? sel.error : "");
                same_text("mission", job.mission, json_string_value(json_object_get(seen, "mission")));
                same_files(what, job.files, json_object_get(seen, "files"));
                const char *reply = json_string_value(json_object_get(v, "reply"));
                h2_selection_finish(&sel, &job, kind, reply, json_string_value(json_object_get(v, "proposer_error")),
                                    json_number_value(json_object_get(v, "usd")));
            } else CHECK(rc != 0, "%s: nothing to choose", what);
            json_t *d = h2_selection_dict(&sel), *want = json_object_get(v, "record");
            CHECK(same_json(d, want), "%s record", what);
            if (!same_json(d, want)) {
                char *a = json_dumps(d, JSON_SORT_KEYS), *b = json_dumps(want, JSON_SORT_KEYS);
                printf("  got  %s\n  want %s\n", a, b);
                free(a);
                free(b);
            }
            json_decref(d);
        }
        h2_sel_job_free(&job);
        h2_selection_free(&sel);
        h2_bench_free(&bp);
        json_decref(globs);
        free(err);
    }

    /* trivial selection */
    {
        json_t *c = json_pack("[{s:s,s:s,s:b,s:b,s:s}]", "label", "c1", "run_id", "ns/t/c1", "ok", 1, "delivered", 1, "deliverable", "x");
        h2_selection sel;
        CHECK(h2_trivial_selection("t", 1, "seq", c, &sel) == 0 && sel.ok && !strcmp(sel.chosen_label, "c1") &&
              !strcmp(sel.chosen_run_id, "ns/t/c1") && sel.trivial, "trivial selection");
        h2_selection_free(&sel);
        json_decref(c);
    }

    /* the experience session's evidence: flat, non-empty texts for every stage and every run */
    {
        json_t *runs = json_object(), *trees = json_object(), *cands = json_array(), *x;
        const char *labels[] = { "base1", "inv1", "dom1", "c1", "c2" }, *f;
        for (int n = 0; n < 5; n++) {
            char t[32];
            snprintf(t, sizeof t, "report of %s", labels[n]);
            json_t *r = json_pack("{s:s,s:b,s:b,s:s}", "label", labels[n], "ok", 1, "delivered", 1, "deliverable", t);
            if (n > 2) json_array_append(cands, r);
            json_object_set_new(runs, labels[n], r);
            snprintf(t, sizeof t, "rules of %s", labels[n]);
            if (n) json_object_set_new(trees, labels[n], json_pack("{s:s}", "skills/a/SKILL.md", t));
        }
        json_t *bt = json_pack("{s:s}", "guardrails.md", "base rules"), *dec = json_pack("{s:s}", "dom1", "why dom1");
        json_t *c = h2_reflect_context("t", "do it", "seq", 2, "c1", "A is better", cands, runs, trees, bt, dec);
        static const struct { const char *rel, *text; } want[] = {
            { "task.md", "do it" }, { "harness/skills/a/SKILL.md", "rules of c1" }, { "base_harness/guardrails.md", "base rules" },
            { "pool/inv1/harness/skills/a/SKILL.md", "rules of inv1" }, { "pool/dom1/harness/skills/a/SKILL.md", "rules of dom1" },
            { "pool/c2/harness/skills/a/SKILL.md", "rules of c2" }, { "deliverables/base1.md", "report of base1" },
            { "deliverables/dom1.md", "report of dom1" }, { "deliverables/c1.md", "report of c1" }, { "decisions/dom1.md", "why dom1" } };
        for (size_t n = 0; n < sizeof want / sizeof *want; n++)
            same_text(want[n].rel, json_string_value(json_object_get(c, want[n].rel)), want[n].text);
        json_object_foreach(c, f, x) CHECK(json_string_length(x) > 0, "%s is a text", f);
        CHECK(json_object_size(c) == 13, "evidence: %zu files", json_object_size(c));
        json_t *ad = json_loads(json_string_value(json_object_get(c, "adoption.json")), 0, NULL);
        json_t *lab = json_pack("[s,s]", "c1", "c2"), *ids = h2_assign_ids(lab, "t", 2, "seq");
        CHECK(json_equal(json_object_get(ad, "id_map"), ids), "the ids the selector used");
        json_decref(ids); json_decref(lab); json_decref(ad); json_decref(c); json_decref(dec); json_decref(bt);
        json_decref(cands); json_decref(trees); json_decref(runs);
    }

    const char *name;
    json_object_foreach(json_object_get(g, "contexts"), name, v) {
        json_t *c = json_object_get(v, "in"), *want = json_object_get(v, "out");
        json_t *pool = json_array(), *p;
        size_t j;
        json_array_foreach(json_object_get(c, "pool"), j, p) {
            const char *label = json_string_value(json_array_get(p, 0));
            json_t *e = json_pack("{s:s,s:O}", "label", label, "harness", json_array_get(p, 1)), *r = json_array_get(p, 2);
            if (json_is_object(r)) {
                if (json_object_get(r, "trajectory")) {
                    json_object_set(e, "trajectory", json_object_get(r, "trajectory"));
                    json_object_set(e, "deliverable", json_object_get(r, "deliverable"));
                } else {
                    char t[64];
                    snprintf(t, sizeof t, "no trajectory in %s", label);
                    json_object_set_new(e, "error", json_string(t));
                }
            }
            json_array_append_new(pool, e);
        }
        json_t *rolls = json_pack("[{s:s,s:s,s:s}]", "label", "base1", "trajectory", "[ASSISTANT] base", "deliverable", "41");
        h2_ctx_in in = { .task = "Do task t7.\nCarefully.", .decisions = json_object_get(c, "decisions"), .rollouts = rolls,
                         .harness = json_object_get(c, "harness"), .leak_globs = json_object_get(c, "globs"), .pool = pool };
        char *err = NULL, what[96];
        h2_ctx *t = h2_context_build(&in, &err);
        snprintf(what, sizeof what, "context %s", name);
        if (json_object_get(want, "err")) {
            CHECK(t == NULL, "%s refused", what);
            same_text(what, err, json_string_value(json_object_get(want, "err")));
        } else if (!t) CHECK(0, "%s built: %s", what, err ? err : "?");
        else {
            same_files(what, t->files, json_object_get(want, "files"));
            CHECK(json_equal(t->pool, json_object_get(want, "pool")), "%s pool labels", what);
            char *lay = h2_context_layout(t);
            same_text("layout", lay, json_string_value(json_object_get(want, "layout")));
            free(lay);
        }
        free(err);
        h2_context_free(t);
        json_decref(rolls);
        json_decref(pool);
    }

    json_decref(g);
    return t_done("h2_select");
}
