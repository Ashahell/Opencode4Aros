/* oclink.c - S0.6 live half: dial a running `opencode serve` as a machine worker.
 *   oclink BASE JOIN|@FILE|- IDFILE [SECONDS]
 * BASE http://host:port. JOIN is an ocjoin_ string from experimental.machine.add, or
 * "-" to reconnect with the identity already paired (zeros in place of the secret).
 * IDFILE holds the worker's Ed25519 seed (created if missing).
 * Runs the opencode-link-v1 handshake over curl's WebSocket, reads the welcome,
 * sends a protocol-3 hello, then logs every message the home sends for SECONDS. */
#include "oc_noise.h"
#include <curl/curl.h>
#include <jansson.h>
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __AROS__
void oc_aros_tls_task_exit(void);
/* select() on curl's sockets must go through curl's per-task bsdsocket base */
int Curl_aros_select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
#define select Curl_aros_select
#include <proto/exec.h>
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>
#include <sys/ioctl.h>
static long pending(curl_socket_t s) { long n = -1; IoctlSocket(s, FIONREAD, (char *)&n); return n; }
#else
#include <sys/ioctl.h>
static long pending(curl_socket_t s) { int n = -1; ioctl(s, FIONREAD, &n); return n; }
#endif

static CURL *ws;

static long b64url_dec(const char *in, uint8_t *out, size_t cap)
{
    size_t n = strlen(in), m = (n + 3) / 4 * 4;
    char *t = malloc(m + 1);
    for (size_t i = 0; i < m; i++)
        t[i] = i < n ? (in[i] == '-' ? '+' : in[i] == '_' ? '/' : in[i]) : '=';
    t[m] = 0;
    if (m / 4 * 3 > cap) { free(t); return -1; }
    int r = EVP_DecodeBlock(out, (const unsigned char *)t, (int)m);
    free(t);
    if (r < 0) return -1;
    return r - (n % 4 == 2 ? 2 : n % 4 == 3 ? 1 : 0);
}

static int send_bin(const uint8_t *b, size_t n)
{
    size_t off = 0;
    while (off < n) {
        size_t sent = 0;
        CURLcode rc = curl_ws_send(ws, b + off, n - off, &sent, 0, off ? 0 : CURLWS_BINARY);
        if (rc == CURLE_AGAIN) { if (getenv("OCLINK_DEBUG")) printf("  send AGAIN at %zu\n", off); continue; }
        if (rc) { printf("ws send rc=%d\n", rc); return -1; }
        if (getenv("OCLINK_DEBUG")) printf("  sent %zu/%zu\n", sent, n - off);
        off += sent;
    }
    return 0;
}

/* One whole WebSocket message; -1 on error, -2 on timeout, -3 on close.
 * Read first, wait only on EAGAIN: curl may already hold buffered frames that a
 * select() on the socket would not report. */
static int readable(int ms)
{
    curl_socket_t s;
    if (curl_easy_getinfo(ws, CURLINFO_ACTIVESOCKET, &s) || s == CURL_SOCKET_BAD) return -1;
    fd_set r; FD_ZERO(&r); FD_SET(s, &r);
    struct timeval tv; tv.tv_sec = ms / 1000; tv.tv_usec = (ms % 1000) * 1000;
    return select((int)s + 1, &r, NULL, NULL, &tv);
}

static long recv_msg(uint8_t *buf, size_t cap, int seconds)
{
    time_t end = time(NULL) + seconds;
    size_t have = 0;
    for (;;) {
        size_t got = 0;
        const struct curl_ws_frame *m = NULL;
        CURLcode rc = curl_ws_recv(ws, buf + have, cap - have, &got, &m);
        if (rc == CURLE_AGAIN) {
            if (getenv("OCLINK_DEBUG")) {
                curl_socket_t sk; curl_easy_getinfo(ws, CURLINFO_ACTIVESOCKET, &sk);
                printf("  AGAIN: have=%zu fionread=%ld sel=%d\n", have, pending(sk), readable(0));
            }
            if (time(NULL) >= end) return -2;
            if (readable(200) < 0) return -1;
            continue;
        }
        if (getenv("OCLINK_DEBUG")) printf("  recv rc=%d got=%zu flags=%x left=%ld\n", rc, got, m ? m->flags : 0, m ? (long)m->bytesleft : -1L);
        if (rc) return -1;
        if (m->flags & CURLWS_CLOSE) return -3;
        if (m->flags & (CURLWS_PING | CURLWS_PONG)) continue;
        have += got;
        if (m->bytesleft == 0 && !(m->flags & CURLWS_CONT)) return (long)have;
        if (have >= cap) return -1;
    }
}

/* AROSTCP's default receive buffer is small enough that its window closes after
 * one handshake message (seen as slirp trickling 3-byte persist probes). */
static int sockopt_cb(void *u, curl_socket_t s, curlsocktype t)
{
    (void)u; (void)t;
    int sz = getenv("OCLINK_RCVBUF") ? atoi(getenv("OCLINK_RCVBUF")) : 65536;
    if (sz > 0) {
        int before = 0; socklen_t l = sizeof before;
        getsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&before, &l);
        setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&sz, sizeof sz);
        if (getenv("OCLINK_DEBUG")) printf("  SO_RCVBUF %d -> %d\n", before, sz);
    }
    return CURL_SOCKOPT_OK;
}

