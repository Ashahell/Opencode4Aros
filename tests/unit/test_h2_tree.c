/* test_h2_tree.c - the C harness tree (h2/h2_tree.c) against answers from Harness² tree.py
 * (tests/fixtures-h2/h2_tree_golden.json, made by tools/h2/golden_tree.py). */
#include "h2_tree.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static const h2_surface *S = &h2_opencode_surface;

static int same_json(const json_t *a, const json_t *b)
{
    /* numbers: an integer 1 and a real 1.0 are the same answer */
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
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_tree_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_tree");
    json_t *cases = json_object_get(g, "cases");
    const char *k;
    json_t *v;

    json_object_foreach(json_object_get(g, "normalize"), k, v) {
        char out[256];
        int rc = h2_normalize_rel(k, out, sizeof out);
        if (json_is_null(v)) CHECK(rc == -1, "normalize '%s' rejected", k);
        else CHECK(rc == 0 && !strcmp(out, json_string_value(v)), "normalize '%s' -> '%s' (got '%s')", k, json_string_value(v), rc ? "ERR" : out);
    }
    json_object_foreach(json_object_get(g, "allowed"), k, v)
        CHECK(h2_is_allowed(S, k) == json_is_true(v), "allowed '%s' = %d", k, json_is_true(v));

    for (int nosub = 0; nosub < 2; nosub++)
        json_object_foreach(json_object_get(g, nosub ? "validate_nosub" : "validate"), k, v) {
            char *err = NULL;
            json_t *c = h2_validate(S, json_object_get(cases, k), !nosub, 0, &err);
            json_t *ok = json_object_get(v, "ok");
            if (ok) {
                CHECK(c && same_json(c, ok), "validate%s %s census", nosub ? " (no subagents)" : "", k);
                if (c && !same_json(c, ok)) { char *a = json_dumps(c, 0), *b = json_dumps(ok, 0); printf("  got %s\n  want %s\n", a, b); free(a); free(b); }
            } else {
                const char *want = json_string_value(json_object_get(v, "err"));
                CHECK(!c && err && !strcmp(err, want), "validate%s %s error", nosub ? " (no subagents)" : "", k);
                if (!err || strcmp(err, want)) printf("  got  %s\n  want %s\n", err ? err : "(none)", want);
            }
            json_decref(c);
            free(err);
        }

    json_object_foreach(json_object_get(g, "autotrigger"), k, v) {
        int tight = !strcmp(k, "tight");
        json_t *t = json_deep_copy(json_object_get(cases, tight ? "untriggered" : k));
        if (!tight) {
            json_object_set_new(t, "skills/zed/SKILL.md", json_string("---\nname: zed\ndescription:   Does z things.. \n---\n"));
            json_object_set_new(t, "skills/nodesc/SKILL.md", json_string("---\nname: nodesc\n---\n"));
        }
        json_t *fixed = h2_autotrigger(S, t, tight ? 10 : 0);
        CHECK(json_equal(fixed, json_object_get(v, "fixed")), "autotrigger %s names", k);
        json_t *gr = json_object_get(t, "guardrails.md"), *want = json_object_get(v, "guardrails");
        CHECK(json_is_null(want) ? gr == NULL : (gr && json_equal(gr, want)), "autotrigger %s guardrails: %s", k,
              json_string_value(gr) ? json_string_value(gr) : "(none)");
        json_decref(fixed);
        json_decref(t);
    }

    json_t *plain = json_object_get(cases, "plain"), *after = json_deep_copy(plain);
    json_object_set_new(after, "guardrails.md", json_string("changed"));
    json_object_set_new(after, "scripts/new.py", json_string("x"));
    json_object_del(after, "plugin/gate.ts");
    json_t *d = h2_diff_summary(S, plain, after);
    CHECK(same_json(d, json_object_get(g, "diff")), "diff summary");
    json_decref(d);
    json_decref(after);

    json_t *trees = json_pack("{s:O,s:O,s:O,s:{s:s}}", "a", plain, "b", plain, "c", json_object_get(cases, "untriggered"),
                              "d", "systemprompt.md", "Be careful.\r\nmore\rlast\n\n");
    json_t *dv = h2_diversity(trees);
    CHECK(same_json(dv, json_object_get(g, "diversity")), "diversity");
    if (!same_json(dv, json_object_get(g, "diversity"))) { char *a = json_dumps(dv, 0); printf("  got %s\n", a); free(a); }
    json_decref(dv);
    json_decref(trees);

    /* write, then read back: the same tree; stubs written but not read; off-surface files kept */
#ifdef __AROS__
    char dir[] = "T:h2tree";
    if (system("delete T:h2tree ALL QUIET >NIL:")) {}
    CHECK(mkdir(dir, 0755) == 0, "temp dir");
#else
    char dir[] = "/tmp/h2treeXXXXXX";
    CHECK(mkdtemp(dir) != NULL, "temp dir");
#endif
    char extra[300];
    snprintf(extra, sizeof extra, "%s/notes.txt", dir);
    FILE *f = fopen(extra, "w");
    if (f) { fputs("keep me", f); fclose(f); }
    CHECK(h2_write_tree(S, plain, dir, 1) == 0, "write tree");
    json_t *rej = json_array();
    json_t *back = h2_read_tree(S, dir, rej);
    /* the always-on files missing from the tree come back empty */
    json_t *want = json_deep_copy(plain);
    json_object_set_new(want, "LongTermMEMORY.md", json_string(""));
    json_object_set_new(want, "tool_descriptions/tool_guidance.md", json_string(""));
    CHECK(json_equal(back, want), "read back the same tree (%zu files)", json_object_size(back));
    CHECK(json_array_size(rej) == 1 && !strcmp(json_string_value(json_array_get(rej, 0)), "notes.txt"), "notes.txt off the surface");
    snprintf(extra, sizeof extra, "%s/skills/README.md", dir);
    CHECK(access(extra, F_OK) == 0, "stub written");
    /* writing a smaller tree removes the editable files that are gone */
    json_t *small = json_pack("{s:s}", "systemprompt.md", "only");
    CHECK(h2_write_tree(S, small, dir, 0) == 0, "rewrite tree");
    json_t *back2 = h2_read_tree(S, dir, NULL);
    CHECK(json_object_size(back2) == 4 && !json_object_get(back2, "scripts/run_it.py"), "old files removed (%zu)", json_object_size(back2));
    CHECK(access(extra, F_OK) != 0, "stubs removed without stubs");
    json_decref(small); json_decref(back2); json_decref(want); json_decref(back); json_decref(rej);
    char cmd[400];
#ifdef __AROS__
    snprintf(cmd, sizeof cmd, "delete %s ALL QUIET >NIL:", dir);
#else
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
#endif
    if (system(cmd)) {}

    json_decref(g);
    return t_done("h2_tree");
}
