/* test_view.c - app/oc_view: session rows, transcript Markdown, tool cards, status, permissions. */
#include "oc_view.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

static json_t *J(const char *s)
{
    json_error_t e;
    json_t *j = json_loads(s, 0, &e);
    if (!j) { printf("bad json line %d: %s\n", e.line, e.text); exit(2); }
    return j;
}

static void rows(void)
{
    oc_store *s = oc_store_new("/w");
    const char *ev[] = {
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_a\",\"info\":{\"id\":\"ses_a\",\"title\":\"older\",\"time\":{\"created\":1,\"updated\":10}}}}",
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_b\",\"info\":{\"id\":\"ses_b\",\"title\":\"newer\",\"time\":{\"created\":2,\"updated\":20}}}}",
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_c\",\"info\":{\"id\":\"ses_c\",\"parentID\":\"ses_a\",\"title\":\"child\",\"time\":{\"created\":3,\"updated\":30}}}}",
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_d\",\"info\":{\"id\":\"ses_d\",\"title\":\"\",\"time\":{\"created\":4,\"updated\":5}}}}",
        NULL };
    for (int i = 0; ev[i]; i++) { json_t *e = J(ev[i]); oc_store_apply(s, e); json_decref(e); }
    oc_view_row r[8];
    int n = oc_view_rows(s, r, 8);
    if (n == 0) {
        /* the store may want the event in another envelope; say so rather than pass */
        CHECK(0, "no rows from session.created events (sessions=%zu)", json_object_size(oc_store_sessions(s)));
        oc_store_free(s);
        return;
    }
    CHECK(n == 3, "three top-level rows (%d)", n);
    CHECK(n >= 3 && !strcmp(r[0].title, "newer") && !strcmp(r[1].title, "older"), "newest first");
    CHECK(n >= 3 && r[1].children == 1 && r[0].children == 0, "child counted under its parent");
    CHECK(n >= 3 && !strcmp(r[2].title, "ses_d"), "untitled shows its id (%s)", n >= 3 ? r[2].title : "");
    oc_view_row one[1];
    CHECK(oc_view_rows(s, one, 1) == 3 && !strcmp(one[0].title, "newer"), "max respected, total returned");
    oc_store_free(s);
}

static const char *TRANSCRIPT =
    "[{\"type\":\"user\",\"id\":\"m1\",\"time\":{\"created\":1},\"text\":\"fix the build\"},"
    " {\"type\":\"agent-switched\",\"id\":\"m2\",\"time\":{\"created\":2},\"agent\":\"plan\"},"
    " {\"type\":\"model-switched\",\"id\":\"m2b\",\"time\":{\"created\":2},\"model\":{}},"
    " {\"type\":\"assistant\",\"id\":\"m3\",\"time\":{\"created\":3},\"content\":["
    "   {\"type\":\"reasoning\",\"text\":\"look at make\\nthen fix\"},"
    "   {\"type\":\"text\",\"text\":\"Reading the **Makefile**.\"},"
    "   {\"type\":\"tool\",\"id\":\"t1\",\"name\":\"read\",\"state\":{\"status\":\"completed\",\"input\":{\"filePath\":\"Makefile\"},"
    "      \"content\":[{\"type\":\"text\",\"text\":\"1\\n2\\n3\\n4\\n5\\n6\\n7\\n8\\n9\\n10\"}]}},"
    "   {\"type\":\"tool\",\"id\":\"t2\",\"name\":\"bash\",\"state\":{\"status\":\"error\",\"input\":{\"command\":\"make `x`\\nmore\"},"
    "      \"error\":{\"type\":\"x\",\"message\":\"exit 2\"}}},"
    "   {\"type\":\"tool\",\"id\":\"t3\",\"name\":\"grep\",\"state\":{\"status\":\"running\",\"input\":{\"pattern\":\"main\"}}},"
    "   {\"type\":\"tool\",\"id\":\"t4\",\"name\":\"todo\",\"state\":{\"status\":\"completed\",\"input\":{\"items\":3},"
    "      \"content\":[{\"type\":\"text\",\"text\":\"```\\ninner\\n```\"}]}}]},"
    " {\"type\":\"assistant\",\"id\":\"m4\",\"time\":{\"created\":4},\"content\":[{\"type\":\"text\",\"text\":\"Done.\"}],"
    "   \"error\":{\"type\":\"y\",\"message\":\"rate limited\"}},"
    " {\"type\":\"idle\",\"id\":\"m5\",\"time\":{\"created\":5},\"outcome\":\"interrupted\"},"
    " {\"type\":\"synthetic\",\"id\":\"m6\",\"time\":{\"created\":6},\"text\":\"long\\ntext\",\"description\":\"\"},"
    " {\"type\":\"shell\",\"id\":\"m7\",\"time\":{\"created\":7},\"command\":\"ls\",\"status\":\"exited\",\"output\":{\"output\":\"a\\nb\\n\"}},"
    " {\"type\":\"idle\",\"id\":\"m8\",\"time\":{\"created\":8},\"outcome\":\"succeeded\"},"
    " {\"type\":\"assistant\",\"id\":\"m9\",\"time\":{\"created\":9},\"content\":[{\"type\":\"text\",\"text\":\"\"}]}]";

