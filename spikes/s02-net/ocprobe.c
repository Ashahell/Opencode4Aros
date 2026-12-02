/* ocprobe - Phase 0 network spike (S0.2 HTTP+auth, S0.3 SSE, S0.4 WebSocket).
 * Builds for Linux and AROS from the same source; uses curl + jansson + the
 * ocgen-generated decoders.
 *
 *   ocprobe info BASE USER PASS
 *   ocprobe sse  BASE USER PASS SECONDS
 *   ocprobe ws   BASE USER PASS
 *
 * BASE is e.g. http://10.0.2.2:4096 . Exit code 0 = PASS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <stdarg.h>
#include <curl/curl.h>
#include <jansson.h>
#include "oc_types.h"
#include "oc_api.h"

#ifdef __AROS__
#include <proto/dos.h>
static void nap_ms(int ms) { Delay(ms / 20 ? ms / 20 : 1); }
#else
#include <unistd.h>
static void nap_ms(int ms) { usleep(ms * 1000); }
#endif

static const char *g_base, *g_user, *g_pass;

/* crash-proof trace: open/append/close per line so it survives a guru */
static void T(const char *fmt, ...)
{
#ifdef __AROS__
    FILE *f = fopen("RAM:ocprobe.trace", "a");
#else
    FILE *f = getenv("OCPROBE_TRACE") ? fopen(getenv("OCPROBE_TRACE"), "a") : NULL;
#endif
    if (!f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fclose(f);
}

/* curl diagnostics: error buffer + verbose log (AROS: RAM:curl.log) */
static char g_errbuf[CURL_ERROR_SIZE];
static void dbg_opts(CURL *c)
{
    static FILE *log;
#ifdef __AROS__
    if (!log) log = fopen("RAM:curl.log", "a");
#else
    if (!log && getenv("OCPROBE_CURLLOG")) log = fopen(getenv("OCPROBE_CURLLOG"), "a");
#endif
    g_errbuf[0] = 0;
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, g_errbuf);
    if (log) { curl_easy_setopt(c, CURLOPT_STDERR, log); curl_easy_setopt(c, CURLOPT_VERBOSE, 1L); }
}

/* binary-safe substring search (pty frames start with a 0x00 control byte) */
static int contains(const char *h, size_t n, const char *needle)
{
    size_t m = strlen(needle);
    for (size_t i = 0; i + m <= n; i++)
        if (!memcmp(h + i, needle, m)) return 1;
    return 0;
}

/* ---- tiny growable buffer ---- */
typedef struct { char *p; size_t n, cap; } buf;
static size_t buf_write(char *d, size_t sz, size_t nm, void *u)
{
    buf *b = u; size_t n = sz * nm;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        while (cap < b->n + n + 1) cap *= 2;
        char *p = realloc(b->p, cap);
        if (!p) return 0;
        b->p = p; b->cap = cap;
    }
    memcpy(b->p + b->n, d, n); b->n += n; b->p[b->n] = 0;
    return n;
}

/* ---- oc_transport_fn on curl easy (blocking) ---- */
static int curl_transport(void *ctx, const oc_req *rq, oc_resp *resp)
{
    const char *method = rq->method, *path = rq->path;
    json_t *body = rq->json;
    long *status = &resp->status;
    json_t **out = &resp->json;
    (void)ctx;
    char url[1024];
    snprintf(url, sizeof url, "%s%s", g_base, path);
    T("transport %s %s", method, path);
    CURL *c = curl_easy_init();
    T("easy_init=%p", (void *)c);
    buf b = {0};
    char *payload = NULL;
    struct curl_slist *h = NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    dbg_opts(c);
    curl_easy_setopt(c, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
    curl_easy_setopt(c, CURLOPT_USERNAME, g_user);
    curl_easy_setopt(c, CURLOPT_PASSWORD, g_pass);
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, buf_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    h = curl_slist_append(h, "x-opencode-ticket: 1");
    for (const char *const *hp = rq->headers; hp && hp[0]; hp += 2)
        if (hp[1] && strcasecmp(hp[0], "x-opencode-ticket")) {
            char line[512]; snprintf(line, sizeof line, "%s: %s", hp[0], hp[1]);
            h = curl_slist_append(h, line);
        }
    if (body) {
        payload = json_dumps(body, JSON_COMPACT);
        h = curl_slist_append(h, "content-type: application/json");
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, payload);
    }
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    T("perform %s", url);
    CURLcode rc = curl_easy_perform(c);
    T("perform rc=%d err=%s", rc, g_errbuf);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, status);
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    free(payload);
    if (rc != CURLE_OK) { fprintf(stderr, "curl: %s\n", curl_easy_strerror(rc)); free(b.p); return -1; }
    json_error_t je;
    *out = b.n ? json_loadb(b.p, b.n, 0, &je) : NULL;
    free(b.p);
    return 0;
}

static oc_client g_client = { curl_transport, NULL };

