/* test_app.c - app/oc_app + oc_view against a live `opencode serve` (tests/live/with-server.sh).
 *   test_app BASE PASSWORD
 * Connects, makes a session, prompts it (the throwaway server has no model, so the run
 * ends without a reply or with an error), renders the transcript, interrupts, answers a
 * permission that does not exist (a notice), and prompts with nothing selected (a new
 * session is made first). */
#include "oc_app.h"
#include "oc_view.h"
#include "oc_rexx.h"
#include "oc_form.h"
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
    static oc_view_row r[64];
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

/* the server's copy of the prompt carries the file */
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

/* the newest user message (or the queued prompt) carries the dropped file, inline */
static int user_has_data(void)
{
    oc_store *st = oc_core_store(oc_app_core(A));
    json_t *m = oc_store_messages(st, oc_app_selected(A));
    json_t *q = oc_store_pending(st, oc_app_selected(A));
    char *d = json_dumps(m, 0), *e = json_dumps(q, 0);
    int ok = (d && strstr(d, "\"note.txt\"") && strstr(d, "text/plain")) || (e && strstr(e, "\"note.txt\"") && strstr(e, "text/plain"));
    free(d);
    free(e);
    return ok;
}
static char alert_seen[200];
static int finished_alert(void)
{
    json_t *x;
    while ((x = oc_app_take_alert(A))) {
        const char *k = json_string_value(json_object_get(x, "kind"));
        snprintf(alert_seen, sizeof alert_seen, "%s: %s", k ? k : "?", json_string_value(json_object_get(x, "text")) ?: "");
        int ok = k && !strcmp(k, "finished") && !strcmp(json_string_value(json_object_get(x, "session")) ?: "", oc_app_selected(A));
        json_decref(x);
        if (ok) return 1;
    }
    return 0;
}
static int dir_in(void) { return (seen & OC_APP_DIR) != 0; }
static int file_in(void) { return (seen & OC_APP_FILE) != 0; }
static int diff_in(void) { return (seen & OC_APP_DIFF) != 0; }
static int reverted(void) { return *oc_app_reverted(A) != 0; }
static int not_reverted(void) { return *oc_app_reverted(A) == 0; }
static int all_listed_match(const char *word)
{
    const char *id;
    json_t *v;
    json_object_foreach((json_t *)oc_app_listed(A), id, v) {
        const char *t = json_string_value(json_object_get(v, "title"));
        if (!t || !strstr(t, word)) return 0;
    }
    return 1;
}
static int sub_known(void)
{
    json_t *si = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    return json_string_value(json_object_get(json_object_get(si, "location"), "directory")) != NULL;
}
static char pair_code[128];
static void on_pair(void *ctx, const oc_net_reply *r)
{
    (void)ctx;
    json_t *j = r->err == OC_NET_OK && r->status == 200 ? json_loadb(r->body, r->len, 0, NULL) : NULL;
    const char *c = json_string_value(json_object_get(j, "code"));
    snprintf(pair_code, sizeof pair_code, "%s", c ? c : "");
    json_decref(j);
    created = c ? 1 : -1;
}
static int has_default(void) { return *oc_app_default_model(A, NULL) != 0; }
static int has_server_version(void) { return *oc_app_server_version(A) != 0; }
static int agent_is_plan(void)
{
    json_t *s = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    return s && !strcmp(json_string_value(json_object_get(s, "agent")) ? json_string_value(json_object_get(s, "agent")) : "", "plan");
}

static char picked[160];
static int model_is_picked(void)
{
    json_t *s = oc_store_session(oc_core_store(oc_app_core(A)), oc_app_selected(A));
    char agent[64], model[160];
    oc_view_session_choice(s, agent, sizeof agent, model, sizeof model);
    return !strcmp(model, picked);
}

/* oc_rexx_run into a fixed buffer, for the short results; the long-reply checks below keep the
 * oc_buf and compare every byte. */
static int rexx(oc_app *a, const char *name, const char *arg, char *out, size_t n)
{
    oc_buf b = { 0 };
    int rc = oc_rexx_run(a, name, arg, &b);
    snprintf(out, n, "%s", b.p ? b.p : "");
    oc_buf_free(&b);
    return rc;
}

