/* storerun.c - runs the C store (ocore/src/oc_store.c) over a scenario file and prints what it does:
 * the reference for blood/storerun.blood, which must print the same JSON. See storecases.py.
 *
 * Input, one JSON value a line; a line that is no JSON object is skipped and prints nothing:
 *   {"new": "/dir"}            a fresh store; the ids seen, the waiting reads and the routes are forgotten
 *   {"routes": {path: {"status": n, "body": ...}}}    the answers {"run"} gives
 *   {"run": 1}                 answers every waiting read, oldest first, and the reads that asks for (at most
 *                              1000): from the routes, by path; status 599 and no body when there is none
 *   {"complete": n, "body": ..., "at": i}    answers waiting read i (0 when absent); skipped when there is none
 *   {"sync": what, "id": s}    session, messages, pending, permissions, forms, globalforms, location
 *   {"sync": "catalog", "n": i}
 *   anything else              an event, given to apply
 * A line with "quiet" prints nothing. Every other one prints one object: see show(). */
#include "oc_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static oc_store *s;
static oc_store_req *wait_; static size_t nwait;
static json_t *routes, *ids, *asked;
static uint64_t seen;

static void put(json_t *o, const char *k, json_t *v) { json_object_set_new(o, k, v ? json_deep_copy(v) : json_null()); }
static void note(const char *id) { if (id && *id) json_object_set_new(ids, id, json_true()); }

static void take(void)
{
    oc_store_req q;
    while (oc_store_take_request(s, &q)) {
        char line[1400], url[1400];
        oc_store_req_line(&q, line, sizeof line); oc_store_req_url(&q, url, sizeof url);
        json_array_append_new(asked, json_pack("[i,i,I,s+,s+,s+,s+]", q.kind, q.catalog, (json_int_t)q.token, q.session, "", q.message, "", line, "", url, ""));
        wait_ = realloc(wait_, (nwait + 1) * sizeof *wait_); wait_[nwait++] = q;
    }
}
static void answer(size_t i, long status, json_t *body)
{
    oc_store_req q = wait_[i];
    memmove(wait_ + i, wait_ + i + 1, (--nwait - i) * sizeof *wait_);
    json_t *c = json_deep_copy(body);
    oc_store_complete(s, &q, status, c);
    json_decref(c);
    take();
}
static void change(void *ctx, const oc_store_change *c)
{ json_array_append_new(ctx, json_pack("[I,i,s]", (json_int_t)c->rev, (int)c->what, c->session)); }

static void show(void)
{
    json_t *o = json_object(), *log = json_array(), *ses = json_object(), *cat = json_array();
    json_object_set_new(o, "asked", asked); asked = json_array();
    json_object_set_new(o, "rev", json_integer((json_int_t)oc_store_revision(s)));
    int old = oc_store_changes_since(s, seen, change, log);
    json_object_set_new(o, "log", log); json_object_set_new(o, "old", json_integer(old));
    seen = oc_store_revision(s);
    put(o, "sessions", oc_store_sessions(s));
    const char *id; json_t *v;
    json_object_foreach(ids, id, v) {
        json_t *e = json_object();
        put(e, "info", oc_store_session(s, id));
        json_object_set_new(e, "family", oc_store_family(s, id));
        json_object_set_new(e, "flags", json_pack("[i,i,i,i]", !!oc_store_missing(s, id), !!oc_store_running(s, id), !!oc_store_more(s, id), !!oc_store_stale(s, id)));
        put(e, "messages", oc_store_messages(s, id)); put(e, "pending", oc_store_pending(s, id));
        put(e, "permissions", oc_store_permissions(s, id)); put(e, "forms", oc_store_forms(s, id));
        json_object_set_new(ses, id, e);
    }
    json_object_set_new(o, "ids", ses);
    put(o, "global", oc_store_forms(s, "global")); put(o, "projects", oc_store_projects(s));
    for (int c = 0; c < OC_CAT_COUNT; c++) json_array_append_new(cat, oc_store_catalog(s, c) ? json_deep_copy(oc_store_catalog(s, c)) : json_null());
    json_object_set_new(o, "catalogs", cat); put(o, "shells", oc_store_shells(s));
    json_dumpf(o, stdout, JSON_COMPACT); putchar('\n');
    json_decref(o);
}

static void step(json_t *j)
{
    json_t *v; const char *w;
    if ((v = json_object_get(j, "new"))) {
        oc_store_free(s); s = oc_store_new(json_string_value(v));
        json_decref(ids); ids = json_object(); json_decref(routes); routes = NULL; nwait = 0; seen = 0; json_array_clear(asked);
    } else if ((v = json_object_get(j, "routes"))) { json_decref(routes); routes = json_incref(v); }
    else if (json_object_get(j, "run")) {
        for (int n = 0; n < 1000 && nwait; n++) {
            json_t *r = json_object_get(routes, wait_[0].path);
            answer(0, r ? (long)json_integer_value(json_object_get(r, "status")) : 599, json_object_get(r, "body"));
        }
    } else if ((v = json_object_get(j, "complete"))) {
        size_t i = (size_t)json_integer_value(json_object_get(j, "at"));
        if (i < nwait) answer(i, (long)json_integer_value(v), json_object_get(j, "body"));
    } else if ((w = json_string_value(json_object_get(j, "sync")))) {
        const char *id = json_string_value(json_object_get(j, "id"));
        note(id); if (!id) id = "";
        if (!strcmp(w, "session")) oc_store_sync_session(s, id);
        else if (!strcmp(w, "messages")) oc_store_sync_messages(s, id);
        else if (!strcmp(w, "pending")) oc_store_sync_pending(s, id);
        else if (!strcmp(w, "permissions")) oc_store_sync_permissions(s, id);
        else if (!strcmp(w, "forms")) oc_store_sync_forms(s, id);
        else if (!strcmp(w, "globalforms")) oc_store_sync_forms(s, NULL);
        else if (!strcmp(w, "location")) oc_store_sync_location(s);
        else if (!strcmp(w, "catalog")) oc_store_sync_catalog(s, (int)json_integer_value(json_object_get(j, "n")));
    } else { note(json_string_value(json_object_get(json_object_get(j, "data"), "sessionID"))); oc_store_apply(s, j); }
    take();
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) { fprintf(stderr, "usage: storerun SCENARIOS\n"); return 2; }
    char *line = NULL; size_t cap = 0; ssize_t n;
    ids = json_object(); asked = json_array(); s = oc_store_new("");
    while ((n = getline(&line, &cap, f)) > 0) {
        json_t *j = json_loadb(line, (size_t)n, 0, NULL);
        if (!json_is_object(j)) { json_decref(j); continue; }
        int quiet = json_object_get(j, "quiet") != NULL;
        step(j);
        json_decref(j);
        if (!quiet) show();
    }
    fflush(stdout);
    oc_store_free(s); json_decref(ids); json_decref(routes); json_decref(asked); free(wait_); free(line); fclose(f);
    return 0;
}