/* ---- S0.2 ---- */
static int cmd_info(void)
{
    oc_arena a; oc_arena_init(&a, 0);
    json_t *doc = NULL; oc_err err;
    ocapi_server_info_in in = {0};
    oc_ServerInfo info;
    int rc = ocapi_server_info(&g_client, &in, &a, &doc, &info, &err);
    if (rc) { printf("FAIL info: kind=%d status=%ld\n", err.kind, err.http_status); return 1; }
    printf("PASS info: version=%s pid=%lld urls=%zu (typed decode)\n", info.version, (long long)info.pid, info.urls.n);
    json_decref(doc); oc_arena_free(&a);
    /* wrong password must be rejected */
    const char *good = g_pass; g_pass = "wrong";
    rc = ocapi_server_info(&g_client, &in, &a, &doc, &info, &err);
    g_pass = good;
    printf("%s auth: wrong password -> status %ld\n", (rc && err.http_status == 401) ? "PASS" : "FAIL", err.http_status);
    json_decref(doc); oc_arena_free(&a);
    return rc && err.http_status == 401 ? 0 : 1;
}

/* ---- S0.3 ---- */
typedef struct {
    buf line;
    long frames, heartbeats, ok, unknown, bad, max_frame;
    char first_type[64];
    char last_err[128];
} sse_state;

static void sse_event(sse_state *s, const char *data)
{
    json_error_t je;
    json_t *j = json_loads(data, 0, &je);
    s->frames++;
    if ((long)strlen(data) > s->max_frame) s->max_frame = (long)strlen(data);
    if (!j) { s->bad++; snprintf(s->last_err, sizeof s->last_err, "json: %s", je.text); return; }
    oc_arena a; oc_arena_init(&a, 0);
    oc_V2Event ev;
    memset(&ev, 0, sizeof ev);
    int rc = oc_V2Event_decode(&a, j, &ev);
    if (s->frames == 1) snprintf(s->first_type, sizeof s->first_type, "%s", ev.tag_raw ? ev.tag_raw : "?");
    if (rc) { s->bad++; snprintf(s->last_err, sizeof s->last_err, "decode %s rc=%d", ev.tag_raw ? ev.tag_raw : "?", rc); }
    else if (ev.tag == OC_UNKNOWN) s->unknown++;
    else s->ok++;
    oc_arena_free(&a);
    json_decref(j);
}

static size_t sse_write(char *d, size_t sz, size_t nm, void *u)
{
    sse_state *s = u; size_t n = sz * nm;
    for (size_t i = 0; i < n; i++) {
        if (d[i] == '\n') {
            char *l = s->line.p ? s->line.p : "";
            if (!strncmp(l, "data: ", 6)) sse_event(s, l + 6);
            else if (l[0] == ':') s->heartbeats++;
            s->line.n = 0; if (s->line.p) s->line.p[0] = 0;
        } else if (d[i] != '\r') {
            buf_write(&d[i], 1, 1, &s->line);
        }
    }
    return n;
}

static int cmd_sse(long seconds)
{
    char url[512];
    snprintf(url, sizeof url, "%s/api/event", g_base);
    sse_state s; memset(&s, 0, sizeof s);
    CURL *c = curl_easy_init();
    curl_easy_setopt(c, CURLOPT_URL, url);
    dbg_opts(c);
    curl_easy_setopt(c, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
    curl_easy_setopt(c, CURLOPT_USERNAME, g_user);
    curl_easy_setopt(c, CURLOPT_PASSWORD, g_pass);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, sse_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, seconds);
    time_t t0 = time(NULL);
    CURLcode rc = curl_easy_perform(c);
    long dt = (long)(time(NULL) - t0);
    curl_easy_cleanup(c);
    printf("sse: curl=%d (%s) after %lds frames=%ld heartbeats=%ld decoded=%ld unknown=%ld bad=%ld max_frame=%ld first=%s\n",
           rc, curl_easy_strerror(rc), dt, s.frames, s.heartbeats, s.ok, s.unknown, s.bad, s.max_frame, s.first_type);
    if (s.bad) printf("sse: last error: %s\n", s.last_err);
    int pass = rc == CURLE_OPERATION_TIMEDOUT && dt >= seconds - 1 &&
               !strcmp(s.first_type, "server.connected") && s.bad == 0 && s.heartbeats > 0;
    printf("%s sse\n", pass ? "PASS" : "FAIL");
    free(s.line.p);
    return pass ? 0 : 1;
}

