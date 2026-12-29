/* difftest.c - compare the parser of ocore/src/oc_sse.c (compiled as ref_sse_*) with the
 * Blood twin behind glue.c (spike s17). After EVERY feed both are compared on: the return
 * value; the full ordered list of callbacks (event name, id, data bytes, length, comments);
 * and the state - line_len, data_len, has_data, cr, failed, retry_ms, event, id and the
 * bytes held in line and data.
 *
 * Inputs: every file of tests/fuzz/corpus/sse and tests/fuzz/seed/sse, the streams of
 * tests/unit/test_sse.c, 100000 generated streams from a fixed seed (valid and damaged),
 * and the limit tests (event sizes around OC_SSE_MAX_EVENT as one line and as many data:
 * lines, an over-long line without a line end, event and id sizes around their buffers).
 * Chunk sizes: whole, 1, 2, 3, 7, random; short streams also through every split point;
 * a reset in the middle; and feeding again after a failure, then after a reset.
 *
 * usage: difftest [corpus-dir]   (default tests/fuzz/corpus/sse) */
#include "oc_sse.h"
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the C reference parser, under ref_sse_* names; the object also gives the queue and policy */
void ref_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                  void (*on_comment)(void *), void *ctx);
int  ref_sse_feed(oc_sse_parser *p, const char *buf, size_t n);
void ref_sse_reset(oc_sse_parser *p);
void ref_sse_free(oc_sse_parser *p);

#define GEN_STREAMS 100000
#define SEED        0x5EED517EULL
#define MAX_REPORT  20
#define SHORT_MAX   64          /* a stream this short also goes through every split point */
#define GEN_MAX     512         /* generated streams stay small so chunk 1 stays affordable */
#define RECOVER     "data: ok\n\n"

static long streams_compared, feeds_compared, diffs, reported;

static uint64_t rng;
static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
static uint32_t rnd_below(uint32_t n) { return n ? (uint32_t)(rnd() % n) : 0; }

/* --------------------------------------------------------------- callback recorder */

typedef struct {
    int is_event;          /* 1 = an event, 0 = a comment */
    char event[64];        /* the event name as delivered ("message" when empty) */
    char id[128];
    uint32_t doff, dlen;   /* the data bytes, in the arena below */
} cap_cb;