static int count(const char *h, const char *n)
{
    int c = 0;
    for (const char *p = h; (p = strstr(p, n)); p += strlen(n)) c++;
    return c;
}

static void transcript(void)
{
    json_t *m = J(TRANSCRIPT);
    oc_buf b = { 0 };
    oc_view_transcript(m, 0, &b);
    const char *t = b.p ? b.p : "";
    CHECK(strstr(t, "## You\n\nfix the build\n\n") != NULL, "user turn");
    CHECK(strstr(t, "- **agent** plan\n") != NULL, "agent switch shown");
    CHECK(count(t, "## OpenCode") == 2, "one heading per run of assistant messages (%d)", count(t, "## OpenCode"));
    CHECK(strstr(t, "- **thinking** look at make (21 chars)\n") != NULL, "reasoning folded to a line");
    CHECK(strstr(t, "Reading the **Makefile**.\n\n") != NULL, "assistant text");
    CHECK(strstr(t, "- **completed** `read Makefile`\n\n```\n1\n") != NULL, "tool card with output");
    CHECK(strstr(t, "8\n```\n(2 more lines)\n") != NULL, "output cut at 8 lines");
    CHECK(strstr(t, "- **error** `bash make 'x'`\n\n```\nexit 2\n```\n") != NULL, "error tool, backticks replaced, first line only");
    CHECK(strstr(t, "- **running** `grep main`\n\n") != NULL, "running tool, no output");
    CHECK(strstr(t, "- **completed** `todo`\n\n```\n ```\ninner\n ```\n```\n") != NULL, "fence in output is broken up");
    CHECK(strstr(t, "Done.\n\n- **error** rate limited\n") != NULL, "assistant error");
    CHECK(strstr(t, "- **interrupted** \n") != NULL, "interrupted turn");
    CHECK(strstr(t, "- **note** long\n") != NULL, "synthetic note, first line");
    CHECK(strstr(t, "## Shell\n\n```\n$ ls\na\nb\n```\n") != NULL, "shell block");
    CHECK(!strstr(t, "succeeded") && !strstr(t, "model-switched"), "quiet messages left out");
    oc_buf_free(&b);

    oc_buf f = { 0 };
    oc_view_transcript(m, OC_VIEW_TOOLS_FULL | OC_VIEW_REASONING, &f);
    CHECK(f.p && strstr(f.p, "9\n10\n```\n") && !strstr(f.p, "more lines"), "full tool output");
    CHECK(f.p && strstr(f.p, "- **thinking**\n\nlook at make\nthen fix\n\n"), "reasoning expanded");
    oc_buf_free(&f);

    oc_buf e = { 0 };
    json_t *empty = json_array();
    oc_view_transcript(empty, 0, &e);
    CHECK(e.p == NULL || e.len == 0, "empty transcript");
    json_decref(empty);
    json_decref(m);
}

static void misc(void)
{
    char b[96];
    oc_view_count(999, b, sizeof b);     CHECK(!strcmp(b, "999"), "%s", b);
    oc_view_count(1234, b, sizeof b);    CHECK(!strcmp(b, "1.2K"), "%s", b);
    oc_view_count(2500000, b, sizeof b); CHECK(!strcmp(b, "2.5M"), "%s", b);

    json_t *s = J("{\"cost\":0.01234,\"tokens\":{\"input\":1000,\"output\":300,\"reasoning\":40,\"cache\":{\"read\":200,\"write\":0}}}");
    oc_view_status(s, 1, b, sizeof b);
    CHECK(!strcmp(b, "1.2K in, 340 out, $0.0123, running"), "status: %s", b);
    oc_view_status(s, 0, b, sizeof b);
    CHECK(!strcmp(b, "1.2K in, 340 out, $0.0123"), "status idle: %s", b);
    json_decref(s);

    json_t *p = J("{\"id\":\"per_1\",\"sessionID\":\"s\",\"action\":\"edit\",\"resources\":[\"a.c\",\"b.c\"]}");
    oc_view_permission(p, b, sizeof b);
    CHECK(!strcmp(b, "edit: a.c, b.c"), "permission: %s", b);
    char small[8];
    oc_view_permission(p, small, sizeof small);
    CHECK(strlen(small) == 7, "permission truncated safely");
    json_decref(p);

    json_t *t = J("{\"name\":\"\",\"state\":{\"input\":{}}}");
    oc_view_tool_summary(t, b, sizeof b);
    CHECK(!strcmp(b, "tool"), "nameless tool: %s", b);
    json_decref(t);
}

int main(void)
{
    rows();
    transcript();
    misc();
    return t_done("view");
}
