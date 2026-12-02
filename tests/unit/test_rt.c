/* test_rt.c - oc_rt: arenas, path/query building, oc_call status and error handling. */
#include "oc_rt.h"
#include "t.h"
#include <string.h>
#include <stdlib.h>

static long g_status; static const char *g_body; static int g_fail;
static int send_fn(void *ctx, const oc_req *rq, oc_resp *r)
{
    (void)ctx; (void)rq;
    if (g_fail) return -1;
    r->status = g_status;
    r->json = g_body ? json_loads(g_body, 0, NULL) : NULL;
    return 0;
}

int main(void)
{
    oc_arena a; oc_arena_init(&a, 64);
    char *p1 = oc_arena_alloc(&a, 10), *p2 = oc_arena_alloc(&a, 100);
    CHECK(p1 && p2 && ((size_t)p1 & 15) == 0 && ((size_t)p2 & 15) == 0, "aligned");
    CHECK(p2[99] == 0, "zeroed");
    CHECK(a.used_total == 16 + 112, "used_total %zu", a.used_total);
    for (int i = 0; i < 1000; i++) CHECK(oc_arena_strdup(&a, "abc") != NULL, "strdup");
    oc_arena_free(&a);
    CHECK(a.head == NULL && a.used_total == 0, "freed");

    oc_buf b = {0}; int first = 1;
    oc_buf_put(&b, "/api/x/");
    oc_buf_put_escaped(&b, "a b/é~");
    oc_buf_query(&b, &first, "q", "1&2");
    oc_buf_query(&b, &first, "skip", NULL);
    oc_buf_query(&b, &first, "z", "");
    CHECK(!strcmp(b.p, "/api/x/a%20b%2F%C3%A9~?q=1%262&z="), "escaping: %s", b.p);
    oc_buf_free(&b);
    oc_buf e = {0}; oc_buf_put_escaped(&e, "");
    CHECK(e.p == NULL && e.len == 0, "empty escape");

    oc_client cl = { send_fn, NULL };
    oc_req rq = { .method = "GET", .path = "/" };
    json_t *out; oc_err err;
    g_status = 200; g_body = "{\"ok\":true}";
    CHECK(oc_call(&cl, &rq, &out, NULL, &err) == 0 && json_is_true(json_object_get(out, "ok")), "2xx");
    json_decref(out);
    g_status = 500; g_body = "{\"message\":\"boom\"}";
    CHECK(oc_call(&cl, &rq, &out, NULL, &err) == -1 && err.kind == OC_ERR_STATUS && err.http_status == 500 &&
          !strcmp(err.message, "boom"), "plain error status");
    json_decref(out);
    g_status = 401; g_body = NULL;
    CHECK(oc_call(&cl, &rq, &out, NULL, &err) == -1 && err.http_status == 401 && !out, "401 without body");
    g_fail = 1;
    CHECK(oc_call(&cl, &rq, &out, NULL, &err) == -1 && err.kind == OC_ERR_TRANSPORT, "transport failure");

    CHECK(oc_enc_string(NULL) == NULL, "enc NULL");
    json_t *s = oc_enc_string("x"); CHECK(json_is_string(s), "enc string"); json_decref(s);
    int64_t i; double d; int bo; const char *st;
    oc_arena_init(&a, 0);
    json_t *n = json_integer(5), *r = json_real(2.5), *t = json_true();
    CHECK(oc_dec_int(n, &i) == 0 && i == 5 && oc_dec_number(r, &d) == 0 && d == 2.5 && oc_dec_bool(t, &bo) == 0 && bo,
          "scalars");
    CHECK(oc_dec_string(&a, n, &st) == OC_EDECODE && oc_dec_bool(n, &bo) == OC_EDECODE, "type mismatch refused");
    json_t *big = json_real(1e300), *frac = json_real(2.5), *whole = json_real(4.0);
    CHECK(oc_dec_int(big, &i) == OC_EDECODE && oc_dec_int(frac, &i) == OC_EDECODE && oc_dec_int(whole, &i) == 0 && i == 4, "real to int");
    json_t *e1 = oc_enc_number(1e300), *e2 = oc_enc_number(3.0), *e3 = oc_enc_number(0.25);
    CHECK(json_is_real(e1) && json_is_integer(e2) && json_is_real(e3), "number encoding");
    json_decref(big); json_decref(frac); json_decref(whole); json_decref(e1); json_decref(e2); json_decref(e3);
    json_decref(n); json_decref(r); json_decref(t);
    oc_arena_free(&a);
    return t_done("rt");
}
