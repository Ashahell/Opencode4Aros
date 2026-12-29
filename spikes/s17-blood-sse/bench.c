/* bench.c - time the C parser (ref_sse_*) and the Blood twin behind glue.c (spike s17) on
 * the same streams in one program, results checked equal.
 *
 * Streams: many small events (about 200 bytes of JSON), 4 KB events, and 1 MB events; each
 * fed in chunks of 1, 1400 and 16384 bytes. Each measurement repeats a mode until at least
 * 100 ms elapsed; 5 measurements per mode; within a measurement the two modes take turns
 * going first. Prints the median and the minimum in MB/s and the speed ratio Blood/C (below
 * 1 means the Blood twin is slower). Before timing, every case is fed once to both and the
 * full callback list and the final state are compared.
 *
 * gettimeofday: the same source builds for AROS. Compile C with -O2. */
#include "oc_sse.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

void ref_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                  void (*on_comment)(void *), void *ctx);
int  ref_sse_feed(oc_sse_parser *p, const char *buf, size_t n);
void ref_sse_reset(oc_sse_parser *p);
void ref_sse_free(oc_sse_parser *p);

#define MEASURES 5
#define MIN_MS   100.0

/* the three stream shapes: small JSON events, 4 KB events, 1 MB events */
#define SHAPES   3
#define CHUNKS   3
static const size_t CHUNK_SIZE[CHUNKS] = { 1, 1400, 16384 };
static const char *SHAPE_NAME[SHAPES] = { "small", "4k", "1M" };
/* events per stream, and the data bytes per event */
static const int EVENTS[SHAPES] = { 512, 256, 2 };
static const size_t DATALEN[SHAPES] = { 192, 4096, 1048576 };

static double now_s(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + 1e-6 * (double)tv.tv_usec;
}

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* --------------------------------------------------------------- equality recorder */

typedef struct {
    int is_event;
    char event[64];
    char id[128];
    uint32_t doff, dlen;
} cap_cb;

typedef struct {
    cap_cb *cb; size_t n, cap;
    uint8_t *bytes; size_t blen, bcap;
} recorder;

static void rec_init(recorder *r) { memset(r, 0, sizeof *r); }
static void rec_free(recorder *r) { free(r->cb); free(r->bytes); }

static void on_ev_rec(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    recorder *r = ctx;
    if (r->n == r->cap) { r->cap = r->cap ? r->cap * 2 : 32; r->cb = realloc(r->cb, r->cap * sizeof *r->cb); }
    cap_cb *c = &r->cb[r->n++];
    c->is_event = 1;
    snprintf(c->event, sizeof c->event, "%s", event);
    snprintf(c->id, sizeof c->id, "%s", id);
    if (r->blen + len > r->bcap) {
        while (r->blen + len > r->bcap) r->bcap = r->bcap ? r->bcap * 2 : 256;
        r->bytes = realloc(r->bytes, r->bcap);
    }
    if (len) memcpy(r->bytes + r->blen, data, len);
    c->doff = (uint32_t)r->blen; c->dlen = (uint32_t)len; r->blen += len;
}
static void on_cm_rec(void *ctx)
{
    recorder *r = ctx;
    if (r->n == r->cap) { r->cap = r->cap ? r->cap * 2 : 32; r->cb = realloc(r->cb, r->cap * sizeof *r->cb); }
    r->cb[r->n++].is_event = 0;
}

static int cmp_rec(const recorder *a, const recorder *b, const char **what)
{
    if (a->n != b->n) { *what = "callback count"; return 0; }
    for (size_t i = 0; i < a->n; i++) {
        if (a->cb[i].is_event != b->cb[i].is_event) { *what = "callback kind"; return 0; }
        if (!a->cb[i].is_event) continue;
        if (strcmp(a->cb[i].event, b->cb[i].event)) { *what = "callback event name"; return 0; }
        if (strcmp(a->cb[i].id, b->cb[i].id)) { *what = "callback id"; return 0; }
        if (a->cb[i].dlen != b->cb[i].dlen) { *what = "callback data length"; return 0; }
        if (a->cb[i].dlen && memcmp(a->bytes + a->cb[i].doff, b->bytes + b->cb[i].doff, a->cb[i].dlen)) {
            *what = "callback data bytes"; return 0;
        }
    }
    return 1;
}

