/* test_store.c - oc_store against upstream's fold oracle
 * (upstream/packages/cli-rs/parity/fixtures/F.7/folds.json, written by the TypeScript store).
 * Port of crates/store/tests/all/fold_oracle.rs: for each case, build the store ("empty", or
 * "loaded" = connected and every read of ses_a and the location done), fold the event, run
 * the reads it asks for against the fixture's routes, and compare the observed state field by
 * field. Differences the fixture allows (upstream's documented deviations) are accepted.
 *   test_store folds.json */
#include "oc_store.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

static json_t *g_routes, *g_log;
static const char *SESSIONS[] = { "ses_a", "ses_b" };
#define DIR "/project"

static void run(oc_store *s)
{
    oc_store_req rq;
    for (int guard = 0; guard < 1000 && oc_store_take_request(s, &rq); guard++) {
        char line[600];
        oc_store_req_line(&rq, line, sizeof line);
        if (g_log) json_array_append_new(g_log, json_string(line));
        json_t *route = json_object_get(g_routes, rq.path);
        if (route) oc_store_complete(s, &rq, (long)json_integer_value(json_object_get(route, "status")),
                                     json_object_get(route, "body"));
        else oc_store_complete(s, &rq, 599, NULL);
    }
}

static json_t *with_location(json_t *list)
{
    json_t *out = json_array();
    size_t i; json_t *v;
    json_array_foreach(list, i, v) {
        json_t *c = json_deep_copy(v);
        json_t *loc = json_object();
        json_object_set_new(loc, "directory", json_string(DIR));
        json_object_set_new(c, "location", loc);
        json_array_append_new(out, c);
    }
    return out;
}

static json_t *or_empty(json_t *v) { return v ? json_deep_copy(v) : json_array(); }

static json_t *observe(oc_store *s)
{
    json_t *o = json_object();
    json_object_set_new(o, "sessions", json_deep_copy(oc_store_sessions(s)));
    json_t *missing = json_array(), *family = json_object(), *status = json_object(), *messages = json_object(),
           *more = json_object(), *pending = json_object(), *perms = json_object(), *forms = json_object();
    for (int i = 0; i < 2; i++) {
        const char *id = SESSIONS[i];
        if (oc_store_missing(s, id)) json_array_append_new(missing, json_string(id));
        json_object_set_new(family, id, oc_store_family(s, id));
        json_object_set_new(status, id, json_string(oc_store_running(s, id) ? "running" : "idle"));
        json_object_set_new(messages, id, or_empty(oc_store_messages(s, id)));
        json_object_set_new(more, id, json_boolean(oc_store_more(s, id)));
        json_object_set_new(pending, id, or_empty(oc_store_pending(s, id)));
        if (oc_store_permissions(s, id)) json_object_set_new(perms, id, json_deep_copy(oc_store_permissions(s, id)));
        if (oc_store_forms(s, id)) json_object_set_new(forms, id, json_deep_copy(oc_store_forms(s, id)));
    }
    if (oc_store_forms(s, "global")) json_object_set_new(forms, "global", with_location(oc_store_forms(s, "global")));
    json_object_set_new(o, "missing", missing);
    json_object_set_new(o, "family", family);
    json_object_set_new(o, "status", status);
    json_object_set_new(o, "messages", messages);
    json_object_set_new(o, "more", more);
    json_object_set_new(o, "pending", pending);
    json_object_set_new(o, "permissions", perms);
    json_object_set_new(o, "forms", forms);
    json_object_set_new(o, "projects", oc_store_projects(s) ? json_deep_copy(oc_store_projects(s)) : json_object());
    json_t *loc = json_object();
    for (int c = 0; c < OC_CAT_COUNT; c++)
        if (c != OC_CAT_SHELL && oc_store_catalog(s, c))
            json_object_set_new(loc, oc_catalog_names[c], json_deep_copy(oc_store_catalog(s, c)));
    json_object_set_new(loc, "shell", oc_store_shells(s) ? with_location(oc_store_shells(s)) : json_array());
    json_object_set_new(o, "location", loc);
    return o;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(json_string_value(*(json_t *const *)a), json_string_value(*(json_t *const *)b));
}

