/* test_ws.c - oc_ws against tests/net/mock_server.py. test_ws PORT [DEADPORT]
 *   oc_ws_url; text and binary echo with Basic auth; a ticket socket; a 3-frame 200 KB message;
 *   the server's ping answered; server close, a stream dropped without a close frame, a
 *   refused handshake (401), a dead port; a 500-message flood through a queue of 4; the
 *   close code; an oversized message; a socket outliving the handshake timeout. */
#include "oc_ws.h"
#include "oc_sys.h"
#include "t.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char base[64];

static oc_ws_msg *wait_msg(oc_ws *w, int ms)
{
    for (int t = 0; t < ms / 2; t++) {
        oc_ws_msg *m = oc_ws_take(w);
        if (m) return m;
        usleep(2000);
    }
    return NULL;
}

static int is(oc_ws_msg *m, int kind, const char *text)
{
    return m && m->kind == kind && (!text || (m->len == strlen(text) && !memcmp(m->data, text, m->len)));
}

static oc_ws *open_ws(const char *path, const char *const *query, const char *password, int queue)
{
    char *u = oc_ws_url(base, path, query);
    oc_ws_cfg c = { .url = u, .password = password, .queue = queue, .close_normal = 1 };
    oc_ws *w = oc_ws_open(&c);
    free(u);
    return w;
}

static void urls(void)
{
    const char *q1[] = { "ticket", "a b&c", NULL };
    char *u = oc_ws_url("http://h:1", "api/pty/x/connect", q1);
    CHECK(u && !strcmp(u, "ws://h:1/api/pty/x/connect?ticket=a%20b%26c"), "plain base: %s", u);
    free(u);
    const char *q2[] = { "k", "2", "z", "9", NULL };
    u = oc_ws_url("https://h/pre?k=1&x=y&k=3", "p", q2);
    CHECK(u && !strcmp(u, "wss://h/pre/p?k=2&x=y&z=9"), "prefix, replace, drop, append: %s", u);
    free(u);
    u = oc_ws_url("http://h/pre/", "p", NULL);
    CHECK(u && !strcmp(u, "ws://h/pre/p"), "prefix with slash: %s", u);
    free(u);
    CHECK(oc_ws_url("ftp://h", "p", NULL) == NULL && oc_ws_url("nonsense", "p", NULL) == NULL, "bad bases refused");
}

static void echo(void)
{
    oc_ws *w = open_ws("api/ws", NULL, "pw", 0);
    CHECK(w != NULL, "open");
    CHECK(oc_ws_send(w, OC_WS_TEXT, "h\xc3\xa9llo", 6) == 0, "send text");
    unsigned char bin[5] = { 0, 1, 2, 255, 0 };
    CHECK(oc_ws_send(w, OC_WS_BINARY, bin, sizeof bin) == 0, "send binary");
    oc_ws_msg *a = wait_msg(w, 5000), *b = wait_msg(w, 5000);
    CHECK(is(a, OC_WS_TEXT, "h\xc3\xa9llo"), "text echo (%d)", a ? a->kind : -1);
    CHECK(b && b->kind == OC_WS_BINARY && b->len == 5 && !memcmp(b->data, bin, 5), "binary echo");
    CHECK(oc_ws_state(w) == OC_WS_OPEN, "open state");
    oc_ws_msg_free(a); oc_ws_msg_free(b);

    oc_ws_send(w, OC_WS_TEXT, "big:200000", 10);
    oc_ws_msg *m = wait_msg(w, 10000);
    int ok = m && m->kind == OC_WS_BINARY && m->len == 200000;
    for (size_t i = 0; ok && i < m->len; i++) if ((unsigned char)m->data[i] != i % 251) ok = 0;
    CHECK(ok, "200000 bytes in three frames (%zu)", m ? m->len : 0);
    oc_ws_msg_free(m);

    oc_ws_send(w, OC_WS_TEXT, "ping", 4);
    m = wait_msg(w, 5000);
    CHECK(is(m, OC_WS_TEXT, "pong-ok"), "the server's ping is answered");
    oc_ws_msg_free(m);

    oc_ws_send(w, OC_WS_TEXT, "close", 5);
    m = wait_msg(w, 5000);
    CHECK(is(m, OC_WS_CLOSED, NULL), "server close -> CLOSED (%d)", m ? m->kind : -1);
    oc_ws_msg_free(m);
    CHECK(oc_ws_state(w) == OC_WS_ENDED && oc_ws_send(w, OC_WS_TEXT, "x", 1) == -1, "send after end -> -1");
    CHECK(oc_ws_take(w) == NULL, "nothing after the end");
    oc_ws_free(w);
}

