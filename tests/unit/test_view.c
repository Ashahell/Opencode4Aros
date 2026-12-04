/* test_view.c - app/oc_view: session rows, transcript Markdown, tool cards, status, permissions. */
#include "oc_view.h"
#include "oc_form.h"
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
    int n = oc_view_rows(s, NULL, NULL, r, 8);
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
    CHECK(oc_view_rows(s, NULL, NULL, one, 1) == 3 && !strcmp(one[0].title, "newer"), "max respected, total returned");

    /* the server's list: older sessions the store has not seen, one with a stale title,
     * one archived, one in another project */
    json_t *listed = J("{\"ses_b\":{\"id\":\"ses_b\",\"title\":\"stale\",\"projectID\":\"p1\",\"time\":{\"updated\":20}},"
                       " \"ses_x\":{\"id\":\"ses_x\",\"title\":\"listed only\",\"projectID\":\"p1\",\"time\":{\"updated\":1}},"
                       " \"ses_y\":{\"id\":\"ses_y\",\"title\":\"archived\",\"projectID\":\"p1\",\"time\":{\"updated\":2,\"archived\":3}},"
                       " \"ses_z\":{\"id\":\"ses_z\",\"title\":\"other\",\"projectID\":\"p2\",\"time\":{\"updated\":4}}}");
    n = oc_view_rows(s, listed, NULL, r, 8);
    CHECK(n == 5, "store + listed, archived left out (%d)", n);
    int stale = 0, only = 0;
    for (int i = 0; i < n && i < 8; i++) { if (!strcmp(r[i].title, "stale")) stale = 1; if (!strcmp(r[i].title, "listed only")) only = 1; }
    CHECK(!stale && only, "the store's title wins; listed-only sessions shown");
    n = oc_view_rows(s, listed, "p1", r, 8);
    CHECK(n == 1 && !strcmp(r[0].title, "listed only"), "project filter (%d)", n);
    json_decref(listed);
    oc_store_free(s);
}

