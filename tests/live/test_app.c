/* test_app.c - app/oc_app + oc_view against a live `opencode serve` (tests/live/with-server.sh).
 *   test_app BASE PASSWORD
 * Connects, makes a session, prompts it (the throwaway server has no model, so the run
 * ends without a reply or with an error), renders the transcript, interrupts, answers a
 * permission that does not exist (a notice), and prompts with nothing selected (a new
 * session is made first). */
#include "oc_app.h"
#include "oc_view.h"
#include "oc_form.h"
#include "oc_qr.h"
#include <sys/stat.h>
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

static int created;
static void on_created(void *ctx, const oc_net_reply *r) { (void)ctx; created = r->err == OC_NET_OK && r->status == 200 ? 1 : -1; }
static int form_done(void) { return created != 0; }

/* the first pending form of the selected session, or NULL */
static json_t *pending_form(void)
{
    json_t *fs = oc_store_forms(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    size_t i;
    json_t *f;
    json_array_foreach(fs, i, f) {
        const char *st = json_string_value(json_object_get(json_object_get(f, "state"), "status"));
        if (!st || !strcmp(st, "pending")) return f;
    }
    return NULL;
}
static int has_form(void) { return pending_form() != NULL; }
static int no_form(void) { return pending_form() == NULL; }
static int has_prompt_text(void)
{
    char *t = transcript();
    int ok = strstr(t, "what does @notes.txt say?") != NULL;
    free(t);
    return ok;
}
static int found_any(void) { return json_array_size(oc_app_found(A)) > 0; }

/* the server's copy of the prompt carries the file (the store's copy comes from events,
 * which leave the attachment out) */
static int user_has_file(void)
{
    char path[200];
    snprintf(path, sizeof path, "/api/session/%s/message?limit=20", oc_app_selected(A));
    oc_net_reply *r = oc_net_call(oc_core_net(oc_app_core(A)), "GET", path, NULL, NULL, NULL, 0);
    json_t *j = r && r->err == OC_NET_OK ? json_loadb(r->body, r->len, 0, NULL) : NULL;
    int ok = 0;
    size_t i;
    json_t *x;
    json_array_foreach(json_object_get(j, "data"), i, x) {
        const char *t = json_string_value(json_object_get(x, "text"));
        json_t *f = json_array_get(json_object_get(x, "files"), 0);
        const char *uri = json_string_value(json_object_get(json_object_get(f, "source"), "uri"));   /* stored as {data, mime, source:{uri}, name} */
        if (t && strstr(t, "@notes.txt") && uri && !strncmp(uri, "file://", 7) && strstr(uri, "/notes.txt")) ok = 1;
    }
    if (!ok && getenv("APPDEBUG") && r) fprintf(stderr, "%.*s\n", (int)(r->len > 3000 ? 3000 : r->len), r->body);
    json_decref(j);
    oc_net_reply_free(r);
    return ok;
}

static int sub_known(void)
{
    json_t *si = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    return json_string_value(json_object_get(json_object_get(si, "location"), "directory")) != NULL;
}
static int paired(void) { return (seen & OC_APP_PAIRED) != 0; }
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

    /* forms: one made through the API, answered from the app; a second one cancelled */
    char fpath[200];
    snprintf(fpath, sizeof fpath, "/api/session/%s/form", first);
    json_t *fb = json_loads("{\"title\":\"Pick\",\"fields\":[{\"key\":\"n\",\"type\":\"integer\",\"required\":true,"
                            "\"minimum\":1},{\"key\":\"ok\",\"type\":\"boolean\",\"default\":true}]}", 0, NULL);
    created = 0;
    seen = 0;      /* before the send: the form may reach the store with the reply */
    oc_send(oc_app_core(A), "POST", fpath, fb, on_created, NULL);
    CHECK(until(form_done, 10000) && created == 1, "form created");
    CHECK(until(has_form, 10000), "form reaches the store");
    CHECK(seen & OC_APP_FORMS, "forms bit");
    json_t *form = pending_form();
    if (form) {
        char fid[96], err[96];
        snprintf(fid, sizeof fid, "%s", json_string_value(json_object_get(form, "id")));
        json_t *ans = oc_form_defaults(form);
        CHECK(oc_form_check(form, ans, err, sizeof err) == -1, "n missing: %s", err);
        json_object_set_new(ans, "n", json_integer(4));
        json_t *reply = oc_form_reply(form, ans);
        seen = 0;
        CHECK(oc_app_form_reply(A, fid, reply) == 0, "form reply sent");
        CHECK(until(idle, 10000) && !noticed(), "form reply accepted (%s)", oc_app_notice(A));
        CHECK(until(no_form, 10000), "form no longer pending");
        json_decref(reply);
        json_decref(ans);
    }
    created = 0;
    oc_send(oc_app_core(A), "POST", fpath, fb, on_created, NULL);
    until(form_done, 10000);
    CHECK(until(has_form, 10000), "second form");
    form = pending_form();
    if (form) {
        char fid[96];
        snprintf(fid, sizeof fid, "%s", json_string_value(json_object_get(form, "id")));
        seen = 0;
        CHECK(oc_app_form_cancel(A, fid) == 0, "cancel sent");
        CHECK(until(idle, 10000) && !noticed(), "cancel accepted (%s)", oc_app_notice(A));
        CHECK(until(no_form, 10000), "cancelled form gone");
    }
    json_decref(fb);

    /* @file: a file in the location is found, picked and attached */
    const char *dir = oc_core_directory(oc_app_core(A));
    char fname[512];
    snprintf(fname, sizeof fname, "%s/notes.txt", dir ? dir : ".");
    FILE *nf = fopen(fname, "w");
    if (nf) { fputs("remember the milk\n", nf); fclose(nf); }
    CHECK(nf != NULL, "wrote %s", fname);
    seen = 0;
    CHECK(oc_app_find(A, "notes") == 0, "find sent");
    CHECK(until(found_any, 10000) && (seen & OC_APP_FOUND), "file found");
    const char *fp = json_string_value(json_object_get(json_array_get(oc_app_found(A), 0), "path"));
    CHECK(fp && !strcmp(fp, "notes.txt"), "found path: %s", fp ? fp : "");
    oc_app_pick_file(A, "notes.txt");
    CHECK(oc_app_prompt(A, "what does @notes.txt say?") == 0, "prompt with a mention");
    CHECK(until(has_prompt_text, 15000) && user_has_file(), "the user message carries the file");

    oc_app_abort(A);
    until(idle, 10000);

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
        oc_app_set_project(A, pid);
        until(idle, 10000);
        /* a location below the project: new sessions go there, the list keeps only them */
        const char *root = oc_core_directory(oc_app_core(A));
        char sub[600];
        snprintf(sub, sizeof sub, "%s/sub", root ? root : "/nonexistent");
        mkdir(sub, 0755);
        oc_app_select(A, NULL);
        oc_app_set_location(A, sub);
        CHECK(!strcmp(oc_app_location(A), sub) && !strcmp(oc_app_work_directory(A), sub), "location set, work there");
        until(idle, 10000);
        CHECK(json_object_size(oc_app_listed(A)) == 0, "nothing listed there yet");
        CHECK(oc_app_new_session(A, "in sub") == 0 && until(selected, 10000), "session made at the location");
        until(sub_known, 10000);
        json_t *si = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
        const char *sd = json_string_value(json_object_get(json_object_get(si, "location"), "directory"));
        CHECK(sd && !strcmp(sd, sub), "the store has it there (%s)", sd ? sd : "none");
        oc_app_relist(A);
        until(idle, 10000);
        CHECK(json_object_size(oc_app_listed(A)) == 1 && json_object_get(oc_app_listed(A), oc_app_selected(A)),
              "listed at the location: only it (%zu)", json_object_size(oc_app_listed(A)));
        oc_view_item it[8];
        int nl = oc_view_locations(oc_core_store(oc_app_core(A)), oc_app_listed(A), pid, it, 8);
        int has_sub = 0;
        for (int i = 0; i < nl && i < 8; i++) if (!strcmp(it[i].id, sub) && !strcmp(it[i].label, "sub")) has_sub = 1;
        CHECK(has_sub, "picker offers \"sub\" (%d locations)", nl);
        oc_app_set_location(A, NULL);
        until(idle, 10000);
        CHECK(json_object_get(oc_app_listed(A), first) != NULL, "whole project again");
        oc_app_set_location(A, sub);
        oc_app_set_project(A, NULL);
        CHECK(!*oc_app_location(A), "a project change clears the location");
        until(idle, 10000);
        oc_app_select(A, first);
    }

    /* pairing: a one-time link; redeeming it gives a token once */
    seen = 0;
    CHECK(oc_app_pair(A) == 0, "pair asked");
    CHECK(until(paired, 10000), "pair link arrived");
    double ttl = 0;
    const char *link = oc_app_pair_link(A, &ttl);
    char want[300];
    snprintf(want, sizeof want, "%s/auth/connect/", argv[1]);
    CHECK(!strncmp(link, want, strlen(want)) && strlen(link) > strlen(want) + 10 && ttl > 0,
          "link under /auth/connect/, ttl %.0f s", ttl);
    char err[200];
    char *tok = oc_pair(argv[1], link + strlen(want), NULL, err, sizeof err);
    CHECK(tok && *tok, "the code redeems (%s)", tok ? "token" : err);
    free(tok);
    tok = oc_pair(argv[1], link + strlen(want), NULL, err, sizeof err);
    CHECK(!tok, "only once (%s)", err);
    free(tok);
    oc_qr q;
    CHECK(oc_qr_encode(link, strlen(link), &q) == 0 && q.version <= 5, "the link fits a small QR code (v%d)", q.version);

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