typedef struct {
    cap_cb *cb; size_t n, cap;
    uint8_t *bytes; size_t blen, bcap;   /* arena for the data bytes */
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

/* The callbacks are append-only, so only the new ones need comparing each feed. */
static int cmp_rec_from(const recorder *a, const recorder *b, size_t from, const char **what)
{
    if (a->n != b->n) { *what = "callback count"; return 0; }
    for (size_t i = from; i < a->n; i++) {
        if (a->cb[i].is_event != b->cb[i].is_event) { *what = "callback kind (event vs comment)"; return 0; }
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

/* --------------------------------------------------------------- state comparison */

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

static void report(const char *what, const char *stage, const char *buf, size_t len, const char *detail)
{
    diffs++;
    if (reported >= MAX_REPORT) return;
    reported++;
    printf("DIFF #%ld %s @ %s: %s\n  input (%zu bytes): ", diffs, what, stage, detail, len);
    size_t show = len < 160 ? len : 160;
    for (size_t i = 0; i < show; i++) {
        unsigned char c = (unsigned char)buf[i];
        putchar(c >= 32 && c < 127 ? c : '.');
    }
    if (len > show) printf("...");
    putchar('\n');
}

/* --------------------------------------------------------------- feed drivers */

enum { MODE_WHOLE, MODE_1, MODE_2, MODE_3, MODE_7, MODE_RANDOM, NMODES };
static const char *MODE_NAME[NMODES] = { "whole", "1", "2", "3", "7", "random" };

static size_t chunk_for(int mode, size_t remaining)
{
    switch (mode) {
    case MODE_WHOLE: return remaining;
    case MODE_1: return 1;
    case MODE_2: return remaining < 2 ? remaining : 2;
    case MODE_3: return remaining < 3 ? remaining : 3;
    case MODE_7: return remaining < 7 ? remaining : 7;
    default: { size_t k = 1 + rnd_below(48); return k < remaining ? k : remaining; }
    }
}

/* Feed (buf,len) to both in chunks of the mode, comparing after every feed. When a feed
 * fails, feed the same chunk again (it must fail, state unchanged), then reset and feed a
 * known-good stream (it must work again). */
static void cmp_stream(const char *what, const char *buf, size_t len, int mode)
{
    streams_compared++;
    oc_sse_parser a, b;
    recorder ra, rb;
    rec_init(&ra); rec_init(&rb);
    ref_sse_init(&a, on_ev_rec, on_cm_rec, &ra);
    oc_sse_init(&b, on_ev_rec, on_cm_rec, &rb);
    const char *w = NULL;
    size_t i = 0, rc_upto = 0;
    while (i < len) {
        size_t k = chunk_for(mode, len - i);
        int rca = ref_sse_feed(&a, buf + i, k);
        int rcb = oc_sse_feed(&b, buf + i, k);
        feeds_compared += 2;
        i += k;
        if (rca != rcb) report(what, MODE_NAME[mode], buf, len, "return value differs");
        else if (!cmp_parsers(&a, &b, &w)) report(what, MODE_NAME[mode], buf, len, w);
        else if (!cmp_rec_from(&ra, &rb, rc_upto, &w)) report(what, MODE_NAME[mode], buf, len, w);
        rc_upto = ra.n < rb.n ? ra.n : rb.n;
        if (rca == -1) {
            int rca2 = ref_sse_feed(&a, buf + (i - k), k);
            int rcb2 = oc_sse_feed(&b, buf + (i - k), k);
            feeds_compared += 2;
            if (rca2 != -1 || rcb2 != -1 || !cmp_parsers(&a, &b, &w))
                report(what, "after-failure", buf, len, "a feed after the failure differs");
            ref_sse_reset(&a); oc_sse_reset(&b);
            int rca3 = ref_sse_feed(&a, RECOVER, sizeof RECOVER - 1);
            int rcb3 = oc_sse_feed(&b, RECOVER, sizeof RECOVER - 1);
            feeds_compared += 2;
            if (rca3 != 0 || rcb3 != 0 || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, rc_upto, &w))
                report(what, "reset-recovery", buf, len, "recovery after the reset differs");
            break;
        }
    }
    ref_sse_free(&a); oc_sse_free(&b);
    rec_free(&ra); rec_free(&rb);
}

/* A short stream through every split point: a fresh parser fed the first half, then the
 * second half, compared after each feed (as tests/unit/test_sse.c does). */
static void cmp_splits(const char *what, const char *buf, size_t len)
{
    if (len > SHORT_MAX) return;
    streams_compared++;
    const char *w = NULL;
    for (size_t split = 0; split <= len; split++) {
        oc_sse_parser a, b;
        recorder ra, rb;
        rec_init(&ra); rec_init(&rb);
        ref_sse_init(&a, on_ev_rec, on_cm_rec, &ra);
        oc_sse_init(&b, on_ev_rec, on_cm_rec, &rb);
        int rca = ref_sse_feed(&a, buf, split);
        int rcb = oc_sse_feed(&b, buf, split);
        feeds_compared += 2;
        if (rca != rcb || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, 0, &w)) {
            report(what, "split", buf, len, "the first split feed differs");
            ref_sse_free(&a); oc_sse_free(&b); rec_free(&ra); rec_free(&rb);
            return;
        }
        rca = ref_sse_feed(&a, buf + split, len - split);
        rcb = oc_sse_feed(&b, buf + split, len - split);
        feeds_compared += 2;
        if (rca != rcb || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, 0, &w)) {
            report(what, "split", buf, len, "the second split feed differs");
            ref_sse_free(&a); oc_sse_free(&b); rec_free(&ra); rec_free(&rb);
            return;
        }
        ref_sse_free(&a); oc_sse_free(&b); rec_free(&ra); rec_free(&rb);
    }
}

/* Feed the first half, reset, feed the second half: a new connection drops the partial. */
static void cmp_reset_mid(const char *what, const char *buf, size_t len)
{
    streams_compared++;
    oc_sse_parser a, b;
    recorder ra, rb;
    rec_init(&ra); rec_init(&rb);
    ref_sse_init(&a, on_ev_rec, on_cm_rec, &ra);
    oc_sse_init(&b, on_ev_rec, on_cm_rec, &rb);
    const char *w = NULL;
    size_t rc_upto = 0, i = 0, mid = len / 2;
    int stop = 0;
    while (i < mid && !stop) {
        size_t k = 1 + rnd_below(8); if (i + k > mid) k = mid - i;
        int rca = ref_sse_feed(&a, buf + i, k);
        int rcb = oc_sse_feed(&b, buf + i, k);
        feeds_compared += 2; i += k;
        if (rca != rcb || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, rc_upto, &w)) {
            report(what, "reset-mid", buf, len, "the first half differs"); stop = 1; break;
        }
        rc_upto = ra.n < rb.n ? ra.n : rb.n;
        if (rca == -1) stop = 1;
    }
    if (!stop) {
        ref_sse_reset(&a); oc_sse_reset(&b);
        i = mid;
        while (i < len && !stop) {
            size_t k = 1 + rnd_below(8); if (i + k > len) k = len - i;
            int rca = ref_sse_feed(&a, buf + i, k);
            int rcb = oc_sse_feed(&b, buf + i, k);
            feeds_compared += 2; i += k;
            if (rca != rcb || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, rc_upto, &w)) {
                report(what, "reset-mid", buf, len, "the second half differs"); stop = 1; break;
            }
            rc_upto = ra.n < rb.n ? ra.n : rb.n;
            if (rca == -1) stop = 1;
        }
    }
    ref_sse_free(&a); oc_sse_free(&b); rec_free(&ra); rec_free(&rb);
}