static void pickers(void)
{
    oc_store *s = oc_store_new("/w");
    oc_store_req rq;
    oc_store_sync_catalog(s, OC_CAT_AGENT);
    oc_store_sync_catalog(s, OC_CAT_MODEL);
    oc_store_sync_catalog(s, OC_CAT_COMMAND);
    const char *bodies[] = {
        "{\"data\":[{\"id\":\"build\",\"name\":\"Build\",\"mode\":\"primary\"},{\"id\":\"explore\",\"name\":\"Explore\",\"mode\":\"subagent\"},"
        "{\"id\":\"plan\",\"name\":\"Plan\",\"mode\":\"all\"},{\"id\":\"title\",\"name\":\"\",\"mode\":\"primary\",\"hidden\":true}]}",
        "{\"data\":[{\"id\":\"big-pickle\",\"providerID\":\"opencode\",\"name\":\"Big Pickle\",\"type\":\"chat\"},"
        "{\"id\":\"emb\",\"providerID\":\"x\",\"type\":\"embedding\"},{\"id\":\"a/b\",\"providerID\":\"p\"}]}",
        "{\"data\":[{\"name\":\"init\",\"description\":\"guided AGENTS.md setup\"},{\"name\":\"review\"}]}",
    };
    for (int i = 0; i < 3 && oc_store_take_request(s, &rq); i++) {
        json_t *b = J(bodies[rq.catalog == OC_CAT_AGENT ? 0 : rq.catalog == OC_CAT_MODEL ? 1 : 2]);
        oc_store_complete(s, &rq, 200, b);
        json_decref(b);
    }
    oc_view_item it[8];
    int n = oc_view_agents(s, it, 8);
    CHECK(n == 2 && !strcmp(it[0].id, "build") && !strcmp(it[0].label, "Build") && !strcmp(it[1].id, "plan"),
          "agents: primary and all, not subagent or hidden (%d)", n);
    n = oc_view_models(s, it, 8);
    CHECK(n == 2 && !strcmp(it[0].id, "opencode/big-pickle") && !strcmp(it[0].label, "Big Pickle (opencode)")
          && !strcmp(it[1].id, "p/a/b") && !strcmp(it[1].label, "a/b (p)"), "models: chat only, id provider/model (%d)", n);
    n = oc_view_commands(s, it, 8);
    CHECK(n == 2 && !strcmp(it[0].label, "/init - guided AGENTS.md setup") && !strcmp(it[1].label, "/review"), "commands (%d)", n);
    CHECK(oc_view_agents(s, it, 1) == 2, "count past max");

    char name[32];
    const char *args = NULL;
    CHECK(oc_view_parse_command(s, "/init  make it short", name, sizeof name, &args) && !strcmp(name, "init")
          && !strcmp(args, "make it short"), "command parsed");
    CHECK(oc_view_parse_command(s, "/review", name, sizeof name, &args) && !strcmp(name, "review") && !*args, "bare command");
    CHECK(!oc_view_parse_command(s, "/nope x", name, sizeof name, &args), "unknown command is a prompt");
    CHECK(!oc_view_parse_command(s, "init", name, sizeof name, &args) && !oc_view_parse_command(s, "/", name, sizeof name, &args),
          "no slash, or slash alone");
    char tiny[4];
    CHECK(!oc_view_parse_command(s, "/review", tiny, sizeof tiny, &args), "name buffer too small");

    json_t *sess = J("{\"agent\":\"plan\",\"model\":{\"id\":\"big-pickle\",\"providerID\":\"opencode\"}}");
    char ag[32], mo[64];
    oc_view_session_choice(sess, ag, sizeof ag, mo, sizeof mo);
    CHECK(!strcmp(ag, "plan") && !strcmp(mo, "opencode/big-pickle"), "session choice: %s %s", ag, mo);
    json_decref(sess);
    sess = J("{}");
    oc_view_session_choice(sess, ag, sizeof ag, mo, sizeof mo);
    CHECK(!*ag && !*mo, "no choice");
    json_decref(sess);
    oc_store_free(s);
}