static int cmp_parsers(const oc_sse_parser *a, const oc_sse_parser *b, const char **what)
{
    if (a->line_len != b->line_len) { *what = "line_len"; return 0; }
    if (a->data_len != b->data_len) { *what = "data_len"; return 0; }
    if (a->has_data != b->has_data) { *what = "has_data"; return 0; }
    if (a->cr != b->cr) { *what = "cr"; return 0; }
    if (a->failed != b->failed) { *what = "failed"; return 0; }
    if (a->retry_ms != b->retry_ms) { *what = "retry_ms"; return 0; }
    if (memcmp(a->event, b->event, sizeof a->event)) { *what = "event bytes"; return 0; }
    if (memcmp(a->id, b->id, sizeof a->id)) { *what = "id bytes"; return 0; }
    if (a->line_len && memcmp(a->line, b->line, a->line_len)) { *what = "line bytes"; return 0; }
    if (a->data_len && memcmp(a->data, b->data, a->data_len)) { *what = "data bytes"; return 0; }
    return 1;
}

/* --------------------------------------------------------------- timing sink */

typedef struct { long events, comments, dsum; } tsink;
static void on_ev_ts(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    (void)event; (void)id; (void)data;
    tsink *t = ctx;
    t->events++;
    t->dsum += (long)len;
}
static void on_cm_ts(void *ctx) { ((tsink *)ctx)->comments++; }

/* --------------------------------------------------------------- streams */

/* shape 0: "data: <about 192 bytes of JSON>\n\n" per event; 1 and 2: one data line of
 * DATALEN[shape] bytes. The bytes are a fixed pattern, so the stream is reproducible. */
static char *gen_stream(int shape, size_t *out_len)
{
    size_t per = DATALEN[shape] + 6 + 2;          /* "data: " + payload + "\n\n" */
    size_t total = per * (size_t)EVENTS[shape] + 16;
    char *b = malloc(total);
    if (!b) { printf("bench: out of memory\n"); exit(2); }
    size_t p = 0;
    for (int e = 0; e < EVENTS[shape]; e++) {
        memcpy(b + p, "data: ", 6); p += 6;
        size_t dl = DATALEN[shape];
        for (size_t j = 0; j < dl; j++) {
            if (shape == 0) {
                /* JSON-ish, varying with the event so the events are not identical */
                static const char *tpl = "{\"type\":\"session.text.delta\",\"data\":{\"sessionID\":\"s\",\"assistantMessageID\":\"m\",\"ordinal\":0,\"delta\":\"";
                size_t tl = strlen(tpl);
                if (j < tl) b[p + j] = tpl[j];
                else b[p + j] = (char)('a' + ((e + j) % 26));
            } else {
                b[p + j] = (char)('A' + ((e * 7 + j) % 26));
            }
        }
        p += dl;
        b[p++] = '\n'; b[p++] = '\n';
    }
    *out_len = p;
    return b;
}

/* --------------------------------------------------------------- equality per case */

