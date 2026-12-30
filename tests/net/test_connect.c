/* test_connect.c - oc_connect() says why it failed (oc_connect_why), for each thing a user can
 * get wrong in the connect window: a one-shot local server gives the answers. */
#include "ocore.h"
#include "oc_sys.h"
#include "t.h"
#include <arpa/inet.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct srv { int fd, port; const char *answer; pthread_t t; } srv;

static void *serve(void *arg)
{
    srv *s = arg;
    int c;
    while ((c = accept(s->fd, NULL, NULL)) >= 0) {
        char b[4096]; size_t n = 0; ssize_t k;
        while (n < sizeof b - 1 && (k = read(c, b + n, sizeof b - 1 - n)) > 0) { n += k; b[n] = 0; if (strstr(b, "\r\n\r\n")) break; }
        k = write(c, s->answer, strlen(s->answer)); (void)k;
        shutdown(c, SHUT_WR);
        while (read(c, b, sizeof b) > 0) { }
        close(c);
    }
    return NULL;
}

static void srv_open(srv *s, const char *answer)
{
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t l = sizeof a;
    s->answer = answer;
    s->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (bind(s->fd, (struct sockaddr *)&a, sizeof a) || getsockname(s->fd, (struct sockaddr *)&a, &l)) abort();
    s->port = ntohs(a.sin_port);
    if (answer && (listen(s->fd, 16) || pthread_create(&s->t, NULL, serve, s))) abort();
}

static void srv_close(srv *s)
{
    shutdown(s->fd, SHUT_RDWR);
    if (s->answer) pthread_join(s->t, NULL);
    close(s->fd);
}

static int why(const char *base)
{
    oc_core_cfg cfg = { .base = base, .password = "pw" };
    oc_core *c = oc_init(&cfg);
    int rc = oc_connect(c), w = oc_connect_why(c);
    CHECK((rc == 0) == (w == OC_WHY_OK), "%s: rc %d goes with why %d", base, rc, w);
    oc_free(c);
    return w;
}

static void answer(const char *what, const char *http, int want)
{
    srv s; char u[64];
    srv_open(&s, http);
    snprintf(u, sizeof u, "http://127.0.0.1:%d", s.port);
    int w = why(u);
    CHECK(w == want, "%s: %d (want %d)", what, w, want);
    srv_close(&s);
}

static void address(const char *u, int want)
{
    int w = why(u);
    CHECK(w == want, "%s: %d (want %d)", u, w, want);
}

#define H(st, type, body) "HTTP/1.1 " st "\r\nContent-Type: " type "\r\nConnection: close\r\n\r\n" body

int main(void)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    unsetenv("http_proxy"); unsetenv("all_proxy"); unsetenv("ALL_PROXY");
    answer("the real thing", H("200 OK", "application/json", "{\"directory\":\"/w\"}"), OC_WHY_OK);
    answer("wrong password", H("401 Unauthorized", "application/json", "{}"), OC_WHY_PASSWORD);
    answer("server error", H("500 Oops", "text/plain", "x"), OC_WHY_SERVER);
    answer("a web page", H("200 OK", "text/html", "<html>"), OC_WHY_NOT_OPENCODE);
    answer("json without a directory", H("200 OK", "application/json", "{\"a\":1}"), OC_WHY_NOT_OPENCODE);
    answer("not found", H("404 Not Found", "text/plain", "x"), OC_WHY_NOT_OPENCODE);
    answer("not HTTP", "SSH-2.0-OpenSSH_9.9\r\n", OC_WHY_NOT_OPENCODE);

    srv shut; char u[64];
    srv_open(&shut, NULL);                  /* bound, not listening: refuses connections */
    snprintf(u, sizeof u, "http://127.0.0.1:%d", shut.port);
    address(u, OC_WHY_NO_SERVER);
    srv_close(&shut);

    address("http://http://192.168.1.10:4096", OC_WHY_ADDRESS);   /* typed after the field's http:// */
    address("http://", OC_WHY_ADDRESS);
    address("http://127.0.0.1:99999", OC_WHY_ADDRESS);
    address("htp://127.0.0.1:4096", OC_WHY_ADDRESS);
    /* a label over 63 characters never resolves, and needs no DNS server to say so */
    address("http://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.test:4096", OC_WHY_NO_HOST);

    oc_net_reply r = { .err = OC_NET_EMAYBE, .curl = CURLE_OPERATION_TIMEDOUT };
    CHECK(oc_why_of("http://h", &r) == OC_WHY_NO_SERVER, "a host that is off (time-out)");
    r.err = OC_NET_ECONNECT; r.curl = 0; snprintf(r.error, sizeof r.error, "%s", OC_NET_NO_STACK);
    CHECK(oc_why_of("http://h", &r) == OC_WHY_NO_STACK, "no TCP/IP stack");
    CHECK(oc_why_of("http://h", NULL) == OC_WHY_START, "no memory");
    curl_global_cleanup();
    return t_done("test_connect");
}