static void locations(void)
{
    oc_store *s = oc_store_new("/w");
    json_t *e = J("{\"type\":\"server.connected\",\"data\":{}}");
    oc_store_apply(s, e);
    json_decref(e);
    oc_store_req rq;
    while (oc_store_take_request(s, &rq)) {
        json_t *b = rq.kind == OC_READ_PROJECTS
            ? J("[{\"id\":\"p1\",\"canonical\":\"/w/app\",\"sandboxes\":[\"/w/app-wt\"]},{\"id\":\"p2\",\"canonical\":\"/other\"}]")
            : J("{}");
        oc_store_complete(s, &rq, 200, b);
        json_decref(b);
    }
    CHECK(!strcmp(oc_view_project_dir(s, "p1"), "/w/app") && !*oc_view_project_dir(s, "nope") && !*oc_view_project_dir(s, NULL),
          "project dir");
    json_t *listed = J("{\"a\":{\"id\":\"a\",\"projectID\":\"p1\",\"location\":{\"directory\":\"/w/app/src/ui\"},\"time\":{\"updated\":3}},"
                       " \"b\":{\"id\":\"b\",\"projectID\":\"p1\",\"location\":{\"directory\":\"/w/app\"},\"time\":{\"updated\":2}},"
                       " \"c\":{\"id\":\"c\",\"projectID\":\"p1\",\"location\":{\"directory\":\"/w/app/src/ui\"},\"time\":{\"updated\":1}},"
                       " \"d\":{\"id\":\"d\",\"projectID\":\"p2\",\"location\":{\"directory\":\"/other/x\"},\"time\":{\"updated\":1}},"
                       " \"e\":{\"id\":\"e\",\"projectID\":\"p9\",\"location\":{\"directory\":\"/w/app/lib\"},\"time\":{\"updated\":1}},"
                       " \"k\":{\"id\":\"k\",\"parentID\":\"a\",\"projectID\":\"p1\",\"location\":{\"directory\":\"/w/app/kid\"}}}");
    oc_view_item it[8];
    int n = oc_view_locations(s, listed, "p1", it, 8);
    CHECK(n == 4, "root, sandbox, two session directories (%d)", n);
    CHECK(n >= 3 && !strcmp(it[0].id, "/w/app") && !strcmp(it[0].label, "project root"), "root first: %s", it[0].label);
    CHECK(n >= 3 && !strcmp(it[1].id, "/w/app-wt") && !strcmp(it[1].label, "/w/app-wt (sandbox)"), "sandbox: %s", it[1].label);
    CHECK(n >= 3 && !strcmp(it[2].id, "/w/app/src/ui") && !strcmp(it[2].label, "src/ui"), "below the root: %s", it[2].label);
    int lib = 0;
    for (int i = 0; i < n && i < 8; i++) if (!strcmp(it[i].id, "/w/app/lib") && !strcmp(it[i].label, "lib")) lib = 1;
    CHECK(lib, "a directory below the root counts even as another project");
    CHECK(oc_view_locations(s, listed, "p1", it, 1) == 4, "count past max");
    CHECK(oc_view_locations(s, listed, "nope", it, 8) == 0 && oc_view_locations(s, listed, NULL, it, 8) == 0, "no project");
    oc_view_row r[8];
    n = oc_view_rows_at(s, listed, "p1", "/w/app/src/ui", r, 8);
    CHECK(n == 2 && !strcmp(r[0].id, "a") && !strcmp(r[1].id, "c"), "rows at one location (%d)", n);
    CHECK(oc_view_rows_at(s, listed, "p1", "", r, 8) == 3, "empty location: the whole project");
    CHECK(oc_view_rows_at(s, listed, "p1", "/w/app/lib", r, 8) == 1 && !strcmp(r[0].id, "e"), "a directory wins over the project");
    json_decref(listed);

    char out[64];
    CHECK(!oc_view_location_resolve("/w/app", "src/ui", out, sizeof out) && !strcmp(out, "/w/app/src/ui"), "relative: %s", out);
    CHECK(!oc_view_location_resolve("/w/app/", " ./src//ui/ ", out, sizeof out) && !strcmp(out, "/w/app/src/ui"), "tidied: %s", out);
    CHECK(!oc_view_location_resolve("/w/app", "../lib", out, sizeof out) && !strcmp(out, "/w/lib"), "up: %s", out);
    CHECK(!oc_view_location_resolve("/w/app", "/abs/x", out, sizeof out) && !strcmp(out, "/abs/x"), "absolute kept: %s", out);
    CHECK(!oc_view_location_resolve("/w", "../..", out, sizeof out) && !strcmp(out, "/"), "not above /: %s", out);
    CHECK(oc_view_location_resolve("", "rel", out, sizeof out) == -1, "relative needs a root");
    CHECK(oc_view_location_resolve("/w", "  ", out, sizeof out) == -1, "empty refused");
    char tiny[6];
    CHECK(oc_view_location_resolve("/w/app", "src", tiny, sizeof tiny) == -1, "too long refused");
    oc_store_free(s);
}

static void history(void)
{
    json_t *doc = J("{\"servers\":[]}");
    oc_view_history_push(doc, "a", 3);
    oc_view_history_push(doc, "a", 3);
    oc_view_history_push(doc, "b", 3);
    oc_view_history_push(doc, "", 3);
    oc_view_history_push(doc, "c", 3);
    oc_view_history_push(doc, "d", 3);
    char *t = json_dumps(json_object_get(doc, "history"), JSON_COMPACT);
    CHECK(t && !strcmp(t, "[\"b\",\"c\",\"d\"]"), "history: %s", t ? t : "");
    free(t);
    json_decref(doc);
}