static json_t *fold(json_t *event, int loaded)
{
    oc_store *s = oc_store_new(DIR);
    g_log = NULL;
    if (loaded) {
        json_t *c = json_loads("{\"id\":\"evt_connected\",\"type\":\"server.connected\",\"data\":{}}", 0, NULL);
        oc_store_apply(s, c);
        json_decref(c);
        run(s);
        oc_store_sync_session(s, "ses_a");
        oc_store_sync_messages(s, "ses_a");
        oc_store_sync_permissions(s, "ses_a");
        oc_store_sync_forms(s, "ses_a");
        oc_store_sync_pending(s, "ses_a");
        oc_store_sync_location(s);
        run(s);
    }
    g_log = json_array();
    oc_store_apply(s, event);
    run(s);
    json_t *o = observe(s);
    size_t n = json_array_size(g_log);
    json_t **v = malloc((n ? n : 1) * sizeof *v);
    for (size_t i = 0; i < n; i++) v[i] = json_array_get(g_log, i);
    qsort(v, n, sizeof *v, cmp_str);
    json_t *req = json_array();
    for (size_t i = 0; i < n; i++) json_array_append(req, v[i]);
    free(v);
    json_object_set_new(o, "requests", req);
    json_decref(g_log); g_log = NULL;
    oc_store_free(s);
    return o;
}

static int g_shown;
static void differ(const char *name, const char *field, json_t *want, json_t *got, json_t *allow, int *bad, int *allowed)
{
    if (want && got && json_equal(want, got)) return;
    size_t i; json_t *a;
    json_array_foreach(allow, i, a)
        if (!strcmp(json_string_value(json_object_get(a, "case")), name) &&
            !strcmp(json_string_value(json_object_get(a, "field")), field)) { (*allowed)++; return; }
    (*bad)++;
    if (g_shown++ < 40) {
        char *w = want ? json_dumps(want, JSON_COMPACT | JSON_SORT_KEYS | JSON_ENCODE_ANY) : NULL;
        char *g = got ? json_dumps(got, JSON_COMPACT | JSON_SORT_KEYS | JSON_ENCODE_ANY) : NULL;
        printf("  %s %s:\n    want %.600s\n    got  %.600s\n", name, field, w ? w : "<absent>", g ? g : "<absent>");
        free(w); free(g);
    }
}

/* a live title overtakes a session read in flight: the read's older title must not win */
static void rename_race(void)
{
    oc_store *s = oc_store_new("/w");
    json_t *ev = json_loads("{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_r\",\"info\":{\"id\":\"ses_r\",\"title\":\"v0\"}}}", 0, NULL);
    oc_store_apply(s, ev); json_decref(ev);
    oc_store_req rq; int have = 0;
    oc_store_req q;
    while (oc_store_take_request(s, &q)) if (q.kind == OC_READ_SESSION && !have) { rq = q; have = 1; }
    CHECK(have, "created asks for the session");
    ev = json_loads("{\"type\":\"session.renamed\",\"data\":{\"sessionID\":\"ses_r\",\"title\":\"v2\"}}", 0, NULL);
    oc_store_apply(s, ev); json_decref(ev);
    json_t *body = json_loads("{\"data\":{\"id\":\"ses_r\",\"title\":\"v1\"}}", 0, NULL);
    if (have) oc_store_complete(s, &rq, 200, body);
    json_decref(body);
    const char *t = json_string_value(json_object_get(oc_store_session(s, "ses_r"), "title"));
    CHECK(t && !strcmp(t, "v2"), "live title survives an older read: %s", t ? t : "(none)");
    oc_store_free(s);
}

