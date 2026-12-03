/* test_h2_core.c - the C ledger and context tree (h2/h2_ledger.c, h2/h2_context.c) against
 * Harness² ledger.py and context.py (tests/fixtures-h2/h2_core_golden.json, made by
 * tools/h2/golden_core.py). */
#include "h2_context.h"
#include "h2_ledger.h"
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

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_core_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_core");
    size_t i;
    json_t *v;

    json_array_foreach(json_object_get(g, "ledger"), i, v) {
        const char *name = json_string_value(json_object_get(v, "name"));
        h2_ledger *l = h2_ledger_new("seq", "task-7", (int)json_integer_value(json_object_get(v, "k")));
        size_t j;
        json_t *op;
        json_array_foreach(json_object_get(v, "ops"), j, op) {
            const char *lab = json_string_value(json_array_get(op, 1));
            double usd = json_number_value(json_array_get(op, 2));
            if (!strcmp(json_string_value(json_array_get(op, 0)), "r")) h2_ledger_rollout(l, lab, usd, 0);
            else h2_ledger_session(l, lab, usd, 0, (int)json_integer_value(json_array_get(op, 3)));
        }
        char *e = h2_ledger_check(l);
        json_t *want = json_object_get(v, "err");
        char what[64];
        snprintf(what, sizeof what, "ledger %s check", name);
        if (json_is_null(want)) CHECK(e == NULL, "%s passes (got %s)", what, e ? e : "");
        else same_text(what, e, json_string_value(want));
        free(e);
        json_t *d = h2_ledger_dict(l);
        CHECK(same_json(d, json_object_get(v, "dict")), "ledger %s dict", name);
        if (!same_json(d, json_object_get(v, "dict"))) {
            char *a = json_dumps(d, JSON_SORT_KEYS), *b = json_dumps(json_object_get(v, "dict"), JSON_SORT_KEYS);
            printf("  got  %s\n  want %s\n", a, b);
            free(a); free(b);
        }
        json_decref(d);
        h2_ledger_free(l);
    }

    json_array_foreach(json_object_get(g, "fnmatch"), i, v) {
        const char *n = json_string_value(json_array_get(v, 0)), *p = json_string_value(json_array_get(v, 1));
        CHECK(h2_fnmatch(n, p) == json_is_true(json_array_get(v, 2)), "fnmatch('%s', '%s')", n, p);
    }

    const char *name;
    json_object_foreach(json_object_get(g, "contexts"), name, v) {
        json_t *c = json_object_get(v, "in"), *want = json_object_get(v, "out");
        /* the Python adapter raised FileNotFoundError for a missing trajectory */
        json_t *rolls = json_array();
        size_t j;
        json_t *r;
        json_array_foreach(json_object_get(c, "rollouts"), j, r) {
            json_t *x = json_deep_copy(r);
            if (json_object_get(x, "trajectory_error")) {
                char e[200];
                snprintf(e, sizeof e, "FileNotFoundError: no trajectory in %s", json_string_value(json_object_get(x, "label")));
                json_object_set_new(x, "trajectory_error", json_string(e));
            }
            json_array_append_new(rolls, x);
        }
        h2_ctx_in in = { "Do task t7.\nCarefully.", json_object_get(c, "source"), json_object_get(c, "decisions"),
                         rolls, json_object_get(c, "harness"), json_object_get(c, "library"), json_object_get(c, "globs") };
        char *err = NULL, what[96];
        h2_ctx *t = h2_context_build(&in, &err);
        snprintf(what, sizeof what, "context %s", name);
        if (json_object_get(want, "err")) {
            CHECK(t == NULL, "%s refused", what);
            same_text(what, err, json_string_value(json_object_get(want, "err")));
        } else if (!t) CHECK(0, "%s built: %s", what, err ? err : "?");
        else {
            CHECK(json_equal(t->files, json_object_get(want, "files")), "%s files (%zu, want %zu)", what,
                  json_object_size(t->files), json_object_size(json_object_get(want, "files")));
            const char *f;
            json_t *x;
            json_object_foreach(json_object_get(want, "files"), f, x) {
                char w2[200];
                snprintf(w2, sizeof w2, "%s %s", what, f);
                same_text(w2, json_string_value(json_object_get(t->files, f)), json_string_value(x));
            }
            CHECK(json_equal(t->rollouts, json_object_get(want, "rollouts")), "%s rollouts", what);
            CHECK(json_equal(t->deliverables, json_object_get(want, "deliverables")), "%s deliverables", what);
            CHECK(json_equal(t->failed, json_object_get(want, "failed")), "%s failed", what);
            CHECK(t->harness_files == json_integer_value(json_object_get(want, "harness_files")) &&
                  t->source_files == json_integer_value(json_object_get(want, "source_files")) &&
                  t->decisions == json_integer_value(json_object_get(want, "decisions")) &&
                  t->library == json_is_true(json_object_get(want, "library")), "%s counts", what);
            char *lay = h2_context_layout(t), *mis = h2_context_mission(t, "  Improve the harness.\n");
            same_text("layout", lay, json_string_value(json_object_get(want, "layout")));
            same_text("mission", mis, json_string_value(json_object_get(want, "mission")));
            free(lay);
            free(mis);
        }
        free(err);
        h2_context_free(t);
        json_decref(rolls);
    }

    json_object_foreach(json_object_get(g, "tree_verdicts"), name, v) {
        char *e = h2_tree_verdict_problem(json_object_get(v, "tree")), what[64];
        snprintf(what, sizeof what, "tree verdict %s", name);
        if (json_is_null(json_object_get(v, "err"))) CHECK(e == NULL, "%s clean (got %s)", what, e ? e : "");
        else same_text(what, e, json_string_value(json_object_get(v, "err")));
        free(e);
    }
    json_decref(g);
    return t_done("h2_core");
}