static const char *FORM =
    "{\"id\":\"frm_1\",\"sessionID\":\"s\",\"title\":\"Setup\",\"fields\":["
    " {\"key\":\"name\",\"type\":\"string\",\"title\":\"Name\",\"required\":true,\"minLength\":2,\"maxLength\":5},"
    " {\"key\":\"tests\",\"type\":\"boolean\",\"default\":true},"
    " {\"key\":\"runs\",\"type\":\"integer\",\"minimum\":1,\"maximum\":9,\"when\":[{\"key\":\"tests\",\"op\":\"eq\",\"value\":true}],\"required\":true},"
    " {\"key\":\"why\",\"type\":\"string\",\"when\":[{\"key\":\"tests\",\"op\":\"neq\",\"value\":true}],\"required\":true},"
    " {\"key\":\"ratio\",\"type\":\"number\",\"default\":0.5},"
    " {\"key\":\"langs\",\"type\":\"multiselect\",\"minItems\":1,\"maxItems\":2,"
    "   \"options\":[{\"value\":\"c\",\"label\":\"C\"},{\"value\":\"asm\",\"label\":\"Asm\"},{\"value\":\"rexx\",\"label\":\"ARexx\"}]},"
    " {\"key\":\"secret\",\"type\":\"string\",\"hidden\":true,\"default\":\"x\"},"
    " {\"key\":\"docs\",\"type\":\"external\",\"url\":\"https://example.org\"}]}";

