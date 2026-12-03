/* test_h2_oc.c - the C OpenCode substrate (h2/h2_oc.c) against answers from Harness²
 * opencode.py and jobbench.py (tests/fixtures-h2/h2_oc_golden.json, made by tools/h2/golden_oc.py). */
#include "h2_oc.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the first difference, for the message */
static const char *diff_at(const char *a, const char *b)
{
    size_t i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a + i;
}

static void same_text(const char *what, const char *name, const char *got, const char *want)
{
    int ok = got && want && !strcmp(got, want);
    CHECK(ok, "%s %s (differs at: '%.40s' want '%.40s')", what, name, got ? diff_at(got, want) : "(null)",
          got ? want + (diff_at(got, want) - got) : want);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_oc_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_oc");
    json_t *trees = json_object_get(g, "trees"), *slots = json_object_get(g, "slots");
    const char *k;
    json_t *v;

    json_object_foreach(json_object_get(g, "body"), k, v) {
        char *b = h2_agent_body(json_object_get(trees, k), slots);
        same_text("agent body", k, b, json_string_value(v));
        free(b);
    }
    json_object_foreach(json_object_get(g, "workspace"), k, v) {
        json_t *w = h2_render_workspace(json_object_get(trees, k), slots);
        CHECK(json_equal(w, v), "workspace %s: %zu files, want %zu", k, json_object_size(w), json_object_size(v));
        if (!json_equal(w, v)) {
            const char *f;
            json_t *x;
            json_object_foreach(v, f, x) same_text("workspace file", f, json_string_value(json_object_get(w, f)), json_string_value(x));
        }
        json_decref(w);
    }
    json_object_foreach(json_object_get(g, "prompt"), k, v) {
        char *p = h2_compose_prompt(json_object_get(trees, k));
        same_text("prompt", k, p, json_string_value(v));
        free(p);
    }
    json_object_foreach(json_object_get(g, "jinja"), k, v) {
        const char *in;
        char *own = NULL;
        if (!strncmp(k, "extra:", 6)) in = k + 6;
        else in = own = h2_compose_prompt(json_object_get(trees, k));
        char *e = h2_jinja_problem(in);
        if (json_is_null(v)) CHECK(e == NULL, "jinja %s safe (got: %s)", k, e ? e : "");
        else same_text("jinja", k, e, json_string_value(v));
        free(e);
        free(own);
    }
    const char *events = json_string_value(json_object_get(g, "events"));
    json_object_foreach(json_object_get(g, "render"), k, v) {
        char *r = h2_render_events(events, (long)json_integer_value(json_object_get(v, "obs")),
                                   (long)json_integer_value(json_object_get(v, "max")),
                                   (long)json_integer_value(json_object_get(v, "args")));
        same_text("render", k, r, json_string_value(json_object_get(v, "out")));
        free(r);
    }
    char *r = h2_render_events("nothing here\n", 10, 10, 400);
    same_text("render", "empty", r, json_string_value(json_object_get(g, "render_empty")));
    free(r);
    size_t i;
    json_array_foreach(json_object_get(g, "dumps"), i, v) {
        char *d = h2_py_dumps(json_array_get(v, 0));
        char n[32];
        snprintf(n, sizeof n, "%zu", i);
        same_text("dumps", n, d, json_string_value(json_array_get(v, 1)));
        free(d);
    }

    /* messages from the server: the same grammar */
    json_t *msgs = json_loads(
        "[{\"type\":\"user\",\"text\":\"hi\"},"
        "{\"type\":\"assistant\",\"content\":["
        "{\"type\":\"reasoning\",\"text\":\"plan\"},"
        "{\"type\":\"tool\",\"name\":\"bash\",\"state\":{\"status\":\"completed\",\"input\":{\"command\":\"ls\"},"
        "\"content\":[{\"type\":\"text\",\"text\":\"a.txt\"},{\"type\":\"text\",\"text\":\"b.txt\"}]}},"
        "{\"type\":\"tool\",\"name\":\"read\",\"state\":{\"status\":\"error\",\"input\":{},\"error\":{\"message\":\"gone\"}}},"
        "{\"type\":\"tool\",\"state\":{\"status\":\"running\",\"input\":{\"p\":1}}},"
        "{\"type\":\"text\",\"text\":\"PONG\"}],"
        "\"error\":{\"name\":\"X\",\"message\":\"stopped\"}},"
        "{\"type\":\"idle\",\"outcome\":\"succeeded\"},{\"type\":\"idle\",\"outcome\":\"aborted\"},"
        "{\"type\":\"idle\",\"outcome\":\"failed\",\"error\":{\"message\":\"quota\"}}]", 0, NULL);
    r = h2_render_messages(msgs, 2000, 100000, 400);
    same_text("messages", "basic", r,
              "[THINKING] plan\n[ACTION] bash({\"command\": \"ls\"})\n[OBSERVATION] a.txt\nb.txt\n"
              "[ACTION] read()\n[OBSERVATION ERROR] gone\n[ACTION] tool({\"p\": 1})\n[ASSISTANT] PONG\n[ERROR] stopped\n"
              "[ERROR] aborted\n[ERROR] quota");
    free(r);
    json_decref(msgs);
    json_decref(g);
    return t_done("h2_oc");
}
