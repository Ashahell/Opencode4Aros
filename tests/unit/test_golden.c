/* test_golden.c - the code ocgen generates from tests/ocgen/mini-openapi.json:
 * decode/encode round trips, unknown enum values and union variants, absent vs null,
 * recursion, nested arrays, and how operations build requests (path escaping,
 * deepObject query, headers, typed/raw bodies, raw responses, declared errors). */
#include "oc_api.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

/* ---- a transport that records the request and plays back a canned response ---- */
static struct {
    char method[16], path[512], headers[512];
    json_t *json; unsigned char raw[64]; size_t raw_len;
    long status; const char *reply_json; const char *reply_bytes;
} T;

static int fake_send(void *ctx, const oc_req *rq, oc_resp *resp)
{
    (void)ctx;
    snprintf(T.method, sizeof T.method, "%s", rq->method);
    snprintf(T.path, sizeof T.path, "%s", rq->path);
    T.headers[0] = 0;
    for (const char *const *h = rq->headers; h && h[0]; h += 2)
        if (h[1]) { strcat(T.headers, h[0]); strcat(T.headers, "="); strcat(T.headers, h[1]); strcat(T.headers, ";"); }
    json_decref(T.json);
    T.json = rq->json ? json_deep_copy(rq->json) : NULL;
    T.raw_len = rq->raw ? rq->raw_len : 0;
    if (rq->raw) memcpy(T.raw, rq->raw, rq->raw_len < sizeof T.raw ? rq->raw_len : sizeof T.raw);
    resp->status = T.status;
    if (T.reply_json) resp->json = json_loads(T.reply_json, 0, NULL);
    if (T.reply_bytes) {
        resp->bytes.n = strlen(T.reply_bytes);
        resp->bytes.p = malloc(resp->bytes.n);
        memcpy(resp->bytes.p, T.reply_bytes, resp->bytes.n);
    }
    return 0;
}

static json_t *J(const char *s) { json_t *j = json_loads(s, 0, NULL); if (!j) { printf("bad test json\n"); exit(2); } return j; }

static void types(void)
{
    oc_arena a; oc_arena_init(&a, 0);
    const char *src =
        "{\"id\":\"i1\",\"kind\":\"socket\",\"size\":7,\"ratio\":0.5,\"note\":null,\"tags\":[\"a\",\"b\"],"
        "\"grid\":[[1,2],[3]],\"parent\":{\"id\":\"p\",\"kind\":\"dir\",\"size\":0,\"tags\":[]},"
        "\"meta\":{\"x\":1},\"future\":{\"kept\":true}}";
    json_t *j = J(src);
    oc_Item it; memset(&it, 0, sizeof it);
    CHECK(oc_Item_decode(&a, j, &it) == OC_OK, "decode item");
    CHECK(it.kind.v == OC_KIND__UNKNOWN && !strcmp(it.kind.raw, "socket"), "unknown enum keeps raw");
    CHECK(it.size == 7 && it.has_ratio == OC_PRESENT && it.ratio == 0.5, "numbers");
    CHECK(it.has_hidden == OC_ABSENT && it.has_note == OC_NULL, "absent vs null");
    CHECK(it.tags.n == 2 && !strcmp(((const char **)it.tags.items)[1], "b"), "string array");
    oc_array *g = it.grid.items;
    CHECK(it.grid.n == 2 && g[0].n == 2 && ((int64_t *)g[1].items)[0] == 3, "nested array");
    CHECK(it.has_parent == OC_PRESENT && it.parent && it.parent->kind.v == OC_KIND_DIR, "recursive struct by pointer");
    json_t *back = oc_Item_encode(&it);
    CHECK(json_equal(back, j), "round trip keeps every field, unknown ones too");
    json_decref(back);

    it.has_note = OC_PRESENT; it.note = "hi"; it.size = 9; it.has_ratio = OC_ABSENT;
    it.kind.v = OC_KIND_LINK;
    back = oc_Item_encode(&it);
    CHECK(!strcmp(json_string_value(json_object_get(back, "note")), "hi") &&
          json_integer_value(json_object_get(back, "size")) == 9 &&
          !json_object_get(back, "ratio") &&
          !strcmp(json_string_value(json_object_get(back, "kind")), "link") &&
          json_object_get(back, "future"), "edited fields win over raw");
    json_decref(back);

    /* built by hand, no raw document */
    oc_Item h; memset(&h, 0, sizeof h);
    const char *tags[] = { "x" };
    h.id = "n"; h.kind.v = OC_KIND_FILE; h.size = 1; h.tags.n = 1; h.tags.items = tags;
    back = oc_Item_encode(&h);
    json_t *want = J("{\"id\":\"n\",\"kind\":\"file\",\"size\":1,\"tags\":[\"x\"]}");
    CHECK(json_equal(back, want), "hand-built encode");
    json_decref(back); json_decref(want);
    json_t *bad = J("{\"id\":\"n\"}");
    CHECK(oc_Item_decode(&a, bad, &h) == OC_EDECODE, "missing required field refused");
    json_decref(bad);

    /* unions */
    const char *evs[] = {
        "{\"type\":\"item.created\",\"id\":\"e1\",\"item\":{\"id\":\"i\",\"kind\":\"file\",\"size\":1,\"tags\":[]}}",
        "{\"type\":\"server.connected\"}",
        "{\"type\":\"rpc.call\",\"data\":[1]}",
        "{\"type\":\"brand.new\",\"x\":1}",
    };
    int want_tag[] = { OC_EVENT_TAG_ITEM_CREATED, OC_EVENT_TAG_SERVER_CONNECTED, OC_EVENT_TAG_RPC__, OC_UNKNOWN };
    for (int i = 0; i < 4; i++) {
        json_t *ej = J(evs[i]);
        oc_Event ev; memset(&ev, 0, sizeof ev);
        CHECK(oc_Event_decode(&a, ej, &ev) == OC_OK && ev.tag == want_tag[i], "event %d tag %d", i, ev.tag);
        json_t *eb = oc_Event_encode(&ev);
        CHECK(json_equal(eb, ej), "event %d round trip", i);
        json_decref(eb); json_decref(ej);
    }
    CHECK(!strcmp(oc_Event_tags[OC_EVENT_TAG_RPC__], "rpc.*"), "tag names");
    oc_Event ev; memset(&ev, 0, sizeof ev);
    ev.tag = OC_EVENT_TAG_SERVER_CONNECTED;
    json_t *eb = oc_Event_encode(&ev);
    CHECK(!strcmp(json_string_value(json_object_get(eb, "type")), "server.connected"), "hand-built union gets its tag");
    json_decref(eb);
    bad = J("{\"id\":1}");
    CHECK(oc_Event_decode(&a, bad, &ev) == OC_EDECODE, "union without tag refused");
    json_decref(bad); json_decref(j);
    oc_arena_free(&a);
}