static void forms(void)
{
    json_t *f = J(FORM);
    json_t *a = oc_form_defaults(f);
    char *t = json_dumps(a, JSON_COMPACT | JSON_SORT_KEYS);
    CHECK(t && !strcmp(t, "{\"ratio\":0.5,\"secret\":\"x\",\"tests\":true}"), "defaults: %s", t ? t : "");
    free(t);
    CHECK(oc_form_shown(f, a, 2) && !oc_form_shown(f, a, 3), "when eq/neq");
    CHECK(!oc_form_shown(f, a, 6) && oc_form_shown(f, a, 7), "hidden field not shown, external shown");
    char err[96];
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "Name is required"), "required: %s", err);
    json_object_set_new(a, "name", json_string("x"));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "Name is too short"), "minLength: %s", err);
    json_object_set_new(a, "name", json_string("abc"));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "runs is required"), "shown required: %s", err);
    json_object_set_new(a, "runs", json_integer(12));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "runs must be at most 9"), "maximum: %s", err);
    json_object_set_new(a, "runs", json_real(2.5));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "runs must be a whole number"), "integer: %s", err);
    json_object_set_new(a, "runs", json_integer(3));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "langs: pick at least 1"), "minItems: %s", err);
    json_object_set_new(a, "langs", json_pack("[s,s,s]", "c", "asm", "rexx"));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "langs: pick at most 2"), "maxItems: %s", err);
    json_object_set_new(a, "langs", json_pack("[s]", "basic"));
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "langs: unknown choice"), "options: %s", err);
    json_object_set_new(a, "langs", json_pack("[s,s]", "c", "rexx"));
    CHECK(oc_form_check(f, a, err, sizeof err) == 0, "valid (%s)", err);
    json_t *r = oc_form_reply(f, a);
    t = json_dumps(r, JSON_COMPACT | JSON_SORT_KEYS);
    CHECK(t && !strcmp(t, "{\"answer\":{\"langs\":[\"c\",\"rexx\"],\"name\":\"abc\",\"ratio\":0.5,\"runs\":3,\"tests\":true}}"),
          "reply: shown fields only: %s", t ? t : "");
    free(t);
    json_decref(r);
    /* turning tests off hides runs and shows why */
    json_object_set_new(a, "tests", json_false());
    CHECK(oc_form_check(f, a, err, sizeof err) == -1 && !strcmp(err, "why is required"), "neq field now required: %s", err);
    json_object_set_new(a, "why", json_string("slow"));
    r = oc_form_reply(f, a);
    CHECK(!json_object_get(json_object_get(r, "answer"), "runs") && json_object_get(json_object_get(r, "answer"), "why"),
          "hidden-by-when value not sent");
    json_decref(r);
    json_decref(a);

    int empty;
    json_t *fi = json_array_get(json_object_get(f, "fields"), 2), *fn = json_array_get(json_object_get(f, "fields"), 4);
    json_t *v = oc_form_parse(fi, "7", &empty);
    CHECK(json_is_integer(v) && json_integer_value(v) == 7 && !empty, "parse integer");
    json_decref(v);
    CHECK(oc_form_parse(fi, "7.5", &empty) == NULL && !empty, "integer refuses 7.5");
    CHECK(oc_form_parse(fi, "7x", &empty) == NULL, "integer refuses 7x");
    CHECK(oc_form_parse(fi, "", &empty) == NULL && empty, "empty");
    v = oc_form_parse(fn, " 0.25 ", &empty);
    CHECK(json_is_real(v) && json_real_value(v) == 0.25, "spaces around a number are fine");
    json_decref(v);
    v = oc_form_parse(fn, "0.25", &empty);
    CHECK(json_is_real(v) && json_real_value(v) == 0.25, "parse number");
    json_decref(v);
    v = oc_form_parse(json_array_get(json_object_get(f, "fields"), 0), "hi", &empty);
    CHECK(json_is_string(v), "parse string");
    json_decref(v);
    json_decref(f);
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

    /* per-tool toggles and the line anchors used for clicks */
    json_t *tog = J("{\"t1\":true}"), *anc = json_array();
    oc_buf g = { 0 };
    oc_buf_put(&g, "pre\n");                       /* lines are counted from what the call adds */
    oc_view_transcript_tools(m, 0, tog, anc, &g);
    CHECK(g.p && strstr(g.p, "9\n10\n```\n") && !strstr(g.p, "(2 more lines)"), "toggled card shows whole output");
    CHECK(json_array_size(anc) == 4, "one anchor per tool card (%zu)", json_array_size(anc));
    long first = (long)json_integer_value(json_array_get(json_array_get(anc, 0), 0));
    long end = (long)json_integer_value(json_array_get(json_array_get(anc, 0), 1));
    const char *body = g.p + 4;
    long ln = 0;
    const char *at = body;
    while (ln < first && (at = strchr(at, '\n'))) { at++; ln++; }
    CHECK(at && !strncmp(at, "- **completed** `read Makefile`", 31), "anchor line is the card bullet");
    CHECK(end - first == 15, "card spans bullet, blank, fence, 10 lines, fence, blank (%ld)", end - first);
    CHECK(oc_view_anchor_at(anc, first) && !strcmp(oc_view_anchor_at(anc, first), "t1"), "hit on the bullet");
    CHECK(oc_view_anchor_at(anc, end - 1) && !strcmp(oc_view_anchor_at(anc, end - 1), "t1"), "hit in the output");
    CHECK(!oc_view_anchor_at(anc, first - 1), "no hit above the card");
    CHECK(oc_view_anchor_at(anc, end) && !strcmp(oc_view_anchor_at(anc, end), "t2"), "next card follows");
    CHECK(!oc_view_anchor_at(anc, 10000), "no hit past the end");
    oc_buf h = { 0 };
    oc_view_transcript_tools(m, OC_VIEW_TOOLS_FULL, tog, NULL, &h);
    CHECK(h.p && strstr(h.p, "8\n```\n(2 more lines)\n"), "toggled card is short under Full output");
    oc_buf u = { 0 };
    oc_view_transcript(m, 0, &u);
    oc_buf v = { 0 };
    oc_view_transcript_tools(m, 0, NULL, NULL, &v);
    CHECK(u.p && v.p && !strcmp(u.p, v.p), "no toggles, no anchors: same as oc_view_transcript");
    oc_buf_free(&g); oc_buf_free(&h); oc_buf_free(&u); oc_buf_free(&v);
    json_decref(tog); json_decref(anc);

    json_t *pend = J("[{\"id\":\"m\",\"type\":\"user\",\"payload\":{\"text\":\"next one\\nmore\",\"files\":[{},{}]}},"
                     " {\"id\":\"n\",\"type\":\"user\",\"payload\":{\"text\":\"\"}}]");
    oc_buf q = { 0 };
    oc_view_pending(pend, &q);
    CHECK(q.p && !strcmp(q.p, "## Queued\n\n- next one (2 files)\n\n"), "queued: %s", q.p ? q.p : "");
    oc_buf_free(&q);
    json_decref(pend);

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

