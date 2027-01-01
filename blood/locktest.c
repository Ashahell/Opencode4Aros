/* locktest.c - two tasks inside Blood at once, like the app: one calls oc_diff_parse (the app
 * calls the diff on its main task, app/aros/opencode.c) and one oc_sse_feed (the parser runs
 * on the network task, ocore/src/oc_net.c), each in a loop on fixed inputs for about five
 * seconds; every result is compared with the first result of its own task.
 *
 * On AROS Blood's thread-locals are ordinary globals, so two tasks must never be inside Blood
 * at the same time; ocb_lock.c serialises them. With -DOCB_TEST the lock counts how many tasks
 * are inside Blood and keeps the highest, and sleeps a moment inside now and then so that they
 * meet. PASS only if that highest count is 1, both tasks did at least MIN_CALLS calls and no
 * result differs.
 *
 * With -DOCB_NO_LOCK the lock is gone: on Linux the thread-locals are per thread, so the
 * results stay right and the test cannot show the damage there - but the count reaches 2, and
 * the test must then FAIL, which proves it can see two tasks inside Blood. */
#include "oc_diff.h"
#include "oc_sse.h"
#include "oc_sys.h"
#include "ocb_lock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SECS      5
#define MIN_CALLS 1000

static uint64_t mix(uint64_t h, const void *b, size_t n)
{
    const unsigned char *c = b;
    while (n--) h = (h ^ *c++) * 1099511628211u;
    return h;
}

typedef struct { int calls, wrong, failed; uint64_t want; } job;

/* ---- the diff task: oc_diff_parse over one fixed patch ---- */
static char *patch;

static uint64_t diff_hash(const oc_diff *d)
{
    uint64_t h = mix(14695981039346656037u, &d->n, sizeof d->n);
    h = mix(h, &d->np, sizeof d->np);
    h = mix(h, &d->adds, sizeof d->adds);
    h = mix(h, &d->dels, sizeof d->dels);
    for (int i = 0; i < d->n; i++) {
        h = mix(h, &d->lines[i].kind, 1);
        h = mix(h, &d->lines[i].old_no, sizeof d->lines[i].old_no);
        h = mix(h, &d->lines[i].new_no, sizeof d->lines[i].new_no);
        h = mix(h, &d->lines[i].len, sizeof d->lines[i].len);
        h = mix(h, d->lines[i].text, (size_t)d->lines[i].len);
    }
    for (int i = 0; i < d->np; i++)
        h = mix(h, &d->pairs[i], sizeof d->pairs[i]);
    return h;
}

static void diff_run(oc_task *t, void *x)
{
    job *j = x;
    int64_t t0 = oc_now_ms();
    (void)t;
    for (;;) {
        oc_diff *d = oc_diff_parse(patch);
        if (!d) { j->failed++; break; }
        uint64_t h = diff_hash(d);
        if (j->calls == 0) j->want = h;
        else if (h != j->want) j->wrong++;
        j->calls++;
        oc_diff_free(d);
        if (oc_now_ms() - t0 >= (int64_t)SECS * 1000) break;
    }
}

/* ---- the parser task: oc_sse_feed over one fixed stream ---- */
static char *stream;
static size_t stream_len;

typedef struct { uint64_t h; long events, comments; } sink;

static void on_event(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    sink *s = ctx;
    s->events++;
    s->h = mix(s->h, event, strlen(event) + 1);
    s->h = mix(s->h, id, strlen(id) + 1);
    s->h = mix(s->h, data, len);
}
static void on_comment(void *ctx) { ((sink *)ctx)->comments++; }

static void sse_run(oc_task *t, void *x)
{
    job *j = x;
    int64_t t0 = oc_now_ms();
    (void)t;
    for (;;) {
        oc_sse_parser p;
        sink k = { 14695981039346656037u, 0, 0 };
        unsigned s = 7;                       /* the same chunks in every round */
        int rc = 0;
        oc_sse_init(&p, on_event, on_comment, &k);
        for (size_t i = 0; i < stream_len && !rc; ) {
            s = s * 1103515245u + 12345u;
            size_t n = (s >> 16) % 8 ? 512 : (s >> 20) % 4096 + 1;
            if (n > stream_len - i) n = stream_len - i;
            rc = oc_sse_feed(&p, stream + i, n);
            i += n;
        }
        oc_sse_free(&p);
        uint64_t h = mix(k.h, &k.events, sizeof k.events);
        h = mix(h, &k.comments, sizeof k.comments);
        if (rc) j->failed++;
        else if (j->calls == 0) j->want = h;
        else if (h != j->want) j->wrong++;
        j->calls++;
        if (oc_now_ms() - t0 >= (int64_t)SECS * 1000) break;
    }
}

static void add(char **b, size_t *len, const char *s)
{
    size_t n = strlen(s);
    *b = realloc(*b, *len + n + 1);
    if (!*b) exit(20);
    memcpy(*b + *len, s, n);
    *len += n;
    (*b)[*len] = 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    static const char *lines[] = {
        "Index: src/a.c\n",
        "===================================================================\n",
        "--- src/a.c\t\n",
        "+++ src/a.c\t\n",
        "@@ -1,4 +1,5 @@\n",
        " #include <stdio.h>\n",
        "-int main()\n",
        "-{\n",
        "+int main(void)\n",
        "+{\n",
        "+    puts(\"hi\");\n",
        " }\n",
        "@@ -10,2 +11,1 @@\n",
        " x\n",
        "-y\n",
        "\\ No newline at end of file\n"
    };
    size_t plen = 0;
    for (size_t i = 0; i < sizeof lines / sizeof *lines; i++) add(&patch, &plen, lines[i]);

    size_t slen = 0;
    add(&stream, &slen, ": heartbeat\n\n");
    for (int i = 0; i < 200; i++) {
        char b[600];
        snprintf(b, sizeof b,
                 "%sid: %d\r\nevent: message.part.updated\ndata: {\"text\":\"reply %d %.*s\"}\n%s\n",
                 i % 50 ? "" : ": heartbeat\n\n", i, i, i % 400,
                 "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz",
                 i % 7 ? "" : "data: second line\nretry: 1500\n");
        add(&stream, &slen, b);
    }
    stream_len = slen;

    job a = { 0 }, b = { 0 };
    oc_task *ta = oc_task_start("locktest-diff", diff_run, &a);
    oc_task *tb = oc_task_start("locktest-sse", sse_run, &b);
    if (!ta || !tb) return 20;
    oc_task_join(ta);
    oc_task_join(tb);
#ifdef OCB_TEST
    int maxin = ocb_max_inside();
    printf("locktest: diff %d calls (%d wrong, %d failed), sse %d calls (%d wrong, %d failed), highest inside %d\n",
           a.calls, a.wrong, a.failed, b.calls, b.wrong, b.failed, maxin);
    int bad = maxin != 1 || a.calls < MIN_CALLS || b.calls < MIN_CALLS ||
              a.wrong || b.wrong || a.failed || b.failed;
#else
    printf("locktest: diff %d calls (%d wrong, %d failed), sse %d calls (%d wrong, %d failed)\n",
           a.calls, a.wrong, a.failed, b.calls, b.wrong, b.failed);
    int bad = a.calls < MIN_CALLS || b.calls < MIN_CALLS ||
              a.wrong || b.wrong || a.failed || b.failed;
#endif
    printf("%s locktest\n", bad ? "FAIL" : "PASS");
    return bad ? 20 : 0;
}