/* --------------------------------------------------------------- generators */

static char gbuf[GEN_MAX + 64];

/* A valid stream: a mix of data/event/id/retry/comment/empty lines with \n, \r\n and \r
 * endings. payload bytes avoid NUL so the stream stays valid. */
static size_t gen_valid(void)
{
    char *b = gbuf;
    size_t p = 0, cap = sizeof gbuf;
    int nlines = 1 + (int)rnd_below(10);
    for (int li = 0; li < nlines; li++) {
        uint32_t r = rnd_below(13);
        const char *term = "\n";
        uint32_t t = rnd_below(10);
        if (t == 0) term = "\r\n"; else if (t == 1) term = "\r";
        if (p + 64 >= cap) break;
        if (r <= 5) {                       /* data: <payload> */
            p += (size_t)snprintf(b + p, cap - p, "data: ");
            int pl = (int)rnd_below(36);
            for (int j = 0; j < pl && p + 2 < cap; j++) b[p++] = (char)('a' + rnd_below(26));
            if (rnd_below(4) == 0 && p + 2 < cap) b[p++] = ' ';   /* a space in the value */
        } else if (r == 6) {                /* event: <name> */
            p += (size_t)snprintf(b + p, cap - p, "event: ");
            int nl = 1 + (int)rnd_below(8);
            for (int j = 0; j < nl && p + 2 < cap; j++) b[p++] = (char)('A' + rnd_below(26));
        } else if (r == 7) {                /* id: <num> */
            p += (size_t)snprintf(b + p, cap - p, "id: %u", rnd_below(100000));
        } else if (r == 8) {                /* retry: <num> */
            p += (size_t)snprintf(b + p, cap - p, "retry: %u", rnd_below(100000));
        } else if (r == 9) {                /* : comment */
            p += (size_t)snprintf(b + p, cap - p, ": heartbeat %u", rnd_below(1000));
        } else if (r == 10) {               /* an empty line: dispatch */
            /* nothing */
        } else if (r == 11) {               /* a field without a colon, and an unknown one */
            if (rnd_below(2)) p += (size_t)snprintf(b + p, cap - p, "data");
            else p += (size_t)snprintf(b + p, cap - p, "unknown: field %u", rnd_below(100));
        } else {                            /* data: with no space after the colon */
            p += (size_t)snprintf(b + p, cap - p, "data:");
            int pl = (int)rnd_below(8);
            for (int j = 0; j < pl && p + 2 < cap; j++) b[p++] = (char)('z' - rnd_below(26));
        }
        if (p + 4 >= cap) break;
        memcpy(b + p, term, strlen(term)); p += strlen(term);
    }
    return p;
}

/* Damage a stream: cut, a NUL, a stray CR, a dropped byte, a doubled space, an inserted
 * empty line, a near-limit run of x's, or a mangled field name. */
static void mutate(size_t *plen)
{
    char *b = gbuf;
    size_t len = *plen;
    unsigned ops = 1 + rnd_below(3);
    for (unsigned op = 0; op < ops && len > 0; op++) {
        uint32_t c = rnd_below(8);
        if (c == 0) { len = rnd_below((uint32_t)len + 1); }                 /* cut */
        else if (c == 1 && len + 1 < sizeof gbuf) {                          /* insert a NUL */
            size_t k = rnd_below((uint32_t)len + 1);
            memmove(b + k + 1, b + k, len - k); b[k] = '\0'; len++;
        } else if (c == 2 && len + 1 < sizeof gbuf) {                        /* insert a CR */
            size_t k = rnd_below((uint32_t)len + 1);
            memmove(b + k + 1, b + k, len - k); b[k] = '\r'; len++;
        } else if (c == 3) {                                                 /* drop a byte */
            size_t k = rnd_below((uint32_t)len);
            memmove(b + k, b + k + 1, len - k - 1); len--;
        } else if (c == 4 && len + 2 < sizeof gbuf) {                        /* double a space */
            size_t k = rnd_below((uint32_t)len);
            memmove(b + k + 1, b + k, len - k); b[k] = ' '; len++;
        } else if (c == 5 && len + 2 < sizeof gbuf) {                        /* an empty line */
            size_t k = rnd_below((uint32_t)len + 1);
            memmove(b + k + 2, b + k, len - k); b[k] = '\n'; b[k + 1] = '\n'; len += 2;
        } else if (c == 6 && len + 64 < sizeof gbuf) {                       /* a run of x's */
            size_t k = rnd_below((uint32_t)len + 1);
            int n = 1 + (int)rnd_below(40);
            memmove(b + k + n, b + k, len - k);
            for (int j = 0; j < n; j++) b[k + j] = 'x';
            len += n;
        } else if (len > 4) {                                                /* mangle a name */
            size_t k = rnd_below((uint32_t)len - 4);
            b[k] = (char)('a' + rnd_below(26));
        }
    }
    *plen = len;
}