static void used_choice(void)
{
    char ag[64], mo[160];
    json_t *s = J("{\"id\":\"s\"}");
    json_t *m = J("[{\"type\":\"user\",\"text\":\"q\"},{\"type\":\"assistant\",\"agent\":\"build\","
                  "\"model\":{\"id\":\"big-pickle\",\"providerID\":\"opencode\"},\"content\":[]}]");
    oc_view_used_choice(s, m, ag, sizeof ag, mo, sizeof mo);
    CHECK(!strcmp(ag, "build") && !strcmp(mo, "opencode/big-pickle"), "used choice: %s %s", ag, mo);
    json_t *s2 = J("{\"id\":\"s\",\"agent\":\"plan\",\"model\":{\"id\":\"x\",\"providerID\":\"p\"}}");
    oc_view_used_choice(s2, m, ag, sizeof ag, mo, sizeof mo);
    CHECK(!strcmp(ag, "plan") && !strcmp(mo, "p/x"), "session choice wins: %s %s", ag, mo);
    oc_view_used_choice(s, NULL, ag, sizeof ag, mo, sizeof mo);
    CHECK(!*ag && !*mo, "nothing known");
    json_decref(s); json_decref(s2); json_decref(m);
}

static void last_reply(void)
{
    json_t *m = J("[{\"type\":\"assistant\",\"content\":[{\"type\":\"text\",\"text\":\"old\"}]},"
                  "{\"type\":\"user\",\"text\":\"q\"},"
                  "{\"type\":\"assistant\",\"content\":[{\"type\":\"reasoning\",\"text\":\"hmm\"},{\"type\":\"text\",\"text\":\"one\"}]},"
                  "{\"type\":\"assistant\",\"content\":[{\"type\":\"tool\"},{\"type\":\"text\",\"text\":\"two\"}]}]");
    oc_buf b = { 0 };
    oc_view_last_reply(m, &b);
    CHECK(b.p && !strcmp(b.p, "one\ntwo"), "last reply: %s", b.p ? b.p : "(null)");
    oc_buf_free(&b);
    json_t *u = J("[{\"type\":\"user\",\"text\":\"q\"}]");
    oc_buf c = { 0 };
    oc_view_last_reply(u, &c);
    CHECK(!c.p || !*c.p, "no reply yet");
    oc_buf_free(&c);
    oc_view_last_reply(NULL, &c);
    CHECK(!c.p || !*c.p, "no messages");
    json_decref(m); json_decref(u);
}