/* a reconnect makes every loaded session stale until its head is read again (Phase 7 storms) */
static void reconnect_stale(void)
{
    oc_store *s = oc_store_new("/w");
    oc_store_req rq;
    json_t *ev = json_loads("{\"type\":\"server.connected\",\"data\":{}}", 0, NULL);
    oc_store_apply(s, ev);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 503, NULL);
    json_t *cr = json_loads("{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_s\",\"info\":{\"id\":\"ses_s\",\"title\":\"t\"}}}", 0, NULL);
    oc_store_apply(s, cr); json_decref(cr);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 503, NULL);
    CHECK(!oc_store_stale(s, "ses_s"), "a new session is not stale");
    oc_store_apply(s, ev);                      /* the second server.connected: a reconnect */
    json_decref(ev);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 503, NULL);
    CHECK(oc_store_stale(s, "ses_s"), "a reconnect makes it stale");
    oc_store_sync_messages(s, "ses_s");
    json_t *b = json_loads("{\"data\":[]}", 0, NULL);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, rq.kind == OC_READ_MESSAGES ? 200 : 503, b);
    json_decref(b);
    CHECK(!oc_store_stale(s, "ses_s"), "a head read clears it");
    oc_store_free(s);
}

/* a queued prompt's attachments stay on its message: queued and delivered can come in one batch, so the
 * inbox item may be gone before anyone looks at it (AROS against OpenCode 2.6.7) */
static void queued_files(void)
{
    oc_store *s = oc_store_new("/w");
    const char *evs[] = {
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_q\",\"info\":{\"id\":\"ses_q\",\"title\":\"t\"}}}",
        "{\"type\":\"session.inbox.enqueued\",\"created\":5,\"data\":{\"sessionID\":\"ses_q\",\"inboxID\":\"msg_1\",\"item\":{\"type\":\"user\","
        "\"payload\":{\"text\":\"read @note.txt\",\"files\":[{\"data\":\"aGkK\",\"mime\":\"text/plain\",\"source\":{\"type\":\"inline\"},\"name\":\"note.txt\"}]},"
        "\"delivery\":\"steer\"}}}",
        "{\"type\":\"session.inbox.delivered\",\"created\":9,\"data\":{\"sessionID\":\"ses_q\",\"inboxID\":\"msg_1\"}}",
    };
    for (int i = 0; i < 3; i++) { json_t *ev = json_loads(evs[i], 0, NULL); oc_store_apply(s, ev); json_decref(ev); }
    CHECK(json_array_size(oc_store_pending(s, "ses_q")) == 0, "delivered: nothing queued");
    json_t *m = json_array_get(oc_store_messages(s, "ses_q"), 0);
    const char *t = json_string_value(json_object_get(m, "text"));
    const char *n = json_string_value(json_object_get(json_array_get(json_object_get(m, "files"), 0), "name"));
    CHECK(t && !strcmp(t, "read @note.txt"), "the message has the prompt: %s", t ? t : "(none)");
    CHECK(n && !strcmp(n, "note.txt"), "and its file: %s", n ? n : "(none)");
    oc_store_free(s);
}

/* /api/form lists what waits in the location, the sessions' forms too: each goes to its owner */
static void forms_by_owner(void)
{
    oc_store *s = oc_store_new("/w");
    oc_store_req rq; memset(&rq, 0, sizeof rq); rq.kind = OC_READ_GLOBAL_FORMS;
    json_t *body = json_loads("{\"data\":[{\"id\":\"f1\",\"sessionID\":\"ses_a\"},{\"id\":\"f2\",\"sessionID\":\"global\"},"
        "{\"id\":\"f3\",\"sessionID\":\"ses_b\"},{\"id\":\"f4\",\"sessionID\":\"ses_a\"}]}", 0, NULL);
    for (int i = 0; i < 2; i++) {       /* a second answer replaces, it does not add */
        oc_store_complete(s, &rq, 200, body);
        CHECK(json_array_size(oc_store_forms(s, "global")) == 1, "one global form");
        CHECK(json_array_size(oc_store_forms(s, "ses_a")) == 2, "two forms of ses_a");
        CHECK(json_array_size(oc_store_forms(s, "ses_b")) == 1, "one form of ses_b");
    }
    const char *id = json_string_value(json_object_get(json_array_get(oc_store_forms(s, "global"), 0), "id"));
    CHECK(id && !strcmp(id, "f2"), "the global form is f2: %s", id ? id : "(none)");
    json_decref(body);
    oc_store_free(s);
}

