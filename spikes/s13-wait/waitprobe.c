/* waitprobe.c - one GET plus the /api/event stream on one curl multi, driven three ways:
 *   mode 0: curl_multi_poll(100 ms)
 *   mode 1: curl_multi_fdset + WaitSelect(sigmask NULL)
 *   mode 2: curl_multi_fdset + WaitSelect(sigmask = an AllocSignal()'d bit)
 * For 6 s each; prints when the GET finished and how many stream bytes arrived.
 *   waitprobe BASE PASSWORD */
#include "oc_sys.h"
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>
#include <sys/socket.h>

static int rcvbuf;
static int sockopt(void *u, curl_socket_t fd, curlsocktype t)
{
    if (rcvbuf) { int v = rcvbuf; setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, sizeof v); }
    return CURL_SOCKOPT_OK;
}

static size_t sink(char *d, size_t s, size_t m, void *u) { *(size_t *)u += s * m; return s * m; }

static void run(int mode, const char *base, const char *pw)
{
    CURLM *mu = curl_multi_init();
    size_t gbytes = 0, sbytes = 0;
    char url[256];
    CURL *g = curl_easy_init(), *s = curl_easy_init();
    snprintf(url, sizeof url, "%s/api/location", base);
    curl_easy_setopt(g, CURLOPT_URL, url);
    snprintf(url, sizeof url, "%s/api/event", base);
    curl_easy_setopt(s, CURLOPT_URL, url);
    CURL *both[2] = { g, s };
    size_t *cnt[2] = { &gbytes, &sbytes };
    for (int i = 0; i < 2; i++) {
        curl_easy_setopt(both[i], CURLOPT_USERNAME, "opencode");
        curl_easy_setopt(both[i], CURLOPT_PASSWORD, pw);
        curl_easy_setopt(both[i], CURLOPT_WRITEFUNCTION, sink);
        curl_easy_setopt(both[i], CURLOPT_WRITEDATA, cnt[i]);
        curl_easy_setopt(both[i], CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(both[i], CURLOPT_SOCKOPTFUNCTION, sockopt);
        curl_multi_add_handle(mu, both[i]);
    }
    BYTE sig = mode == 2 ? AllocSignal(-1) : -1;
    int64_t t0 = oc_now_ms(), gdone = -1;
    int waits = 0, wakes = 0;
    while (oc_now_ms() - t0 < 6000) {
        int still; curl_multi_perform(mu, &still);
        CURLMsg *m; int left;
        while ((m = curl_multi_info_read(mu, &left))) if (m->easy_handle == g && gdone < 0) gdone = oc_now_ms() - t0;
        long to = -1; curl_multi_timeout(mu, &to);
        if (to < 0 || to > 100) to = 100;
        waits++;
        if (mode == 0) { int n = 0; curl_multi_poll(mu, NULL, 0, (int)to, &n); if (n) wakes++; }
        else {
            fd_set r, w, e; int mx = -1;
            FD_ZERO(&r); FD_ZERO(&w); FD_ZERO(&e);
            curl_multi_fdset(mu, &r, &w, &e, &mx);
            struct timeval tv = { 0, to * 1000 };
            ULONG sigs = sig >= 0 ? 1UL << sig : 0;
            int n = WaitSelect(mx + 1, &r, &w, &e, &tv, mode == 2 ? &sigs : NULL);
            if (n > 0) wakes++;
        }
    }
    printf("rcvbuf %d mode %d: GET done at %lld ms (%zu bytes), stream %zu bytes, %d waits, %d socket wakes\n",
           rcvbuf, mode, (long long)gdone, gbytes, sbytes, waits, wakes);
    if (sig >= 0) FreeSignal(sig);
    for (int i = 0; i < 2; i++) { curl_multi_remove_handle(mu, both[i]); curl_easy_cleanup(both[i]); }
    curl_multi_cleanup(mu);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    int bufs[3] = { 0, 65535, 32768 };
    for (int b = 0; b < 3; b++) { rcvbuf = bufs[b]; run(0, argv[1], argv[2]); }
    curl_global_cleanup();
    return 0;
}
