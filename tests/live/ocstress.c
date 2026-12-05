/* ocstress.c - many requests at once through the TCP/IP stack (Phase 7, AROSTCP stress).
 *   ocstress BASE PASSWORD ROUNDS [NETS [PER]]
 * NETS network tasks (oc_net, each its own task, curl multi handle and bsdsocket base) send
 * PER requests each at once, ROUNDS times: the session list (up to 200 sessions, the largest
 * reply), /api/location, and a session that does not exist (404). Every reply must be the
 * right status with a body; each round must finish within 60 s. Prints the round times and,
 * on AROS, AvailMem before and after. PASS when no request failed. */
#include "oc_net.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/exec.h>
#include <proto/dos.h>
static long avail(void) { return (long)AvailMem(MEMF_ANY); }
static void nap(void) { Delay(1); }
#else
#include <unistd.h>
static long avail(void) { return 0; }
static void nap(void) { usleep(5000); }
#endif

#define MAXNETS 16

static const char *PATHS[] = { "/api/session?limit=200", "/api/location", "/api/session/ses_ocstress_none" };
static const long WANT[] = { 200, 200, 404 };

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: ocstress BASE PASSWORD ROUNDS [NETS [PER]]\n"); return 2; }
    int rounds = atoi(argv[3]);
    int nets = argc > 4 ? atoi(argv[4]) : 4, per = argc > 5 ? atoi(argv[5]) : 16;
    if (nets < 1) nets = 1;
    if (nets > MAXNETS) nets = MAXNETS;
    if (per < 1) per = 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    printf("ocstress %s: %d rounds of %d tasks x %d requests\n", argv[1], rounds, nets, per);
    oc_net *n[MAXNETS];
    for (int i = 0; i < nets; i++) {
        oc_net_cfg c = { .base = argv[1], .password = argv[2], .request_timeout_ms = 60000 };
        n[i] = oc_net_new(&c);
        if (!n[i] || oc_net_start(n[i])) { printf("FAIL ocstress: network task %d\n", i); return 1; }
    }
    long mem0 = avail();
    long total = 0, bad = 0, bytes = 0;
    double tmin = 1e9, tmax = 0, tsum = 0;
    for (int r = 0; r < rounds; r++) {
        int64_t t0 = oc_now_ms();
        for (int i = 0; i < nets; i++)
            for (int k = 0; k < per; k++)
                oc_net_send(n[i], "GET", PATHS[k % 3], NULL, NULL, 0, (void *)(intptr_t)(k % 3 + 1));
        int left = nets * per;
        while (left > 0 && oc_now_ms() - t0 < 60000) {
            for (int i = 0; i < nets; i++) {
                oc_net_reply *rp;
                while ((rp = oc_net_take(n[i]))) {
                    int kind = (int)(intptr_t)rp->tag - 1;
                    left--; total++;
                    if (kind < 0 || kind > 2 || rp->err || rp->status != WANT[kind] || !rp->len) {
                        if (bad++ < 10) printf("  round %d task %d %s: err=%d status=%ld %s\n", r, i,
                                               kind >= 0 && kind <= 2 ? PATHS[kind] : "?", rp->err, rp->status, rp->error);
                    }
                    bytes += (long)rp->len;
                    oc_net_reply_free(rp);
                }
            }
            nap();
        }
        if (left > 0) { printf("  round %d: %d replies missing after 60 s\n", r, left); bad += left; total += left; }
        double ms = (double)(oc_now_ms() - t0);
        if (ms < tmin) tmin = ms;
        if (ms > tmax) tmax = ms;
        tsum += ms;
        if ((r + 1) % 10 == 0 || r + 1 == rounds)
            printf("  round %d: %ld requests, %ld bad, last %.0f ms, avail %ld\n", r + 1, total, bad, ms, avail());
    }
    long mem1 = avail();
    for (int i = 0; i < nets; i++) oc_net_free(n[i]);
    curl_global_cleanup();
    long mem2 = avail();
    printf("  %ld requests, %ld bad, %ld bytes; round min %.0f avg %.0f max %.0f ms\n", total, bad, bytes, tmin,
           rounds ? tsum / rounds : 0, tmax);
#ifdef __AROS__
    printf("  avail start=%ld end-live=%ld after-free=%ld live-delta=%ld\n", mem0, mem1, mem2, mem1 - mem0);
#else
    (void)mem0; (void)mem1; (void)mem2;
#endif
    int ok = rounds > 0 && bad == 0 && total == (long)rounds * nets * per;
    printf("%s ocstress: %ld requests, %ld bad\n", ok ? "PASS" : "FAIL", total, bad);
    return ok ? 0 : 1;
}