static void status_panel(void)
{
    oc_view_item it[8];
    char b[300];
    json_t *m = J("[{\"name\":\"fs\",\"title\":\"Files\",\"status\":{\"status\":\"connected\"}},"
                  "{\"name\":\"gh\",\"status\":{\"status\":\"needs_auth\",\"error\":\"sign in\"}},"
                  "{\"name\":\"x\",\"status\":{\"status\":\"failed\",\"error\":\"exited 1\"}},{\"status\":{}}]");
    int n = oc_view_mcp(m, it, 8);
    CHECK(n == 3, "mcp: %d", n);
    CHECK(!strcmp(it[0].id, "fs") && !strcmp(it[0].label, "fs (Files): connected"), "mcp 0: %s", it[0].label);
    CHECK(!strcmp(it[1].label, "gh: needs sign-in - sign in"), "mcp 1: %s", it[1].label);
    CHECK(!strcmp(it[2].label, "x: failed - exited 1"), "mcp 2: %s", it[2].label);
    CHECK(oc_view_mcp(m, it, 1) == 1, "mcp max");
    CHECK(oc_view_mcp(NULL, it, 8) == 0, "mcp none");
    json_decref(m);

    json_t *pr = J("[{\"id\":\"opencode\",\"name\":\"OpenCode\",\"activation\":\"enabled\",\"settings\":{\"apiKey\":\"k\"}}]");
    n = oc_view_providers(pr, it, 8);
    CHECK(n == 1 && !strcmp(it[0].label, "OpenCode (opencode): enabled"), "provider: %s", it[0].label);
    CHECK(!strstr(it[0].label, "k\""), "provider hides settings");
    json_decref(pr);

    json_t *pl = J("[{\"id\":\"p1\",\"source\":{\"type\":\"package\",\"target\":\"oc-x\",\"version\":\"1.2\",\"outdated\":true},"
                   "\"features\":{},\"state\":{\"status\":\"active\"}},"
                   "{\"source\":{\"type\":\"local\",\"path\":\"/p/y.ts\"},\"features\":{},\"state\":{\"status\":\"failed\",\"error\":\"boom\"}},"
                   "{\"id\":\"b1\",\"source\":{\"type\":\"builtin\"},\"state\":{\"status\":\"active\"}},"
                   "{\"id\":\"b2\",\"source\":{\"type\":\"builtin\"},\"state\":{\"status\":\"failed\",\"error\":\"x\"}}]");
    n = oc_view_plugins(pl, it, 8);
    CHECK(n == 4, "plugins: %d", n);
    CHECK(!strcmp(it[2].label, "b2 - builtin: failed - x"), "failed built-in shown: %s", it[2].label);
    CHECK(!strcmp(it[3].label, "2 built-in, 1 active") && !*it[3].id, "built-in summary: %s", it[3].label);
    CHECK(!strcmp(it[0].label, "p1 - oc-x@1.2, update available: active"), "plugin 0: %s", it[0].label);
    CHECK(!strcmp(it[1].id, "/p/y.ts") && !strcmp(it[1].label, "/p/y.ts: failed - boom"), "plugin 1: %s", it[1].label);
    json_decref(pl);
    {
        oc_view_item it2[8];
        json_t *pl2 = J("[{\"id\":\"p1\",\"source\":{\"type\":\"package\",\"target\":\"oc-x\"},\"state\":{\"status\":\"active\"}}]");
        CHECK(oc_view_plugins(pl2, it2, 8) == 1 && !strcmp(it2[0].id, "oc-x"), "a package's item id is its target: %s", it2[0].id);
        json_decref(pl2);
    }

    /* providers that take a key: connected first, then popular, then the rest */
    json_t *ig = J("[{\"id\":\"zed\",\"name\":\"Zed\",\"methods\":[{\"type\":\"key\"}],\"connections\":[]},"
                   "{\"id\":\"openai\",\"name\":\"OpenAI\",\"methods\":[{\"type\":\"oauth\"}],\"connections\":[]},"
                   "{\"id\":\"deepseek\",\"name\":\"DeepSeek\",\"methods\":[{\"type\":\"key\"},{\"type\":\"env\",\"names\":[\"D\"]}],"
                   "\"connections\":[{\"type\":\"credential\",\"id\":\"cred_1\",\"label\":\"work\",\"method\":\"key\"}]},"
                   "{\"id\":\"nv\",\"name\":\"NV\",\"methods\":[],\"connections\":[{\"type\":\"env\",\"name\":\"NV_KEY\"}]}]");
    n = oc_view_integrations(ig, it, 8);
    CHECK(n == 4, "integrations: %d", n);
    CHECK(!strcmp(it[0].label, "DeepSeek (deepseek): key 'work'"), "integration 0: %s", it[0].label);
    CHECK(!strcmp(it[1].label, "NV (nv): env NV_KEY"), "integration 1: %s", it[1].label);
    CHECK(!strcmp(it[2].id, "openai") && !strcmp(it[3].label, "Zed (zed): not connected"), "popular before the rest: %s, %s", it[2].id, it[3].label);
    CHECK(!strcmp(oc_view_integration_credential(ig, "deepseek") ?: "", "cred_1") && !oc_view_integration_credential(ig, "nv"),
          "credential of an integration");
    CHECK(oc_view_integration_takes_key(ig, "zed") && !oc_view_integration_takes_key(ig, "openai")
          && !oc_view_integration_takes_key(ig, "none"), "takes a key");
    json_decref(ig);

    json_t *wt = J("[{\"directory\":\"/w/proj-feature\",\"strategy\":\"git\"},{}]");
    n = oc_view_worktrees(wt, it, 8);
    CHECK(n == 1 && !strcmp(it[0].id, "/w/proj-feature") && !strcmp(it[0].label, "proj-feature  /w/proj-feature"), "worktree: %s", it[0].label);
    json_decref(wt);

    json_t *st = J("[{\"file\":\"a.txt\",\"additions\":1,\"deletions\":0,\"status\":\"modified\"},"
                   "{\"file\":\"b.txt\",\"additions\":2,\"deletions\":3,\"status\":\"added\"}]");
    n = oc_view_vcs_files(st, it, 8);
    CHECK(n == 2 && !strcmp(it[0].label, "M a.txt  +1 -0") && !strcmp(it[1].label, "A b.txt  +2 -3"), "files: %s", it[1].label);
    json_t *v = J("{\"provider\":\"git\",\"branch\":{\"current\":\"dev\",\"default\":\"main\"}}");
    json_t *br = J("[\"main\",\"dev\"]");
    oc_view_vcs(v, st, br, b, sizeof b);
    CHECK(!strcmp(b, "git, on dev (default main), 2 branches; 2 changed files, +3 -3"), "vcs: %s", b);
    json_t *e = json_array();
    oc_view_vcs(v, e, NULL, b, sizeof b);
    CHECK(!strcmp(b, "git, on dev (default main); no changes"), "vcs clean: %s", b);
    json_t *nov = J("{\"branch\":{}}");
    oc_view_vcs(nov, NULL, NULL, b, sizeof b);
    CHECK(!strcmp(b, "No version control here"), "no vcs: %s", b);
    json_t *err = json_string("HTTP 500");
    oc_view_vcs(err, NULL, NULL, b, sizeof b);
    CHECK(!strcmp(b, "Version control: HTTP 500"), "vcs error: %s", b);
    json_decref(v); json_decref(br); json_decref(e); json_decref(nov); json_decref(st);

    oc_view_usage(NULL, b, sizeof b);
    CHECK(!strcmp(b, "Usage: not signed in to OpenCode Console"), "usage none: %s", b);
    json_t *u = J("{\"workspace\":{\"id\":\"w1\",\"name\":\"Home\",\"usageURL\":\"u\"},"
                  "\"go\":{\"rolling\":{\"percent\":12.4,\"limited\":false,\"resetsAt\":1},"
                  "\"weekly\":{\"percent\":100,\"limited\":true,\"resetsAt\":1},\"monthly\":{\"percent\":3,\"limited\":false,\"resetsAt\":1}},"
                  "\"budgets\":[{\"id\":\"b\",\"limit\":10,\"spent\":1.2,\"shared\":true}]}");
    oc_view_usage(u, b, sizeof b);
    CHECK(!strcmp(b, "Workspace Home. Go: rolling 12%, weekly 100% (limited), monthly 3%. budget $1.20 of $10.00 this month (shared)"),
          "usage: %s", b);
    char small[10];
    oc_view_usage(u, small, sizeof small);
    CHECK(strlen(small) == 9, "usage truncated safely");
    oc_view_usage(err, b, sizeof b);
    CHECK(!strcmp(b, "Usage: HTTP 500"), "usage error: %s", b);
    json_decref(u); json_decref(err);
}

int main(void)
{
    rows();
    pickers();
    locations();
    history();
    forms();
    transcript();
    misc();
    status_panel();
    last_reply();
    used_choice();
    return t_done("view");
}