/* --------------------------------------------------------------- corpus and fixtures */

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static long run_dir(const char *dir)
{
    DIR *dp = opendir(dir);
    if (!dp) { printf("difftest: cannot open %s\n", dir); exit(2); }
    char **names = NULL; size_t nn = 0, cap = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (e->d_name[0] == '.') continue;
        if (nn == cap) { cap = cap ? cap * 2 : 64; names = realloc(names, cap * sizeof *names); }
        names[nn++] = strdup(e->d_name);
    }
    closedir(dp);
    qsort(names, nn, sizeof *names, cmp_str);
    for (size_t i = 0; i < nn; i++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        FILE *f = fopen(path, "rb");
        if (!f) { printf("difftest: cannot read %s\n", path); exit(2); }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        char *buf = malloc((size_t)(n > 0 ? n : 1) + 1);
        if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) { printf("difftest: short read %s\n", path); exit(2); }
        fclose(f);
        buf[n > 0 ? n : 0] = 0;
        size_t len = (size_t)(n > 0 ? n : 0);
        /* a corpus file goes through every chunk size and, when short, every split point */
        for (int m = 0; m < NMODES; m++) cmp_stream("corpus", buf, len, m);
        cmp_splits("corpus", buf, len);
        cmp_reset_mid("corpus", buf, len);
        free(buf); free(names[i]);
    }
    free(names);
    return (long)nn;
}

/* the streams of tests/unit/test_sse.c, verbatim */
static void run_test_sse_streams(void)
{
    static const char *s_main =
        ": heartbeat\n\ndata: {\"a\":1}\n\nevent: x\nid: 7\ndata: line1\ndata: line2\n\nretry: 1500\n\n"
        "data:nospace\r\n\r\ndata: cr\r\rdata\n\n";
    static const char *s_evId = "event: x\nid: 7\ndata: d\n\n";
    static const char *s_conn = "data: {\"type\":\"server.connected\"}\n\n";
    static const char *s_ok = "data: ok\n\n";
    static const char *s_empty = "";
    const char *all[] = { s_main, s_evId, s_conn, s_ok, s_empty };
    for (unsigned i = 0; i < sizeof all / sizeof *all; i++) {
        size_t len = strlen(all[i]);
        for (int m = 0; m < NMODES; m++) cmp_stream("test_sse", all[i], len, m);
        cmp_splits("test_sse", all[i], len);
        cmp_reset_mid("test_sse", all[i], len);
    }
    /* s_conn one byte at a time through one parser, as test_sse does (MODE_1 above does the
     * same; this states the intent and catches a one-byte-feed regression on its own) */
    {
        oc_sse_parser a, b;
        recorder ra, rb;
        rec_init(&ra); rec_init(&rb);
        ref_sse_init(&a, on_ev_rec, on_cm_rec, &ra);
        oc_sse_init(&b, on_ev_rec, on_cm_rec, &rb);
        const char *w = NULL;
        size_t len = strlen(s_conn), rc_upto = 0;
        for (size_t k = 0; k < len; k++) {
            int rca = ref_sse_feed(&a, s_conn + k, 1);
            int rcb = oc_sse_feed(&b, s_conn + k, 1);
            feeds_compared += 2;
            if (rca != rcb || !cmp_parsers(&a, &b, &w) || !cmp_rec_from(&ra, &rb, rc_upto, &w)) {
                report("test_sse byte", "byte", s_conn, len, "a one-byte feed differs");
                break;
            }
            rc_upto = ra.n < rb.n ? ra.n : rb.n;
        }
        streams_compared++;
        ref_sse_free(&a); oc_sse_free(&b); rec_free(&ra); rec_free(&rb);
    }
}

