/* test_replay.c - recorded server traffic (tests/fixtures, upstream http-recorder format)
 * against the generated protocol layer.
 *   test_replay CASSETTE.json...
 * For every recorded 2xx JSON response: route it to its operation by method + path
 * template, decode it into the generated type, encode it again and require the same JSON
 * (unknown fields included). For every recorded SSE stream: decode each event as
 * oc_V2Event, require a known variant and an exact round trip. Finally drive two
 * operations end to end through a replay transport. */
#include "oc_api.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

static int g_unknown_events;

/* "/api/session/{sessionID}" matches "/api/session/ses_1"; one segment per {param}.
 * A trailing "*" matches the rest. */
static int path_match(const char *tpl, const char *p)
{
    while (*tpl && *p) {
        if (*tpl == '{') {
            while (*tpl && *tpl != '}') tpl++;
            if (*tpl) tpl++;
            if (*p == '/') return 0;
            while (*p && *p != '/') p++;
            continue;
        }
        if (*tpl == '*' && !tpl[1]) return 1;
        if (*tpl != *p) return 0;
        tpl++; p++;
    }
    return !*tpl && !*p;
}

static const oc_op_info *route(const char *method, const char *path)
{
    const oc_op_info *best = NULL;
    for (int i = 0; i < OC_OPS_COUNT; i++) {
        const oc_op_info *o = &oc_ops[i];
        if (strcmp(o->method, method) || !path_match(o->path, path)) continue;
        if (!best || !strchr(o->path, '{')) best = o;       /* literal paths win over templates */
    }
    return best;
}

/* "http://host:port/api/x?y" -> "/api/x" (into buf) */
static const char *url_path(const char *url, char *buf, size_t n)
{
    const char *p = strstr(url, "://");
    p = p ? strchr(p + 3, '/') : url;
    if (!p) p = "/";
    size_t k = strcspn(p, "?");
    if (k >= n) k = n - 1;
    memcpy(buf, p, k); buf[k] = 0;
    return buf;
}

static void diff_hint(json_t *want, json_t *got)
{
    const char *k; json_t *v;
    if (json_is_object(want) && json_is_object(got)) {
        json_object_foreach(want, k, v) {
            json_t *g = json_object_get(got, k);
            if (!g || !json_equal(v, g)) {
                char *a = json_dumps(v, JSON_COMPACT | JSON_ENCODE_ANY), *b = g ? json_dumps(g, JSON_COMPACT | JSON_ENCODE_ANY) : NULL;
                printf("    field %s: want %.120s got %.120s\n", k, a, b ? b : "(missing)");
                free(a); free(b);
                return;
            }
        }
        json_object_foreach(got, k, v)
            if (!json_object_get(want, k)) { printf("    extra field %s\n", k); return; }
    }
}

static void check_value(const oc_op_info *o, json_t *body, const char *where)
{
    oc_arena a; oc_arena_init(&a, 0);
    void *out = oc_arena_alloc(&a, o->out_size);
    int rc = o->decode(&a, body, out);
    CHECK(rc == OC_OK, "%s: %s decode rc=%d", where, o->id, rc);
    if (rc == OC_OK) {
        json_t *back = o->encode(out);
        int same = json_equal(back, body);
        CHECK(same, "%s: %s round trip differs", where, o->id);
        if (!same) diff_hint(body, back);
        json_decref(back);
    }
    oc_arena_free(&a);
}

static int sse(const char *text, const char *where)
{
    int n = 0;
    const char *p = text;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len > 6 && !strncmp(p, "data: ", 6)) {
            json_error_t je;
            json_t *j = json_loadb(p + 6, len - 6, 0, &je);
            CHECK(j != NULL, "%s: event %d json: %s", where, n, je.text);
            if (j) {
                oc_arena a; oc_arena_init(&a, 0);
                oc_V2Event ev;
                int rc = oc_V2Event_decode(&a, j, &ev);
                CHECK(rc == OC_OK, "%s: event %d decode rc=%d", where, n, rc);
                if (rc == OC_OK && ev.tag == OC_UNKNOWN) {
                    g_unknown_events++;
                    printf("  unknown event type %s\n", ev.tag_raw);
                }
                if (rc == OC_OK) {
                    json_t *back = oc_V2Event_encode(&ev);
                    int same = json_equal(back, j);
                    CHECK(same, "%s: event %s round trip differs", where, ev.tag_raw);
                    if (!same) diff_hint(j, back);
                    json_decref(back);
                }
                oc_arena_free(&a);
                json_decref(j);
                n++;
            }
        }
        p = e ? e + 1 : p + len;
    }
    return n;
}