static int equality_case(const char *stream, size_t len, size_t chunk, const char *tag)
{
    oc_sse_parser a, b;
    recorder ra, rb;
    rec_init(&ra); rec_init(&rb);
    ref_sse_init(&a, on_ev_rec, on_cm_rec, &ra);
    oc_sse_init(&b, on_ev_rec, on_cm_rec, &rb);
    size_t i = 0;
    int bad = 0;
    const char *w = NULL;
    while (i < len && !bad) {
        size_t k = chunk < len - i ? chunk : len - i;
        int rca = ref_sse_feed(&a, stream + i, k);
        int rcb = oc_sse_feed(&b, stream + i, k);
        i += k;
        if (rca != rcb) { printf("bench: FAIL equality (%s): return differs\n", tag); bad = 1; }
        else if (!cmp_parsers(&a, &b, &w)) { printf("bench: FAIL equality (%s): %s\n", tag, w); bad = 1; }
        else if (!cmp_rec(&ra, &rb, &w)) { printf("bench: FAIL equality (%s): %s\n", tag, w); bad = 1; }
    }
    ref_sse_free(&a); oc_sse_free(&b);
    rec_free(&ra); rec_free(&rb);
    return bad;
}

/* --------------------------------------------------------------- timing */

/* Feed the whole stream in chunks, once; returns the sink totals. */
static void feed_once(int use_glue, const char *stream, size_t len, size_t chunk, tsink *t)
{
    oc_sse_parser p;
    if (use_glue) oc_sse_init(&p, on_ev_ts, on_cm_ts, t);
    else ref_sse_init(&p, on_ev_ts, on_cm_ts, t);
    for (size_t i = 0; i < len; ) {
        size_t k = chunk < len - i ? chunk : len - i;
        if (use_glue) oc_sse_feed(&p, stream + i, k);
        else ref_sse_feed(&p, stream + i, k);
        i += k;
    }
    if (use_glue) oc_sse_free(&p);
    else ref_sse_free(&p);
}

/* One measurement: run a mode until at least MIN_MS elapsed; MB/s out. */
static double measure(int use_glue, const char *stream, size_t len, size_t chunk)
{
    tsink t = { 0, 0, 0 };
    double t0 = now_s();
    long reps = 0;
    double elapsed;
    do {
        feed_once(use_glue, stream, len, chunk, &t);
        reps++;
        elapsed = now_s() - t0;
    } while (elapsed * 1000.0 < MIN_MS);
    return (double)reps * (double)len / elapsed / 1e6;   /* MB/s */
}

int main(void)
{
    printf("bench: %d measurements per mode, each at least %.0f ms; build -O2\n", MEASURES, MIN_MS);
    printf("blood/C is the time ratio (blood time / C time): above 1 means the Blood twin is slower\n");
    printf("%-6s %-6s | %10s %10s %10s %10s | %8s\n",
           "shape", "chunk", "C med", "C min", "Bl med", "Bl min", "blood/C");
    int fail = 0;
    for (int si = 0; si < SHAPES; si++) {
        size_t len;
        char *stream = gen_stream(si, &len);
        for (int ci = 0; ci < CHUNKS; ci++) {
            size_t chunk = CHUNK_SIZE[ci];
            char tag[64];
            snprintf(tag, sizeof tag, "%s chunk %zu", SHAPE_NAME[si], chunk);
            if (equality_case(stream, len, chunk, tag)) fail = 1;
            double c[MEASURES], g[MEASURES];
            for (int m = 0; m < MEASURES; m++) {
                /* the two modes take turns going first */
                if (m % 2 == 0) { c[m] = measure(0, stream, len, chunk); g[m] = measure(1, stream, len, chunk); }
                else { g[m] = measure(1, stream, len, chunk); c[m] = measure(0, stream, len, chunk); }
            }
            qsort(c, MEASURES, sizeof c[0], cmp_d);
            qsort(g, MEASURES, sizeof g[0], cmp_d);
            double cmed = c[MEASURES / 2], gmed = g[MEASURES / 2];
            printf("%-6s %-6zu | %10.2f %10.2f %10.2f %10.2f | %8.3f\n",
                   SHAPE_NAME[si], chunk, cmed, c[0], gmed, g[0],
                   gmed > 0 ? cmed / gmed : 0.0);   /* time ratio blood/C: >1 means slower */
        }
        free(stream);
    }
    printf("bench: %s\n", fail ? "FAIL (results differ)" : "ok (results equal everywhere)");
    return fail;
}