static int load_id(const char *path, oc_ident *id)
{
    uint8_t seed[32];
    FILE *f = fopen(path, "rb");
    if (f) {
        int ok = fread(seed, 1, 32, f) == 32;
        fclose(f);
        return ok ? oc_ident_from_seed(id, seed) : -1;
    }
    if (oc_ident_generate(id)) return -1;
    f = fopen(path, "wb");
    if (!f) return -1;
    fwrite(id->seed, 1, 32, f);
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    static uint8_t buf[OC_NOISE_MAX + 16], pt[OC_NOISE_MAX];
    uint8_t home[32], secret[32], m1[32], m3[193];
    oc_ident id;
    oc_link L;
    int have_secret = 0, secs = argc > 4 ? atoi(argv[4]) : 10, rcv = 0;
    if (argc < 4) { fprintf(stderr, "usage: oclink BASE JOIN|- IDFILE [SECONDS]\n"); return 2; }
    setvbuf(stdout, NULL, _IONBF, 0);
    if (load_id(argv[3], &id)) { printf("FAIL identity\n"); return 1; }

    /* the pinned home key: from the join string, or from IDFILE.home on reconnect */
    char hpath[512];
    snprintf(hpath, sizeof hpath, "%s.home", argv[3]);
    static char joinbuf[4200];
    if (argv[2][0] == '@') {                 /* @FILE: the join string, read from a file */
        FILE *jf = fopen(argv[2] + 1, "r");
        if (!jf || !fgets(joinbuf, sizeof joinbuf, jf)) { printf("FAIL read %s\n", argv[2] + 1); return 1; }
        fclose(jf);
        joinbuf[strcspn(joinbuf, "\r\n")] = 0;
        argv[2] = joinbuf;
    }
    if (strcmp(argv[2], "-")) {
        uint8_t raw[4096];
        if (strncmp(argv[2], "ocjoin_", 7)) { printf("FAIL join prefix\n"); return 1; }
        long n = b64url_dec(argv[2] + 7, raw, sizeof raw - 1);
        if (n < 0) { printf("FAIL join base64\n"); return 1; }
        raw[n] = 0;
        json_error_t e;
        json_t *j = json_loads((const char *)raw, 0, &e);
        if (!j || json_integer_value(json_object_get(j, "v")) != 1 ||
            b64url_dec(json_string_value(json_object_get(j, "home")), home, 33) != 32 ||
            b64url_dec(json_string_value(json_object_get(j, "secret")), secret, 33) != 32) {
            printf("FAIL join decode\n"); return 1;
        }
        json_decref(j);
        have_secret = 1;
        FILE *f = fopen(hpath, "wb"); if (f) { fwrite(home, 1, 32, f); fclose(f); }
    } else {
        FILE *f = fopen(hpath, "rb");
        if (!f || fread(home, 1, 32, f) != 32) { printf("FAIL no pinned home key\n"); return 1; }
        fclose(f);
    }

    char url[512];
    const char *b = argv[1];
    snprintf(url, sizeof url, "ws%s/api/experimental/machine/link", strncmp(b, "https", 5) ? b + 4 : b + 5);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    ws = curl_easy_init();
    curl_easy_setopt(ws, CURLOPT_URL, url);
    curl_easy_setopt(ws, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(ws, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
    CURLcode rc = curl_easy_perform(ws);
    if (rc) { printf("FAIL ws connect rc=%d (%s)\n", rc, curl_easy_strerror(rc)); return 1; }
    printf("ws: connected %s\n", url);

    if (oc_link_dial_init(&L, &id, home, have_secret ? secret : NULL, NULL, NULL) ||
        oc_link_msg1(&L, m1) != 32 || send_bin(m1, 32)) { printf("FAIL message 1\n"); return 1; }
    long n = recv_msg(buf, sizeof buf, 10);
    if (n != OC_LINK_M2) { printf("FAIL message 2 (len %ld)\n", n); return 1; }
    if (oc_link_msg3(&L, buf, (size_t)n, m3) != OC_LINK_M3) { printf("FAIL home proof\n"); return 1; }
    if (send_bin(m3, sizeof m3)) return 1;
    n = recv_msg(buf, sizeof buf, 10);
    if (n < 0 || oc_link_welcome(&L, buf, (size_t)n)) { printf("FAIL welcome (%ld)\n", n); return 1; }
    printf("link: welcomed as \"%s\" (%s)\n", L.machine, have_secret ? "join" : "reconnect");

    char hello[256];
    snprintf(hello, sizeof hello,
             "{\"type\":\"hello\",\"protocol\":3,\"os\":\"aros\",\"arch\":\"x86_64\",\"home\":\"/home\","
             "\"instance\":\"oclink-%ld\",\"processes\":[]}", (long)time(NULL));
    n = oc_link_seal(&L, 0, (const uint8_t *)hello, strlen(hello), buf, sizeof buf);
    if (n < 0 || send_bin(buf, (size_t)n)) { printf("FAIL hello\n"); return 1; }
    printf("link: hello sent\n");

    time_t end = time(NULL) + secs;
    while (time(NULL) < end) {
        n = recv_msg(buf, sizeof buf, (int)(end - time(NULL)) + 1);
        if (n == -2) break;
        if (n < 0) { printf("FAIL link closed by home (%ld) after %d messages\n", n, rcv); return 1; }
        int more;
        long p = oc_link_open(&L, buf, (size_t)n, &more, pt, sizeof pt - 1);
        if (p < 0) { printf("FAIL frame decrypt\n"); return 1; }
        pt[p] = 0;
        rcv++;
        printf("home -> %.*s%s\n", (int)(p > 160 ? 160 : p), (char *)pt, p > 160 ? "..." : "");
    }
    printf("PASS link: handshake, welcome, hello; link held %ds, %d message(s) from home\n", secs, rcv);
    curl_easy_cleanup(ws);
    curl_global_cleanup();
#ifdef __AROS__
    oc_aros_tls_task_exit();
#endif
    return 0;
}