/* damaged events: a permission request and a tool event without an id must not crash the store */
static void events_without_id(void)
{
    oc_store *s = oc_store_new("/w");
    const char *evs[] = {
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_i\",\"info\":{\"id\":\"ses_i\"}}}",
        "{\"type\":\"permission.asked\",\"data\":{\"id\":\"per_1\",\"sessionID\":\"ses_i\"}}",
        "{\"type\":\"permission.asked\",\"data\":{\"sessionID\":\"ses_i\"}}",
        "{\"type\":\"session.step.started\",\"data\":{\"sessionID\":\"ses_i\",\"assistantMessageID\":\"msg_1\"}}",
        "{\"type\":\"session.tool.input.started\",\"data\":{\"sessionID\":\"ses_i\",\"assistantMessageID\":\"msg_1\",\"id\":\"call_1\",\"name\":\"read\"}}",
        "{\"type\":\"session.tool.called\",\"data\":{\"sessionID\":\"ses_i\",\"assistantMessageID\":\"msg_1\",\"input\":{}}}",
    };
    for (size_t i = 0; i < sizeof evs / sizeof *evs; i++) { json_t *ev = json_loads(evs[i], 0, NULL); oc_store_apply(s, ev); json_decref(ev); }
    CHECK(json_array_size(oc_store_permissions(s, "ses_i")) == 2, "both requests are kept");
    json_t *part = json_array_get(json_object_get(json_array_get(oc_store_messages(s, "ses_i"), 0), "content"), 0);
    const char *st = json_string_value(json_object_get(json_object_get(part, "state"), "status"));
    CHECK(st && !strcmp(st, "streaming"), "a call that names no tool changes none: %s", st ? st : "(none)");
    oc_store_free(s);
}

/* model.selected without `previous`: the row names the model that was replaced, not the new one */
static void model_previous(void)
{
    oc_store *s = oc_store_new("/w");
    const char *evs[] = {
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_m\",\"info\":{\"id\":\"ses_m\",\"title\":\"t\",\"model\":{\"id\":\"old\",\"providerID\":\"p\"}}}}",
        "{\"type\":\"session.inbox.enqueued\",\"created\":5,\"data\":{\"sessionID\":\"ses_m\",\"inboxID\":\"msg_1\",\"item\":{\"type\":\"user\",\"payload\":{\"text\":\"x\"},\"delivery\":\"steer\"}}}",
        "{\"type\":\"session.inbox.delivered\",\"created\":6,\"data\":{\"sessionID\":\"ses_m\",\"inboxID\":\"msg_1\"}}",
        "{\"id\":\"evt_2\",\"type\":\"session.model.selected\",\"created\":7,\"data\":{\"sessionID\":\"ses_m\",\"model\":{\"id\":\"new\",\"providerID\":\"p\"}}}",
    };
    for (int i = 0; i < 4; i++) { json_t *ev = json_loads(evs[i], 0, NULL); oc_store_apply(s, ev); json_decref(ev); }
    json_t *all = oc_store_messages(s, "ses_m"), *m = json_array_get(all, json_array_size(all) - 1);
    const char *p = json_string_value(json_object_get(json_object_get(m, "previous"), "id"));
    CHECK(p && !strcmp(p, "old"), "previous model: %s", p ? p : "(none)");
    oc_store_free(s);
}

/* An undo (revert.committed) reads the inbox again when something was waiting: automation prompt
 * IDs do not sort in time order, so hiding at the boundary is only the first pass (upstream
 * sessions.rs, on_revert_committed -> Effect::Pending -> pending_sync). The answer puts a still
 * waiting message and its row back, once; a row already there is not doubled; with nothing
 * waiting there is no read. */
