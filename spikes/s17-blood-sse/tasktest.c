/* tasktest.c - the Blood parser in tasks like the app's network task (oc_task_start).
 *   1. TASKS tasks one after the other (a reconnect starts a new one) parse the same stream:
 *      each must give the C parser's callbacks. On AROS each also measures how deep the stack
 *      went, by painting it first, for the C parser and for the Blood one.
 *   2. two tasks at once, which Blood on AROS does not allow: the guard in glue.c must fail a
 *      stream rather than give wrong output. A failed stream starts again, as oc_net does. */
#include "oc_sse.h"
#include "oc_sys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/exec.h>
#endif
void ref_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                  void (*on_comment)(void *), void *ctx);
int  ref_sse_feed(oc_sse_parser *p, const char *buf, size_t n);
void ref_sse_free(oc_sse_parser *p);

#define TASKS 30
#define PAINT 0xA5
static char *in; static size_t in_len;

typedef struct { int blood, loops, failed, wrong; uint64_t want, h; long events, stack; } job;

static void mix(job *j, const void *b, size_t n)
{ const unsigned char *c = b; while (n--) j->h = (j->h ^ *c++) * 1099511628211u; }
static void on_event(void *x, const char *e, const char *id, const char *d, size_t n)
{ job *j = x; j->events++; mix(j, e, strlen(e) + 1); mix(j, id, strlen(id) + 1); mix(j, &n, sizeof n); mix(j, d, n); }
static void on_comment(void *x) { mix(x, ":", 1); }

/* chunk sizes a network gives: a few bytes up to 16 KB */
static int pass(job *j)
{
    oc_sse_parser p;
    unsigned s = 7; int r = 0;
    j->h = 14695981039346656037u; j->events = 0;
    (j->blood ? oc_sse_init : ref_sse_init)(&p, on_event, on_comment, j);
    for (size_t i = 0; i < in_len && !r; ) {
        s = s * 1103515245u + 12345u;
        size_t n = (s >> 16) % 8 ? 1400 : (s >> 20) % 16384 + 1;
        if (n > in_len - i) n = in_len - i;
        r = (j->blood ? oc_sse_feed : ref_sse_feed)(&p, in + i, n);
        i += n;
    }
    (j->blood ? oc_sse_free : ref_sse_free)(&p);
    return r;
}

static void run(oc_task *t, void *x)
{
    job *j = x; (void)t;
#ifdef __AROS__
    unsigned char *lo = (unsigned char *)FindTask(NULL)->tc_SPLower + 64, *me = __builtin_frame_address(0), *q;
    for (q = lo; q < me - 1024; q++) *(volatile unsigned char *)q = PAINT;
#endif
    for (int i = 0; i < j->loops; i++) {
        if (pass(j)) j->failed++;
        else if (j->h != j->want) j->wrong++;
    }
#ifdef __AROS__
    for (q = lo; q < me && *(volatile unsigned char *)q == PAINT; q++) ;
    j->stack = me - q;
#endif
}

static void add(const char *s, size_t n) { in = realloc(in, in_len + n + 1); if (!in) exit(20); memcpy(in + in_len, s, n); in_len += n; }

int main(void)
{
    char b[600];
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 0; i < 2000; i++) {
        int n = snprintf(b, sizeof b, "%sid: %d\r\nevent: message.part.updated\ndata: {\"text\":\"Gr\303\274\303\237e %d %.*s\"}\n%s\n",
                         i % 50 ? "" : ": heartbeat\n\n", i, i, i % 400,
                         "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz",
                         i % 7 ? "" : "data: second line\nretry: 1500\n");
        add(b, n);
    }
    char *big = malloc(1 << 20); if (!big) return 20;
    memset(big, 'x', 1 << 20); add("data: ", 6); add(big, 1 << 20); add("\n\n", 2); free(big);

    job ref = { 0, 1 }, m = { 0, 1 };
    pass(&ref); ref.want = m.want = ref.h;
    oc_task *t = oc_task_start("s17 C", run, &m); if (!t) return 20;
    oc_task_join(t);
    printf("C: %ld events, %lu bytes, %d wrong, stack %ld\n", m.events, (unsigned long)in_len, m.wrong + m.failed, m.stack);
    int bad = m.wrong + m.failed; long deep = 0;
    for (int i = 0; i < TASKS; i++) {
        job j = { 1, 3, 0, 0, ref.want };
        if (!(t = oc_task_start("s17 Blood", run, &j))) return 20;
        oc_task_join(t);
        bad += j.wrong + j.failed; if (j.stack > deep) deep = j.stack;
    }
    printf("Blood: %d tasks in turn, %d wrong or failed, stack %ld\n", TASKS, bad, deep);
    job a = { 1, 200, 0, 0, ref.want }, c = a;
    oc_task *ta = oc_task_start("s17 a", run, &a), *tc = oc_task_start("s17 c", run, &c);
    if (!ta || !tc) return 20;
    oc_task_join(ta); oc_task_join(tc);
    printf("Blood: two tasks at once: %d of %d streams refused, %d wrong\n", a.failed + c.failed, a.loops + c.loops, a.wrong + c.wrong);
    bad += a.wrong + c.wrong;
    if (a.failed + c.failed == 0) printf("note: the two tasks never met, so the guard was not tried\n");
    printf("%s tasktest\n", bad ? "FAIL" : "PASS");
    return bad ? 20 : 0;
}