static void ends(int dead)
{
    oc_ws *w = open_ws("api/ws", NULL, "pw", 0);
    oc_ws_send(w, OC_WS_TEXT, "drop", 4);
    oc_ws_msg *m = wait_msg(w, 5000);
    CHECK(is(m, OC_WS_CLOSED, NULL), "dropped stream -> CLOSED (%d %s)", m ? m->kind : -1, m ? m->data : "");
    oc_ws_msg_free(m);
    oc_ws_free(w);

    w = open_ws("api/ws", NULL, "wrong", 0);
    m = wait_msg(w, 5000);
    CHECK(m && m->kind == OC_WS_FAILED && oc_ws_http_status(w) == 401, "401 -> FAILED, status %ld (%s)", oc_ws_http_status(w), m ? m->data : "");
    oc_ws_msg_free(m);
    oc_ws_free(w);

    const char *tq[] = { "ticket", "t-1", NULL };
    w = open_ws("api/ws", tq, NULL, 0);
    oc_ws_send(w, OC_WS_TEXT, "t", 1);
    m = wait_msg(w, 5000);
    CHECK(is(m, OC_WS_TEXT, "t"), "ticket socket");
    oc_ws_msg_free(m);
    oc_ws_free(w);

    char db[64]; snprintf(db, sizeof db, "http://127.0.0.1:%d", dead);
    char *u = oc_ws_url(db, "api/ws", NULL);
    oc_ws_cfg c = { .url = u, .password = "pw" };
    w = oc_ws_open(&c);
    free(u);
    m = wait_msg(w, 8000);
    CHECK(m && m->kind == OC_WS_FAILED && oc_ws_http_status(w) == 0, "dead port -> FAILED (%s)", m ? m->data : "");
    oc_ws_msg_free(m);
    oc_ws_free(w);
}

static void flood(void)
{
    oc_ws *w = open_ws("api/ws", NULL, "pw", 4);
    oc_ws_send(w, OC_WS_TEXT, "flood:500", 9);
    usleep(300000);   /* the task must stop at 4, not buffer everything */
    int n = 0, order = 1;
    oc_ws_msg *m;
    while (n < 500 && (m = wait_msg(w, 5000))) {
        char want[16]; snprintf(want, sizeof want, "m%d", n);
        if (!is(m, OC_WS_TEXT, want)) order = 0;
        oc_ws_msg_free(m);
        n++;
    }
    CHECK(n == 500 && order, "500 messages through a queue of 4, in order (%d)", n);
    /* the close code reaches the server */
    oc_ws_close(w);
    oc_ws_free(w);
    usleep(200000);
}

static void limits(void)
{
    char *u = oc_ws_url(base, "api/ws", NULL);
    oc_ws_cfg c = { .url = u, .password = "pw", .max_message = 1000, .connect_timeout_ms = 300 };
    oc_ws *w = oc_ws_open(&c);
    free(u);
    oc_ws_send(w, OC_WS_TEXT, "big:1000", 8);
    oc_ws_msg *m = wait_msg(w, 5000);
    CHECK(m && m->kind == OC_WS_BINARY && m->len == 1000, "message at the limit");
    oc_ws_msg_free(m);
    usleep(1000000);   /* past the 600 ms handshake limit */
    oc_ws_send(w, OC_WS_TEXT, "late", 4);
    m = wait_msg(w, 5000);
    CHECK(is(m, OC_WS_TEXT, "late"), "the socket outlives the handshake timeout (%d %s)", m ? m->kind : -1, m ? m->data : "");
    oc_ws_msg_free(m);
    oc_ws_send(w, OC_WS_TEXT, "big:1001", 8);
    m = wait_msg(w, 5000);
    CHECK(m && m->kind == OC_WS_FAILED && strstr(m->data, "too large"), "over the limit -> FAILED (%s)", m ? m->data : "");
    oc_ws_msg_free(m);
    oc_ws_free(w);
}

static void close_code(void)
{
    /* stats over HTTP with curl directly: the flood socket closed with 1000 */
    char url[96]; snprintf(url, sizeof url, "%s/api/stats", base);
    CURL *c = curl_easy_init();
    char *body = NULL; size_t len = 0;
    FILE *f = open_memstream(&body, &len);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERPWD, "opencode:pw");
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    curl_easy_perform(c);
    fclose(f);
    curl_easy_cleanup(c);
    CHECK(body && strstr(body, "1000"), "close code 1000 reached the server: %s", body ? body : "");
    free(body);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: test_ws PORT [DEADPORT]\n"); return 2; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    snprintf(base, sizeof base, "http://127.0.0.1:%s", argv[1]);
    urls();
    echo();
    ends(argc > 2 ? atoi(argv[2]) : 9);
    flood();
    limits();
    close_code();
    curl_global_cleanup();
    return t_done("ws");
}