/* Exactly n bytes of UTF-8 reply text, full of two-byte umlauts; from 4096 bytes up a umlaut
 * sits across byte 4095, where the old 4096-byte result buffer was cut, so a cut that splits a
 * character cannot pass either. */
static char *reply_text(size_t n)
{
    char *t = malloc(n + 1);
    if (!t) return NULL;
    size_t i = 0;
    while (i + 6 <= n) { memcpy(t + i, "äöü", 6); i += 6; }   /* six bytes: three umlauts */
    while (i + 2 <= n) { memcpy(t + i, "ä", 2); i += 2; }
    while (i < n) t[i++] = 'x';
    t[n] = 0;
    return t;
}

/* One synthetic assistant reply in the store: an assistant message (session.step.started) with
 * one text part (session.text.started + session.text.ended); text NULL leaves it without a
 * reply. The shapes are the server's own (oc_store.c, tests/unit/test_store.c). */
static void rexx_reply(oc_store *st, const char *sid, const char *mid, const char *text)
{
    json_t *d = json_pack("{s:s,s:s,s:i}", "sessionID", sid, "assistantMessageID", mid, "started", 1);
    json_t *ev = json_object();
    json_object_set_new(ev, "type", json_string("session.step.started"));
    json_object_set_new(ev, "data", d);
    oc_store_apply(st, ev);
    json_decref(ev);
    if (!text) return;
    d = json_pack("{s:s,s:s}", "sessionID", sid, "assistantMessageID", mid);
    ev = json_object();
    json_object_set_new(ev, "type", json_string("session.text.started"));
    json_object_set_new(ev, "data", d);
    oc_store_apply(st, ev);
    json_decref(ev);
    d = json_pack("{s:s,s:s,s:s}", "sessionID", sid, "assistantMessageID", mid, "text", text);
    ev = json_object();
    json_object_set_new(ev, "type", json_string("session.text.ended"));
    json_object_set_new(ev, "data", d);
    oc_store_apply(st, ev);
    json_decref(ev);
}

/* LASTREPLY must give back every byte of a reply of exactly n bytes (the 2026-12-31 bug cut
 * at 4096). The reply lives in a synthetic session the server never heard of, so the check
 * does not depend on what the server answered; the tab closes again and the selection goes
 * back to its neighbour. */
static void lastreply_bytes(oc_app *a, size_t n)
{
    char *text = reply_text(n);
    CHECK(text != NULL, "built %zu bytes of reply text", n);
    if (!text) return;
    char sid[32], mid[40];
    snprintf(sid, sizeof sid, "ses_rexx_%zu", n);
    snprintf(mid, sizeof mid, "msg_rexx_%zu", n);
    rexx_reply(oc_core_store(oc_app_core(a)), sid, mid, text);
    oc_app_select(a, sid);
    oc_buf b = { 0 };
    int rc = oc_rexx_run(a, "LASTREPLY", NULL, &b);
    CHECK(rc == OC_REXX_OK && b.len == n && b.p && !memcmp(b.p, text, n),
          "LASTREPLY gives all %zu bytes (got %zu, rc %d)", n, b.len, rc);
    oc_buf_free(&b);
    oc_app_close_tab(a, sid);
    free(text);
}

/* LASTREPLY with a session whose run left no reply: 0 and an empty result. */
static void lastreply_none(oc_app *a)
{
    rexx_reply(oc_core_store(oc_app_core(a)), "ses_rexx_none", "msg_rexx_none", NULL);
    oc_app_select(a, "ses_rexx_none");
    oc_buf b = { 0 };
    int rc = oc_rexx_run(a, "LASTREPLY", NULL, &b);
    CHECK(rc == OC_REXX_OK && (!b.p || !b.len), "LASTREPLY with no reply: rc %d, %zu bytes", rc, b.len);
    oc_buf_free(&b);
    oc_app_close_tab(a, "ses_rexx_none");
}