/* ---- replay transport: serves the first interaction with the same method + path + query ---- */
static json_t *g_cassette;
static int replay_send(void *ctx, const oc_req *rq, oc_resp *r)
{
    (void)ctx;
    size_t i; json_t *it;
    json_array_foreach(json_object_get(g_cassette, "interactions"), i, it) {
        json_t *q = json_object_get(it, "request"), *s = json_object_get(it, "response");
        const char *url = json_string_value(json_object_get(q, "url"));
        const char *p = strstr(url, "://"); p = p ? strchr(p + 3, '/') : url;
        if (strcmp(json_string_value(json_object_get(q, "method")), rq->method) || strcmp(p, rq->path)) continue;
        r->status = (long)json_integer_value(json_object_get(s, "status"));
        const char *b = json_string_value(json_object_get(s, "body"));
        r->json = b && *b ? json_loads(b, JSON_DECODE_ANY, NULL) : NULL;
        return 0;
    }
    return -1;
}

static void end_to_end(json_t *cassette)
{
    oc_client cl = { replay_send, NULL };
    oc_arena a; oc_arena_init(&a, 0);
    json_t *doc; oc_err err;
    g_cassette = cassette;
    ocapi_server_info_in si = {0};
    oc_ServerInfo info;
    if (ocapi_server_info(&cl, &si, &a, &doc, &info, &err) == 0) {
        CHECK(info.version && *info.version, "server.info version");
        printf("  replay: server.info version %s\n", info.version);
    } else CHECK(0, "server.info via replay transport (err kind %d)", err.kind);
    json_decref(doc);
    ocapi_session_get_in sg = { .sessionID = "ses_doesnotexist" };
    oc_session_get_out sess;
    CHECK(ocapi_session_get(&cl, &sg, &a, &doc, &sess, &err) == -1 && err.kind == OC_ERR_DECLARED &&
          err.http_status == 404 && err.tag && !strcmp(err.tag, "SessionNotFoundError"), "declared 404 via replay");
    json_decref(doc);
    oc_arena_free(&a);
}

int main(int argc, char **argv)
{
    int files = 0, typed = 0, untyped = 0, errors = 0, events = 0;
    for (int f = 1; f < argc; f++) {
        json_error_t je;
        json_t *c = json_load_file(argv[f], 0, &je);
        CHECK(c != NULL, "load %s: %s", argv[f], je.text);
        if (!c) continue;
        files++;
        size_t i; json_t *it;
        json_array_foreach(json_object_get(c, "interactions"), i, it) {
            json_t *q = json_object_get(it, "request"), *s = json_object_get(it, "response");
            const char *method = json_string_value(json_object_get(q, "method"));
            char path[512], where[600];
            url_path(json_string_value(json_object_get(q, "url")), path, sizeof path);
            snprintf(where, sizeof where, "%s %s", method, path);
            long status = (long)json_integer_value(json_object_get(s, "status"));
            const char *ct = json_string_value(json_object_get(json_object_get(s, "headers"), "content-type"));
            const char *body = json_string_value(json_object_get(s, "body"));
            const oc_op_info *o = route(method, path);
            CHECK(o != NULL, "%s: no operation", where);
            if (!o) continue;
            if (ct && strstr(ct, "text/event-stream")) { events += sse(body, where); continue; }
            if (status < 200 || status > 299) { errors++; continue; }
            if (!body || !*body || !o->decode) { untyped++; continue; }
            json_t *j = json_loads(body, JSON_DECODE_ANY, &je);
            CHECK(j != NULL, "%s: body json: %s", where, je.text);
            if (!j) continue;
            check_value(o, j, where);
            typed++;
            json_decref(j);
        }
        end_to_end(c);
        json_decref(c);
    }
    CHECK(files > 0 && typed > 0, "nothing replayed");
    printf("  replay: %d file(s), %d typed responses, %d untyped, %d error responses, %d events (%d unknown)\n",
           files, typed, untyped, errors, events, g_unknown_events);
    CHECK(g_unknown_events == 0, "events the generator does not know");
    return t_done("replay");
}
