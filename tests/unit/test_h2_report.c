/* test_h2_report.c - Harness² reports (h2/h2_report.c) against golden output
 * (tests/fixtures-h2/h2_report_golden.json). */
#include "h2_report.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_report_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_report");

    const json_t *rows = json_object_get(g, "rows");
    const json_t *fell_back = json_object_get(g, "fell_back");
    const json_t *usd = json_object_get(g, "usd");
    const char *bench = json_string_value(json_object_get(g, "bench"));
    const char *title = json_string_value(json_object_get(g, "title"));
    const char *want_render = json_string_value(json_object_get(g, "render"));
    const json_t *want_summaries = json_object_get(g, "summaries");
    CHECK(json_is_array(rows), "rows must be an array");

    json_t *summaries = h2_summarise(rows, fell_back, usd);
    if (want_summaries) CHECK(same_json(summaries, want_summaries), "summaries");
    json_decref(summaries);

    summaries = h2_summarise(rows, fell_back, usd);
    char *render = h2_report_render(summaries, title, bench ? bench : "");
    if (render && want_render && strcmp(render, want_render)) {
        fprintf(stderr, "RENDER len got=%zu want=%zu\n", strlen(render), strlen(want_render));
        size_t gl = strlen(render), wl = strlen(want_render), m = gl < wl ? gl : wl;
        size_t first = m;
        for (size_t z = 0; z < m; z++) if (render[z] != want_render[z]) { first = z; break; }
        fprintf(stderr, "first diff at byte %zu\n  got bytes:  ", first);
        for (size_t z = first > 40 ? first - 40 : 0; z < first + 60 && z < gl; z++) fprintf(stderr, "%02x", (unsigned char)render[z]);
        fprintf(stderr, "\n  want bytes: ");
        for (size_t z = first > 40 ? first - 40 : 0; z < first + 60 && z < wl; z++) fprintf(stderr, "%02x", (unsigned char)want_render[z]);
        fprintf(stderr, "\n");
    }
    CHECK(render && want_render && !strcmp(render, want_render), "render");
    free(render);
    json_decref(summaries);
    json_decref(g);
    return t_done("h2_report");
}