static void ops(void)
{
    oc_client cl = { fake_send, NULL };
    oc_arena a; oc_arena_init(&a, 0);
    json_t *doc; oc_err err; oc_Item out;

    T.status = 200; T.reply_json = "{\"id\":\"a b\",\"kind\":\"dir\",\"size\":3,\"tags\":[]}";
    ocapi_item_get_in g = { .itemID = "a b/c", .location_directory = "/x y", .limit = "5" };
    CHECK(ocapi_item_get(&cl, &g, &a, &doc, &out, &err) == 0, "item.get");
    CHECK(!strcmp(T.method, "GET") && !strcmp(T.path, "/api/item/a%20b%2Fc?location%5Bdirectory%5D=%2Fx%20y&limit=5"),
          "path + deepObject query: %s", T.path);
    CHECK(out.kind.v == OC_KIND_DIR && out.size == 3, "typed response");
    json_decref(doc);

    ocapi_item_get_in g2 = { .itemID = "z" };
    CHECK(ocapi_item_get(&cl, &g2, &a, &doc, &out, &err) == 0 && !strcmp(T.path, "/api/item/z"), "unset query left out");
    json_decref(doc);

    T.status = 404; T.reply_json = "{\"_tag\":\"NotFound\",\"message\":\"no item\"}";
    CHECK(ocapi_item_get(&cl, &g2, &a, &doc, &out, &err) == -1 && err.kind == OC_ERR_DECLARED &&
          err.http_status == 404 && !strcmp(err.tag, "NotFound") && !strcmp(err.message, "no item"), "declared error");
    json_decref(doc);

    T.status = 200; T.reply_json = "{\"id\":\"n\",\"kind\":\"file\",\"size\":1,\"tags\":[]}";
    oc_Item body; memset(&body, 0, sizeof body);
    body.id = "n"; body.kind.v = OC_KIND_FILE; body.size = 1;
    ocapi_item_create_in c = { .x_opencode_ticket = "1", .body_v = &body };
    CHECK(ocapi_item_create(&cl, &c, &a, &doc, &out, &err) == 0, "item.create");
    CHECK(!strcmp(T.method, "POST") && !strcmp(T.headers, "x-opencode-ticket=1;"), "header: %s", T.headers);
    CHECK(T.json && !strcmp(json_string_value(json_object_get(T.json, "id")), "n"), "typed body encoded");
    json_decref(doc);

    T.status = 204; T.reply_json = NULL;
    ocapi_blob_write_in w = { .path = "f", .raw = "abc", .raw_len = 3 };
    CHECK(ocapi_blob_write(&cl, &w, &a, &doc, &err) == 0 && T.raw_len == 3 && !memcmp(T.raw, "abc", 3) && !T.json,
          "raw body");

    T.status = 200; T.reply_bytes = "\x01\x02zz";
    oc_bytes b;
    ocapi_blob_read_in r = { .path = "f" };
    CHECK(ocapi_blob_read(&cl, &r, &a, &doc, &b, &err) == 0 && b.n == 4 && b.p[0] == 1, "raw response");
    oc_bytes_free(&b);
    T.reply_bytes = NULL;
    json_decref(T.json); T.json = NULL;
    oc_arena_free(&a);
}

int main(void)
{
    types();
    ops();
    return t_done("golden");
}