/* Large arrays are static: a program started from an AROS Shell has 40960 bytes of stack, and an
 * overflow there corrupts the machine. ci/aros-stack.sh checks it. */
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

    /* ARexx commands */
    {
        char r[512];
        CHECK(rexx(A, "getstatus", NULL, r, sizeof r) == OC_REXX_OK && !strncmp(r, "connected ", 10) && strstr(r, first),
              "GETSTATUS: %s", r);
        CHECK(rexx(A, "OPEN", "ses_nothere", r, sizeof r) == OC_REXX_ERROR, "OPEN unknown session fails");
        CHECK(rexx(A, "FROB", NULL, r, sizeof r) == OC_REXX_UNKNOWN, "unknown command");
        CHECK(rexx(A, "PROMPT", "", r, sizeof r) == OC_REXX_ERROR, "PROMPT needs text");
        CHECK(rexx(A, "LASTREPLY", NULL, r, sizeof r) == OC_REXX_OK, "LASTREPLY answers (%zu bytes)", strlen(r));
        oc_app_select(A, NULL);
        CHECK(rexx(A, "ABORT", NULL, r, sizeof r) == OC_REXX_WARN, "ABORT with no session warns");
        CHECK(rexx(A, "LASTREPLY", NULL, r, sizeof r) == OC_REXX_WARN, "LASTREPLY with no session warns");
        CHECK(rexx(A, "GETSTATUS", NULL, r, sizeof r) == OC_REXX_OK && !strcmp(r, "connected idle none"), "GETSTATUS none: %s", r);
        CHECK(rexx(A, "OPEN", first, r, sizeof r) == OC_REXX_OK && !strcmp(oc_app_selected(A), first), "OPEN selects");
    }

    /* the ARexx result limit: one ARexx string holds at most 65535 bytes (CreateArgstring's
     * length is a UWORD, compiler/include/rexx/storage.h:97), checked at and around it */
    CHECK(oc_rexx_fits(0), "the limit fits 0 bytes");
    CHECK(oc_rexx_fits(OC_REXX_MAXRESULT - 1), "the limit fits %d bytes", OC_REXX_MAXRESULT - 1);
    CHECK(oc_rexx_fits(OC_REXX_MAXRESULT), "the limit fits %d bytes", OC_REXX_MAXRESULT);
    CHECK(!oc_rexx_fits(OC_REXX_MAXRESULT + 1), "the limit refuses %d bytes", OC_REXX_MAXRESULT + 1);
    CHECK(!oc_rexx_fits(200000), "the limit refuses 200000 bytes");
    CHECK(!oc_rexx_fits((size_t)-1), "the limit refuses any longer length");

    /* LASTREPLY returns the whole reply, not its first 4 KB (2026-12-31 bug): at 4095, 4096,
     * 4097 and 60000 bytes, with two-byte umlauts across the old cut */
    lastreply_bytes(A, 4095);
    lastreply_bytes(A, 4096);
    lastreply_bytes(A, 4097);
    lastreply_bytes(A, 60000);
    lastreply_none(A);

    /* the session list from the server holds the new session */
    seen = 0;
    oc_app_relist(A);
    CHECK(until(idle, 10000) && json_object_get(oc_app_listed(A), first), "listed from the server");

    /* pickers: catalogs arrive after connect */
    CHECK(until(catalogs, 15000), "agents and models read");
    {
        const char *dn = NULL;
        CHECK(until(has_server_version, 15000) && strchr("0123456789v", *oc_app_server_version(A)),
              "server version %s", oc_app_server_version(A));
        CHECK(until(has_default, 30000) && strchr(oc_app_default_model(A, &dn), '/') && dn && *dn, "default model %s (%s)",
              oc_app_default_model(A, &dn), dn ? dn : "");
    }
    static oc_view_item it[64];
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
        snprintf(picked, sizeof picked, "%s", it[nm - 1].id);
        seen = 0;
        CHECK(oc_app_set_model(A, picked) == 0 && until(idle, 10000) && until(model_is_picked, 10000),
              "the session's model is the pick (%s)", picked);
        /* the pick stays for sessions made later, not only the one that was open */
        CHECK(!strcmp(oc_app_chosen_model(A), picked), "the pick is kept for new sessions");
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

    /* files: the folder lists notes.txt, reading it gives its bytes */
    seen = 0;
    CHECK(oc_app_list_dir(A, NULL) == 0 && until(dir_in, 10000), "folder listed");
    int has_notes = 0;
    size_t ei;
    json_t *en;
    json_array_foreach(oc_app_entries(A), ei, en)
        if (!strcmp(json_string_value(json_object_get(en, "path")) ?: "", "notes.txt") &&
            !strcmp(json_string_value(json_object_get(en, "type")) ?: "", "file")) has_notes = 1;
    CHECK(has_notes, "notes.txt among %zu entries", json_array_size(oc_app_entries(A)));
    seen = 0;
    CHECK(oc_app_read_file(A, "notes.txt") == 0 && until(file_in, 10000), "file read");
    const char *rpath = NULL;
    size_t flen = 0;
    const char *rbytes = oc_app_file(A, &rpath, &flen);
    CHECK(rbytes && flen == 18 && !strcmp(rbytes, "remember the milk\n") && !strcmp(rpath, "notes.txt"), "file bytes (%zu)", flen);
    seen = 0;
    CHECK(oc_app_read_file(A, "no such.txt") == 0 && until(noticed, 10000), "missing file gives a notice");

    /* diff of the last turn: nothing changed, so no files; a revert stages and clears */
    const char *turn = oc_app_last_turn(A);
    CHECK(turn != NULL, "last turn found");
    seen = 0;
    CHECK(oc_app_diff_turn(A, NULL) == 0 && until(diff_in, 10000) && json_is_array(oc_app_diffs(A)), "turn diff answered (%zu files)",
          json_array_size(oc_app_diffs(A)));
    if (turn) {
        char tid[96];
        snprintf(tid, sizeof tid, "%s", turn);
        CHECK(oc_app_revert(A, tid) == 0 && until(reverted, 10000) && !strcmp(oc_app_reverted(A), tid), "revert staged at %s", tid);
        CHECK(oc_app_unrevert(A) == 0 && until(not_reverted, 10000), "revert cleared");
    }

    /* status panel: every part arrives; this directory is not a repository */
    CHECK(oc_app_info_refresh(A) == 0 && until(idle, 15000), "status panel answered");
    {
        const json_t *in = oc_app_info(A);
        static const char *const parts[] = { "mcp", "provider", "plugin", "usage", "vcs", "vcs_status", "branches",
                                             "integration", "worktree" };
        int got = 0;
        for (int k = 0; k < 9; k++) got += json_object_get(in, parts[k]) != NULL;
        CHECK(got == 9, "status parts %d of 9", got);
        CHECK(json_is_array(json_object_get(in, "integration")), "integration list");
        CHECK(json_is_array(json_object_get(in, "mcp")) && json_is_array(json_object_get(in, "plugin")), "mcp and plugin lists");
        static oc_view_item it[16];
        int np = oc_view_providers(json_object_get(in, "provider"), it, 16);
        CHECK(np >= 1, "providers listed (%d)", np);
        char vb[200];
        oc_view_vcs(json_object_get(in, "vcs"), json_object_get(in, "vcs_status"), json_object_get(in, "branches"), vb, sizeof vb);
        CHECK(vb[0] != 0, "vcs line: %s", vb);
        char ub[300];
        oc_view_usage(json_object_get(in, "usage"), ub, sizeof ub);
        CHECK(!strcmp(ub, "Usage: not signed in to OpenCode Console"), "usage: %s", ub);
    }
    seen = 0;
    CHECK(oc_app_mcp(A, "no-such-server", 1) == 0 && until(noticed, 10000), "unknown MCP server gives a notice: %s", oc_app_notice(A));

    /* a provider key: stored, listed by its label (never shown), then removed */
    {
        const char *cred = NULL;
        CHECK(oc_app_set_key(A, "deepseek", "test-not-a-real-key", "desk test") == 0 && until(idle, 15000), "key stored");
        CHECK(until(idle, 15000) && (cred = oc_view_integration_credential(json_object_get(oc_app_info(A), "integration"), "deepseek")),
              "the key shows as a connection");
        static oc_view_item it[256];
        int ni = oc_view_integrations(json_object_get(oc_app_info(A), "integration"), it, 256);
        CHECK(ni > 1 && !strcmp(it[0].label, "DeepSeek (deepseek): key 'desk test'"), "connected provider first: %s", ni ? it[0].label : "");
        char *k = json_dumps(oc_app_info(A), 0);
        CHECK(k && !strstr(k, "test-not-a-real-key"), "the key itself is not in the panel");
        free(k);
        char cid[96];
        snprintf(cid, sizeof cid, "%s", cred ? cred : "");
        CHECK(oc_app_remove_key(A, cid) == 0 && until(idle, 15000)
              && !oc_view_integration_credential(json_object_get(oc_app_info(A), "integration"), "deepseek"), "key removed");
        CHECK(oc_app_set_key(A, "deepseek", "", NULL) == -1, "empty key refused");
    }

    /* plugins: a check answers with the list again */
    CHECK(oc_app_plugin_check(A) == 0 && until(idle, 30000) && json_is_array(json_object_get(oc_app_info(A), "plugin")), "plugin check answered");
    CHECK(oc_app_plugin_update(A, NULL, 0) == -1, "an update needs targets");

    /* tabs: every selected session has one; closing the selected one selects a neighbour */
    {
        const json_t *tabs = oc_app_tabs(A);
        CHECK(json_array_size(tabs) >= 1, "tabs open (%zu)", json_array_size(tabs));
        char cur[96];
        snprintf(cur, sizeof cur, "%s", oc_app_selected(A));
        json_t *fake = json_pack("[s,s]", "ses_tab_a", "ses_tab_b");
        oc_app_open_tabs(A, fake);
        json_decref(fake);
        size_t nt = json_array_size(oc_app_tabs(A));
        CHECK(nt >= 3 && !strcmp(json_string_value(json_array_get(oc_app_tabs(A), nt - 1)), "ses_tab_b"), "restored tabs at the end");
        oc_app_close_tab(A, "ses_tab_a");
        oc_app_close_tab(A, "ses_tab_b");
        CHECK(json_array_size(oc_app_tabs(A)) == nt - 2 && !strcmp(oc_app_selected(A), cur), "closing other tabs keeps the selection");
        CHECK(oc_app_tab_next(A, 1) != NULL, "a next tab");
        char lab[64];
        oc_view_tab_label(oc_core_store(oc_app_core(A)), oc_app_listed(A), cur, NULL, 6, lab, sizeof lab);
        CHECK(!strcmp(lab, "desk t..."), "tab label: %s", lab);
        for (int k = 0; k < OC_APP_TABS_MAX + 3; k++) {
            char id[32];
            snprintf(id, sizeof id, "ses_many_%d", k);
            json_t *one = json_pack("[s]", id);
            oc_app_open_tabs(A, one);
            json_decref(one);
        }
        CHECK(json_array_size(oc_app_tabs(A)) == OC_APP_TABS_MAX, "at most %d tabs", OC_APP_TABS_MAX);
        int still = 0;
        for (size_t k = 0; k < json_array_size(oc_app_tabs(A)); k++) still |= !strcmp(json_string_value(json_array_get(oc_app_tabs(A), k)), cur);
        CHECK(still, "the selected tab stays");
        for (int k = 0; k < OC_APP_TABS_MAX + 3; k++) {
            char id[32];
            snprintf(id, sizeof id, "ses_many_%d", k);
            oc_app_close_tab(A, id);
        }
    }

    /* worktrees of a git project: made, listed, removed */
    {
        char repo[] = "/tmp/oc-wt-XXXXXX";
        CHECK(mkdtemp(repo) != NULL, "temp repo");
        char cmd[600];
        snprintf(cmd, sizeof cmd, "cd %s && git init -q && git -c user.email=t@t -c user.name=t commit -q --allow-empty -m init", repo);
        CHECK(system(cmd) == 0, "git repo made");
        char keep[96];
        snprintf(keep, sizeof keep, "%s", oc_app_selected(A));
        oc_app_select(A, NULL);
        oc_app_set_location(A, repo);
        CHECK(until(idle, 15000), "location set");
        CHECK(oc_app_info_refresh(A) == 0 && until(idle, 20000), "status for the repo");
        CHECK(*oc_app_work_project(A), "the repo has a project (%s)", oc_app_work_project(A));
        CHECK(json_is_array(json_object_get(oc_app_info(A), "worktree")), "worktree list: %s",
              json_is_string(json_object_get(oc_app_info(A), "worktree")) ? json_string_value(json_object_get(oc_app_info(A), "worktree")) : "?");
        CHECK(oc_app_worktree_create(A, "desk-wt", NULL) == 0 && until(idle, 30000) && until(idle, 15000), "worktree create answered: %s", oc_app_notice(A));
        char made[512];
        snprintf(made, sizeof made, "%s", oc_app_worktree_made(A));
        CHECK(*made, "worktree made (%s)", oc_app_notice(A));
        static oc_view_item it[16];
        int nw = oc_view_worktrees(json_object_get(oc_app_info(A), "worktree"), it, 16), listed = 0;
        for (int k = 0; k < nw; k++) listed |= !strcmp(it[k].id, made);
        CHECK(listed, "the new worktree is listed (%d)", nw);
        CHECK(oc_app_worktree_remove(A, made) == 0 && until(idle, 30000) && until(idle, 15000), "worktree removed");
        nw = oc_view_worktrees(json_object_get(oc_app_info(A), "worktree"), it, 16);
        listed = 0;
        for (int k = 0; k < nw; k++) listed |= !strcmp(it[k].id, made);
        CHECK(!listed, "no longer listed");
        oc_app_set_location(A, NULL);
        until(idle, 10000);
        oc_app_select(A, keep);
        snprintf(cmd, sizeof cmd, "rm -rf %s", repo);
        if (system(cmd)) {}
    }

    /* a dropped file goes inline with the next prompt that names it */
    {
        static const char body[] = "dropped on the AROS window\n";
        CHECK(!strcmp(oc_app_mime("note.TXT", body, sizeof body - 1), "text/plain") && !strcmp(oc_app_mime("a.PNG", "x", 1), "image/png"),
              "mime guesses");
        CHECK(oc_app_attach(A, "note.txt", NULL, body, sizeof body - 1) == 0, "attached");
        CHECK(oc_app_attach(A, "big", NULL, body, (size_t)OC_APP_ATTACH_MAX + 1) == -1, "too big refused");
        CHECK(oc_app_prompt(A, "read @note.txt please") == 0, "prompt with the dropped file");
        int inl = until(user_has_data, 15000);
        if (!inl) {
            json_t *m = oc_store_messages(oc_core_store(oc_app_core(A)), oc_app_selected(A));
            char *d = json_dumps(json_array_get(m, json_array_size(m) - 1), 0);
            fprintf(stderr, "last message: %.600s\nnotice: %s\n", d ? d : "-", oc_app_notice(A));
            free(d);
        }
        CHECK(inl, "the file went inline");
        /* that run ends (with or without a model): an alert says so, once */
        CHECK(until(finished_alert, 60000), "a finished alert (%s)", alert_seen);
    }

    /* search: only titles that match */
    oc_app_set_search(A, "desk");
    CHECK(until(idle, 10000) && json_object_get(oc_app_listed(A), first) && all_listed_match("desk"), "search keeps \"desk test\" (%zu)",
          json_object_size(oc_app_listed(A)));
    oc_app_set_search(A, "zzz-no-such-title");
    CHECK(until(idle, 10000) && json_object_size(oc_app_listed(A)) == 0, "search with no match lists nothing");
    oc_app_set_search(A, NULL);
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
        static oc_view_item it[8];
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

    /* the connect window's pair code: a one-time code (as `opencode pair` makes) redeems once */
    created = 0;
    pair_code[0] = 0;
    oc_send(oc_app_core(A), "POST", "/api/pair", NULL, on_pair, NULL);
    CHECK(until(form_done, 10000) && created == 1 && *pair_code, "server issued a code");
    char err[200];
    char *tok = oc_pair(argv[1], pair_code, NULL, err, sizeof err);
    CHECK(tok && *tok, "the code redeems (%s)", tok ? "token" : err);
    free(tok);
    tok = oc_pair(argv[1], pair_code, NULL, err, sizeof err);
    CHECK(!tok, "only once (%s)", err);
    free(tok);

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