static void undo_reload(void)
{
    const char *evs[] = {
        "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_u\",\"info\":{\"id\":\"ses_u\",\"title\":\"t\"}}}",
        "{\"type\":\"session.inbox.enqueued\",\"created\":5,\"data\":{\"sessionID\":\"ses_u\",\"inboxID\":\"msg_0001\",\"item\":{\"type\":\"user\",\"payload\":{\"text\":\"x\"},\"delivery\":\"steer\"}}}",
        "{\"id\":\"evt_u\",\"type\":\"session.revert.committed\",\"created\":8,\"data\":{\"sessionID\":\"ses_u\",\"to\":\"msg_0000\"}}",
        "{\"type\":\"session.inbox.enqueued\",\"created\":6,\"data\":{\"sessionID\":\"ses_u\",\"inboxID\":\"msg_0001\",\"item\":{\"type\":\"user\",\"payload\":{\"text\":\"x\"},\"delivery\":\"steer\"}}}",
    };
    const char *ans =
        "{\"data\":[{\"id\":\"msg_0001\",\"sessionID\":\"ses_u\",\"time\":{\"created\":5},\"type\":\"user\",\"delivery\":\"steer\",\"payload\":{\"text\":\"x\"}}]}";
    oc_store *s = oc_store_new("/w");
    oc_store_req rq;
    json_t *ev, *body;
    ev = json_loads(evs[0], 0, NULL); oc_store_apply(s, ev); json_decref(ev);
    ev = json_loads(evs[1], 0, NULL); oc_store_apply(s, ev); json_decref(ev);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 599, NULL);   /* the setup's session read */
    ev = json_loads(evs[2], 0, NULL); oc_store_apply(s, ev); json_decref(ev);
    int n = 0, inbox = 0;
    while (oc_store_take_request(s, &rq)) { n++; inbox += rq.kind == OC_READ_PENDING && !strcmp(rq.path, "/api/session/ses_u/inbox"); }
    CHECK(n == 1 && inbox == 1, "the undo queues one inbox read: %d read, %d of them the inbox", n, inbox);
    if (n == 1) {
        body = json_loads(ans, 0, NULL);
        oc_store_complete(s, &rq, 200, body);
        json_decref(body);
    }
    json_t *p = oc_store_pending(s, "ses_u"), *all = oc_store_messages(s, "ses_u");
    CHECK(p && json_array_size(p) == 1, "the answer lets the message wait again");
    int rows = 0;
    for (size_t k = 0; all && k < json_array_size(all); k++) {
        const char *mid = json_string_value(json_object_get(json_array_get(all, k), "id"));
        if (mid && !strcmp(mid, "msg_0001")) rows++;
    }
    CHECK(rows == 1, "its row is back once: %d", rows);
    /* a second undo, and an enqueue overtakes its read: the row is back before the answer
       arrives, and the answer must not put a second one next to it */
    ev = json_loads(evs[2], 0, NULL); oc_store_apply(s, ev); json_decref(ev);
    n = 0;
    while (oc_store_take_request(s, &rq)) n++;
    CHECK(n == 1, "a second undo reads again: %d", n);
    ev = json_loads(evs[3], 0, NULL); oc_store_apply(s, ev); json_decref(ev);
    if (n == 1) {
        body = json_loads(ans, 0, NULL);
        oc_store_complete(s, &rq, 200, body);
        json_decref(body);
    }
    p = oc_store_pending(s, "ses_u"); all = oc_store_messages(s, "ses_u");
    CHECK(p && json_array_size(p) == 1, "after the overtake the message waits once");
    rows = 0;
    for (size_t k = 0; all && k < json_array_size(all); k++) {
        const char *mid = json_string_value(json_object_get(json_array_get(all, k), "id"));
        if (mid && !strcmp(mid, "msg_0001")) rows++;
    }
    CHECK(rows == 1, "the row already there is not doubled: %d", rows);
    oc_store_free(s);
    /* nothing waiting: the undo reads nothing */
    oc_store *t = oc_store_new("/w");
    ev = json_loads("{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_v\",\"info\":{\"id\":\"ses_v\",\"title\":\"t\"}}}", 0, NULL);
    oc_store_apply(t, ev); json_decref(ev);
    while (oc_store_take_request(t, &rq)) oc_store_complete(t, &rq, 599, NULL);
    ev = json_loads("{\"id\":\"evt_v\",\"type\":\"session.revert.committed\",\"created\":8,\"data\":{\"sessionID\":\"ses_v\",\"to\":\"msg_0000\"}}", 0, NULL);
    oc_store_apply(t, ev); json_decref(ev);
    n = 0;
    while (oc_store_take_request(t, &rq)) n++;
    CHECK(n == 0, "with nothing waiting the undo queues no read: %d", n);
    oc_store_free(t);
}

