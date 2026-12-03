/* test_h2_prompts.c - the C prompts (h2/h2_prompts.c) against Harness² prompts.py
 * (tests/fixtures-h2/h2_prompts_golden.json, made by tools/h2/golden_prompts.py). */
#include "h2_prompts.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void same_text(const char *what, const char *got, const char *want)
{
    size_t i = 0;
    if (got && want) while (got[i] && got[i] == want[i]) i++;
    CHECK(got && want && !strcmp(got, want), "%s (at %zu: got '%.50s' want '%.50s')", what, i,
          got ? got + i : "(null)", want ? want + i : "(null)");
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_prompts_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_prompts");
    const char *name, *key;
    json_t *v, *want;

    json_object_foreach(json_object_get(g, "bad"), name, v) {
        h2_bench bp;
        char *err = NULL;
        json_t *b = NULL;
        if (!strcmp(name, "measure")) b = json_pack("{s:s}", "work", "Maximise the Score.");
        else if (!strcmp(name, "pack")) b = json_pack("{s:s,s:s}", "work", "x", "prompt_pack", "other");
        else b = json_pack("{s:s,s:s}", "work", "x", "dom_levers", "Read the RUBRIC");
        int rc = h2_bench_from_json(&bp, b, &err);
        CHECK(rc == -1 && err && !strcmp(err, json_string_value(v)), "bad bench %s: %s", name, err ? err : "(accepted)");
        free(err);
        json_decref(b);
    }
    json_object_foreach(json_object_get(g, "prompts"), name, v) {
        h2_bench bp;
        char *err = NULL;
        CHECK(h2_bench_from_json(&bp, json_object_get(json_object_get(g, "benches"), name), &err) == 0, "bench %s: %s", name, err ? err : "");
        json_object_foreach(v, key, want) {
            char d[8] = "", kind[16] = "", what[160];
            int a = 0, b = 0, c = 0;
            char *got = NULL;
            const char *w = json_string_value(want);
            if (sscanf(key, "propose:%3[A-Z]:%d:%d:%d", d, &a, &b, &c) == 4) got = h2_prompt_propose(&bp, d, a, b, c, &err);
            else if (sscanf(key, "aggregate:%d:%d", &a, &b) == 2) got = h2_prompt_aggregate(&bp, a, b, &err);
            else if (sscanf(key, "compose:%d:%d", &a, &b) == 2) got = h2_prompt_compose_round(&bp, a, b, &err);
            else if (sscanf(key, "select:%d:%15[a-z]:", &a, kind) == 2) {
                got = h2_prompt_select(&bp, a, kind, json_string_value(json_object_get(want, "note")), &err);
                w = json_string_value(json_object_get(want, "out"));
            } else if (!strcmp(key, "experience")) got = h2_prompt_experience(&bp, &err);
            snprintf(what, sizeof what, "%s %s", name, key);
            same_text(what, got, w);
            free(got);
        }
        char *e = NULL;
        CHECK(!h2_prompt_propose(&bp, "XYZ", 1, 1, 0, &e) && e && strstr(e, "unknown proposal dimension 'XYZ'"), "bad dim %s", name);
        free(e);
        e = NULL;
        CHECK(!h2_prompt_select(&bp, 2, "odd", "", &e) && e && strstr(e, "unknown pool_kind 'odd'"), "bad pool %s", name);
        free(e);
        free(err);
        h2_bench_free(&bp);
    }
    h2_bench bp;
    json_t *tts = json_pack("{s:s,s:s}", "work", "x", "prompt_pack", "tts");
    char *e = NULL;
    CHECK(h2_bench_from_json(&bp, tts, &e) == 0, "tts bench accepted");
    CHECK(!h2_prompt_aggregate(&bp, 1, 1, &e) && e, "tts refused");
    char *seq = h2_prompt_propose(&bp, "INV", 1, 1, 2, &e);
    CHECK(seq != NULL, "tts with a round uses the adapt text, as in prompts.py");
    free(seq);
    free(e);
    h2_bench_free(&bp);
    json_decref(tts);
    json_decref(g);
    return t_done("h2_prompts");
}