/* ---- S0.4 ---- */
static int cmd_ws(void)
{
    oc_arena a; oc_arena_init(&a, 0);
    json_t *doc = NULL; oc_err err;
    json_t *body = json_pack("{s:s, s:[s, s]}", "command", "/bin/sh", "args", "-c", "cat");
    ocapi_pty_create_in pin = { .body = body };
    oc_pty_create_out pout;
    if (ocapi_pty_create(&g_client, &pin, &a, &doc, &pout, &err)) {
        printf("FAIL ws: pty.create kind=%d status=%ld\n", err.kind, err.http_status); return 1;
    }
    json_decref(body);
    char *ptyid = strdup(pout.data.id ? pout.data.id : "");
    json_decref(doc);
    printf("ws: pty %s\n", ptyid);

    ocapi_pty_connect_token_in tin = { .ptyID = ptyid, .x_opencode_ticket = "1" };
    oc_pty_connect_token_out tout;
    if (ocapi_pty_connect_token(&g_client, &tin, &a, &doc, &tout, &err)) {
        printf("FAIL ws: connect-token kind=%d status=%ld\n", err.kind, err.http_status); return 1;
    }
    const char *tk = tout.data.ticket;

    char url[768];
    snprintf(url, sizeof url, "%s/api/pty/%s/connect?ticket=%s", g_base, ptyid, tk);
    if (!strncmp(url, "http", 4)) { memmove(url, url + 2, strlen(url + 2) + 1); memcpy(url, "ws", 2); }
    json_decref(doc);

    CURL *c = curl_easy_init();
    curl_easy_setopt(c, CURLOPT_URL, url);
    dbg_opts(c);
    curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L);
    CURLcode rc = curl_easy_perform(c);
    if (rc != CURLE_OK) { printf("FAIL ws: upgrade %s\n", curl_easy_strerror(rc)); return 1; }
    const char *msg = "OCPROBE_ECHO_42\n";
    size_t sent = 0;
    rc = curl_ws_send(c, msg, strlen(msg), &sent, 0, CURLWS_TEXT);
    printf("ws: send rc=%d sent=%zu\n", rc, sent);

    buf got = {0};
    int found = 0;
    for (int i = 0; i < 500 && !found; i++) {
        char rb[4096]; size_t rlen = 0; const struct curl_ws_frame *meta;
        rc = curl_ws_recv(c, rb, sizeof rb, &rlen, &meta);
        if (rc == CURLE_AGAIN) { nap_ms(20); continue; }
        if (rc != CURLE_OK) { printf("ws: recv %s\n", curl_easy_strerror(rc)); break; }
        buf_write(rb, 1, rlen, &got);
        if (got.p && contains(got.p, got.n, "OCPROBE_ECHO_42")) found = 1;
    }
    printf("%s ws: echo %s (%zu bytes received)\n", found ? "PASS" : "FAIL", found ? "seen" : "missing", got.n);
    curl_easy_cleanup(c);

    ocapi_pty_remove_in rin = { .ptyID = ptyid };
    ocapi_pty_remove(&g_client, &rin, &a, &doc, &err);
    json_decref(doc);
    free(got.p); free(ptyid); oc_arena_free(&a);
    return found ? 0 : 1;
}

/* tls: HTTPS GET with peer verification against CAFILE. EXPECT "ok" (verified 2xx with a JSON
 * body) or "fail" (verification must be refused, e.g. with a CA file that does not sign it). */
static int cmd_tls(const char *url, const char *cafile, const char *expect)
{
    CURL *c = curl_easy_init();
    buf b = {0};
    long status = 0, ver = 0;
    curl_easy_setopt(c, CURLOPT_URL, url);
    dbg_opts(c);
    curl_easy_setopt(c, CURLOPT_CAINFO, cafile);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, buf_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(c, CURLINFO_HTTP_VERSION, &ver);
    curl_easy_cleanup(c);
    int ok = 0;
    if (!strcmp(expect, "fail")) {
        ok = rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE;
        printf("%s tls: untrusted peer refused (curl=%d %s)\n", ok ? "PASS" : "FAIL", rc, curl_easy_strerror(rc));
    } else {
        json_t *j = rc == CURLE_OK && b.n ? json_loadb(b.p, b.n, 0, NULL) : NULL;
        json_t *v = json_object_get(json_array_get(json_object_get(j, "artifacts"), 0), "version");
        ok = rc == CURLE_OK && status == 200 && json_is_string(v);
        printf("%s tls: curl=%d status=%ld bytes=%zu latest=%s (%s)\n", ok ? "PASS" : "FAIL", rc, status, b.n,
               json_is_string(v) ? json_string_value(v) : "-", rc ? (g_errbuf[0] ? g_errbuf : curl_easy_strerror(rc)) : "verified");
        json_decref(j);
    }
    free(b.p);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: ocprobe info|sse|ws BASE USER PASS [SECONDS]\n"
                                    "       ocprobe tls URL CAFILE ok|fail\n"); return 2; }
    g_base = argv[2]; g_user = argv[3]; g_pass = argv[4];
    T("start %s", argv[1]);
    CURLcode gi = curl_global_init(CURL_GLOBAL_DEFAULT);
    T("global_init=%d", gi);
    const char *ver = curl_version();
    T("version=%s", ver ? ver : "(null)");
    printf("ocprobe: %s\n", ver ? ver : "?");
    int rc = 2;
    if (!strcmp(argv[1], "info")) rc = cmd_info();
    else if (!strcmp(argv[1], "sse")) rc = cmd_sse(argc > 5 ? atol(argv[5]) : 10);
    else if (!strcmp(argv[1], "ws")) rc = cmd_ws();
    else if (!strcmp(argv[1], "tls")) rc = cmd_tls(argv[2], argv[3], argv[4]);
    curl_global_cleanup();
#ifdef __AROS__
    { extern void oc_aros_tls_task_exit(void); oc_aros_tls_task_exit(); }  /* closes curl's bsdsocket base */
#endif
    return rc;
}