/* --------------------------------------------------------------- limit tests */

static void limit_tests(void)
{
    /* the many-lines stream is n bytes of data plus a "data: " prefix and a newline per
     * 1000-byte line, so it is larger than OC_SSE_MAX_EVENT; leave room for that */
    size_t cap = (size_t)OC_SSE_MAX_EVENT + 7 * ((size_t)OC_SSE_MAX_EVENT / 1000 + 2) + 64;
    char *big = malloc(cap);
    if (!big) { printf("difftest: out of memory\n"); exit(2); }
    static const size_t sizes[] = { 62, 63, 64, 200 };
    static const size_t idsz[] = { 126, 127, 128, 300 };

    /* one event of MAX_EVENT-3, -2, -1, 0, +1 bytes: as one long line and as many data: lines */
    for (long delta = -3; delta <= 1; delta++) {
        size_t n = (size_t)((long)OC_SSE_MAX_EVENT + delta);
        size_t p = 0;
        memcpy(big + p, "data: ", 6); p += 6;
        memset(big + p, 'x', n); p += n;
        big[p++] = '\n'; big[p++] = '\n';
        cmp_stream("limit one-line", big, p, MODE_WHOLE);
        p = 0;
        size_t rem = n;
        while (rem > 0) {
            size_t k = rem > 1000 ? 1000 : rem;
            memcpy(big + p, "data: ", 6); p += 6;
            memset(big + p, 'x', k); p += k;
            big[p++] = '\n';
            rem -= k;
        }
        big[p++] = '\n';
        cmp_stream("limit many-lines", big, p, MODE_WHOLE);
    }
    /* an over-long line without any line end */
    memset(big, 'x', (size_t)OC_SSE_MAX_EVENT + 10);
    cmp_stream("limit overlong", big, (size_t)OC_SSE_MAX_EVENT + 10, MODE_WHOLE);
    /* event of 62, 63, 64 and 200 bytes, then dispatched */
    for (unsigned i = 0; i < 4; i++) {
        size_t n = sizes[i], p = 0;
        memcpy(big + p, "event: ", 7); p += 7;
        for (size_t j = 0; j < n; j++) big[p++] = (char)('A' + (j % 26));
        big[p++] = '\n';
        memcpy(big + p, "data: x\n\n", 9); p += 9;
        cmp_stream("limit event-size", big, p, MODE_WHOLE);
        cmp_stream("limit event-size", big, p, MODE_7);
    }
    /* id of 126, 127, 128 and 300 bytes, then dispatched */
    for (unsigned i = 0; i < 4; i++) {
        size_t n = idsz[i], p = 0;
        memcpy(big + p, "id: ", 4); p += 4;
        for (size_t j = 0; j < n; j++) big[p++] = (char)('0' + (j % 10));
        big[p++] = '\n';
        memcpy(big + p, "data: x\n\n", 9); p += 9;
        cmp_stream("limit id-size", big, p, MODE_WHOLE);
        cmp_stream("limit id-size", big, p, MODE_7);
    }
    free(big);
}

/* --------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    const char *corpus = argc > 1 ? argv[1] : "tests/fuzz/corpus/sse";
    const char *seed = argc > 2 ? argv[2] : "tests/fuzz/seed/sse";
    rng = SEED;

    long nfiles = run_dir(corpus);
    long nseed = run_dir(seed);
    run_test_sse_streams();
    long before_limits = streams_compared;
    limit_tests();
    long limit_streams = streams_compared - before_limits;

    for (long g = 0; g < GEN_STREAMS; g++) {
        size_t len = gen_valid();
        if (rnd() & 1) mutate(&len);          /* half stay valid, half get damaged */
        int mode = (int)(g % NMODES);
        if (mode == MODE_1 && len > 256) mode = MODE_2;   /* keep chunk 1 affordable */
        cmp_stream("generated", gbuf, len, mode);
        cmp_splits("generated", gbuf, len);
        if ((g % 50) == 0) cmp_reset_mid("generated", gbuf, len);
        if ((g % 20000) == 19999) printf("difftest: %ld generated streams done\n", g + 1);
    }

    printf("difftest: %s: %ld streams compared, %ld feeds compared, %ld difference(s)\n",
           diffs ? "FAIL" : "PASS", streams_compared, feeds_compared, diffs);
    printf("difftest:   %ld corpus + %ld seed files (every chunk size, splits, reset-mid), "
           "test_sse streams, %ld limit streams, %ld generated (seed %llX)\n",
           nfiles, nseed, limit_streams, (long)GEN_STREAMS, (unsigned long long)SEED);
    return diffs ? 1 : 0;
}