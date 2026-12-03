/* test_app.c - app/oc_app + oc_view against a live `opencode serve` (tests/live/with-server.sh).
 *   test_app BASE PASSWORD
 * Connects, makes a session, prompts it (the throwaway server has no model, so the run
 * ends without a reply or with an error), renders the transcript, interrupts, answers a
 * permission that does not exist (a notice), and prompts with nothing selected (a new
 * session is made first). */
#include "oc_app.h"
#include "oc_view.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static oc_app *A;
static unsigned seen;

/* Pumps until cond() holds or ms pass; collects the bits. */
static int until(int (*cond)(void), int ms)
{
    for (int t = 0; t < ms / 10; t++) {
        seen |= oc_app_pump(A);
        if (cond()) return 1;
        usleep(10000);
    }
    return 0;
}

static int connected(void) { return !strcmp(oc_app_connection(A), "connected"); }
static int selected(void) { return *oc_app_selected(A) != 0; }
static int idle(void) { return oc_app_busy(A) == 0; }
static int noticed(void) { return (seen & OC_APP_NOTICE) != 0; }

static char *transcript(void)
{
    oc_buf b = { 0 };
    json_t *m = oc_store_messages(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    if (m) oc_view_transcript(m, 0, &b);
    return b.p ? b.p : strdup("");
}

static int has_prompt(void)
{
    char *t = transcript();
    int ok = strstr(t, "## You\n\nhello from AROS\n") != NULL;
    free(t);
    return ok;
}

static int rows_with(const char *title)
{
    oc_view_row r[64];
    int n = oc_view_rows(oc_core_store(oc_app_core(A)), oc_app_listed(A), NULL, r, 64);
    for (int i = 0; i < n && i < 64; i++) if (!strcmp(r[i].title, title)) return 1;
    return 0;
}
static int has_row(void) { return rows_with("desk test"); }

static int catalogs(void)
{
    oc_store *st = oc_core_store(oc_app_core(A));
    return oc_store_catalog(st, OC_CAT_AGENT) && oc_store_catalog(st, OC_CAT_MODEL);
}

static int agent_is_plan(void)
{
    json_t *s = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    return s && !strcmp(json_string_value(json_object_get(s, "agent")) ? json_string_value(json_object_get(s, "agent")) : "", "plan");
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: test_app BASE PASSWORD\n"); return 2; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    oc_core_cfg cfg = { .base = argv[1], .password = argv[2] };
    A = oc_app_new(&cfg);
    CHECK(A != NULL, "app");
    CHECK(oc_app_connect(A) == 0, "connect");
    CHECK(until(connected, 10000), "connected (%s)", oc_app_connection(A));
    CHECK(seen & OC_APP_STATUS, "status bit on connect");

    CHECK(oc_app_new_session(A, "desk test") == 0 && oc_app_busy(A) >= 1, "new session sent, busy");
    CHECK(until(selected, 10000), "new session selected");
    CHECK(seen & OC_APP_SELECTED, "selected bit");
    CHECK(until(has_row, 10000), "it shows in the rows");
    CHECK(seen & OC_APP_ROWS, "rows bit");
    char first[96];
    snprintf(first, sizeof first, "%s", oc_app_selected(A));

    seen = 0;
    CHECK(oc_app_prompt(A, "hello from AROS") == 0, "prompt sent");
    CHECK(until(has_prompt, 15000), "the prompt is in the transcript");
    CHECK(seen & OC_APP_TRANSCRIPT, "transcript bit");
    until(idle, 5000);
    CHECK(!noticed(), "no notice for the prompt (%s)", oc_app_notice(A));

    oc_store *st = oc_core_store(oc_app_core(A));
    char status[96];
    oc_view_status(oc_store_session(st, first), oc_store_running(st, first), status, sizeof status);
    CHECK(strstr(status, " in, ") != NULL, "status line: %s", status);

    seen = 0;
    CHECK(oc_app_abort(A) == 0, "abort sent");
    CHECK(until(idle, 10000), "abort answered");
    CHECK(!noticed(), "abort accepted (%s)", oc_app_notice(A));

    seen = 0;
    CHECK(oc_app_permit(A, "per_nothere", "once") == 0, "permit sent");
    CHECK(until(noticed, 10000), "unknown permission -> notice");
    CHECK(strstr(oc_app_notice(A), "permission failed: HTTP 4") != NULL, "notice text: %s", oc_app_notice(A));
    CHECK(oc_app_permit(A, "per_x", "maybe") == -1, "bad decision refused");

    /* the session list from the server holds the new session */
    seen = 0;
    oc_app_relist(A);
    CHECK(until(idle, 10000) && json_object_get(oc_app_listed(A), first), "listed from the server");

    /* pickers: catalogs arrive after connect */
    CHECK(until(catalogs, 15000), "agents and models read");
    oc_view_item it[64];
    int na = oc_view_agents(oc_core_store(oc_app_core(A)), it, 64);
    int plan = -1;
    for (int i = 0; i < na && i < 64; i++) if (!strcmp(it[i].id, "plan")) plan = i;
    CHECK(plan >= 0, "plan agent offered (%d agents)", na);
    seen = 0;
    CHECK(oc_app_set_agent(A, "plan") == 0, "switch agent sent");
    CHECK(until(idle, 10000) && !noticed(), "switch agent accepted (%s)", oc_app_notice(A));
    CHECK(until(agent_is_plan, 10000), "the session's agent is plan");
    int nm = oc_view_models(oc_core_store(oc_app_core(A)), it, 64);
    if (nm > 0) {
        seen = 0;
        CHECK(oc_app_set_model(A, it[0].id) == 0, "switch model sent (%s)", it[0].id);
        CHECK(until(idle, 10000) && !noticed(), "switch model accepted (%s)", oc_app_notice(A));
    }
    CHECK(oc_app_set_model(A, "nomodel") == -1, "model without provider refused");

    seen = 0;
    CHECK(oc_app_command(A, "no-such-command", "") == 0, "command sent");
    CHECK(until(noticed, 10000) && strstr(oc_app_notice(A), "command failed"), "unknown command -> notice (%s)", oc_app_notice(A));

    /* project filter: the session's project keeps it, a made-up one drops it */
    const char *proj = json_string_value(json_object_get(oc_store_session(oc_core_store(oc_app_core(A)), first), "projectID"));
    CHECK(proj != NULL, "session has a project");
    if (proj) {
        char pid[96];
        snprintf(pid, sizeof pid, "%s", proj);
        oc_app_set_project(A, pid);
        CHECK(until(idle, 10000) && json_object_get(oc_app_listed(A), first), "listed in its project");
        oc_app_set_project(A, "nothere");
        CHECK(until(idle, 10000) && json_object_size(oc_app_listed(A)) == 0, "made-up project lists nothing");
        oc_app_set_project(A, NULL);
        until(idle, 10000);
    }

    seen = 0;
    oc_app_select(A, NULL);
    CHECK(!*oc_app_selected(A) && (oc_app_pump(A) & OC_APP_SELECTED), "deselect");
    CHECK(oc_app_abort(A) == -1, "abort with nothing selected refused");
    CHECK(oc_app_prompt(A, "hello from AROS") == 0, "prompt with nothing selected");
    CHECK(until(selected, 10000) && strcmp(oc_app_selected(A), first), "a second session made and selected");
    CHECK(until(has_prompt, 15000), "the prompt went to it");

    oc_app_free(A);
    curl_global_cleanup();
    return t_done("app");
}