int main(int argc, char **argv)
{
    rename_race();
    reconnect_stale();
    queued_files();
    forms_by_owner();
    events_without_id();
    model_previous();
    undo_reload();
    if (argc < 2) { printf("usage: test_store folds.json\n"); return 2; }
    json_error_t je;
    json_t *fx = json_load_file(argv[1], 0, &je);
    CHECK(fx != NULL, "load %s: %s", argv[1], je.text);
    if (!fx) return t_done("store");
    g_routes = json_object_get(fx, "routes");
    json_t *allow = json_object_get(fx, "allow");
    int cases = 0, bad_cases = 0, fields = 0, bad = 0, allowed = 0;
    size_t i; json_t *c;
    json_array_foreach(json_object_get(fx, "cases"), i, c) {
        char name[160];
        snprintf(name, sizeof name, "%s@%s", json_string_value(json_object_get(c, "name")),
                 json_string_value(json_object_get(c, "state")));
        json_t *got = fold(json_object_get(c, "event"), !strcmp(json_string_value(json_object_get(c, "state")), "loaded"));
        json_t *want = json_object_get(c, "expected");
        int before = bad;
        const char *k; json_t *w;
        void *tmp;
        /* every key of an object field on its own (messages.ses_a), else the whole field */
        json_t *keys = json_object();
        json_object_foreach(want, k, w) json_object_set(keys, k, json_true());
        json_object_foreach(got, k, w) json_object_set(keys, k, json_true());
        json_object_foreach_safe(keys, tmp, k, w) {
            json_t *a = json_object_get(want, k), *b = json_object_get(got, k);
            if (json_is_object(a) && json_is_object(b)) {
                json_t *inner = json_object();
                const char *ik; json_t *iv;
                json_object_foreach(a, ik, iv) json_object_set(inner, ik, json_true());
                json_object_foreach(b, ik, iv) json_object_set(inner, ik, json_true());
                json_object_foreach(inner, ik, iv) {
                    char field[200];
                    snprintf(field, sizeof field, "%s.%s", k, ik);
                    fields++;
                    differ(name, field, json_object_get(a, ik), json_object_get(b, ik), allow, &bad, &allowed);
                }
                json_decref(inner);
            } else {
                fields++;
                differ(name, k, a, b, allow, &bad, &allowed);
            }
        }
        json_decref(keys);
        json_decref(got);
        cases++;
        if (bad > before) bad_cases++;
    }
    printf("  store oracle: %d cases, %d fields, %d differ (%d cases), %d allowed by upstream deviations\n",
           cases, fields, bad, bad_cases, allowed);
    /* upstream adds cases with new tags (v2.4.4: 224, v2.4.5: 226); fewer means cases were
       dropped or the fixture did not load, which needs a look */
    CHECK(cases >= 224, "case count %d, fewer than the 224 of v2.4.4", cases);
    CHECK(bad == 0, "%d fold differences", bad);
    json_decref(fx);
    return t_done("store");
}
