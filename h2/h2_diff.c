/* h2_diff.c - see h2_diff.h. A port of the parts of CPython's difflib (SequenceMatcher with
 * isjunk=None and autojunk=True, get_grouped_opcodes, unified_diff) and str.splitlines that
 * Harness² uses for a pool candidate's harness.diff. CPython is under the PSF License. */
#include "h2_diff.h"
#include "h2_util.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef OC_BLOOD
typedef struct { const char *p; size_t n; } line;

/* the length of a line break at s (0: none), per str.splitlines */
static size_t brk(const unsigned char *s, size_t left)
{
    if (s[0] == '\r') return left > 1 && s[1] == '\n' ? 2 : 1;
    if (s[0] == '\n' || s[0] == '\v' || s[0] == '\f' || (s[0] >= 0x1c && s[0] <= 0x1e)) return 1;
    if (s[0] == 0xC2 && left > 1 && s[1] == 0x85) return 2;
    if (s[0] == 0xE2 && left > 2 && s[1] == 0x80 && (s[2] == 0xA8 || s[2] == 0xA9)) return 3;
    return 0;
}

/* s.splitlines(keepends=True) */
static line *split(const char *s, size_t *n)
{
    size_t len = strlen(s), cap = 16;
    line *v = malloc(cap * sizeof *v);
    *n = 0;
    size_t start = 0;
    for (size_t i = 0; i < len;) {
        size_t b = brk((const unsigned char *)s + i, len - i);
        if (!b) { i++; continue; }
        if (*n == cap) v = realloc(v, (cap *= 2) * sizeof *v);
        v[(*n)++] = (line){ s + start, i + b - start };
        i += b;
        start = i;
    }
    if (start < len) {
        if (*n == cap) v = realloc(v, (cap + 1) * sizeof *v);
        v[(*n)++] = (line){ s + start, len - start };
    }
    return v;
}

static int eq(line a, line b) { return a.n == b.n && !memcmp(a.p, b.p, a.n); }

static uint64_t hash(line l)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < l.n; i++) h = (h ^ (unsigned char)l.p[i]) * 1099511628211ULL;
    return h;
}

/* b2j: each distinct line of b -> its indices (ascending); popular lines dropped */
typedef struct { line key; size_t *idx, n, cap; int used, popular; } slot;
typedef struct { slot *s; size_t cap; } b2j;

static slot *find(b2j *m, line l, int add)
{
    size_t i = (size_t)(hash(l) & (m->cap - 1));
    while (m->s[i].used) {
        if (eq(m->s[i].key, l)) return &m->s[i];
        i = (i + 1) & (m->cap - 1);
    }
    if (!add) return NULL;
    m->s[i].used = 1;
    m->s[i].key = l;
    return &m->s[i];
}

static void b2j_build(b2j *m, const line *b, size_t nb)
{
    m->cap = 16;
    while (m->cap < nb * 2 + 2) m->cap *= 2;
    m->s = calloc(m->cap, sizeof *m->s);
    for (size_t j = 0; j < nb; j++) {
        slot *s = find(m, b[j], 1);
        if (s->n == s->cap) s->idx = realloc(s->idx, (s->cap = s->cap ? s->cap * 2 : 4) * sizeof *s->idx);
        s->idx[s->n++] = j;
    }
    if (nb >= 200) {
        size_t ntest = nb / 100 + 1;
        for (size_t i = 0; i < m->cap; i++)
            if (m->s[i].used && m->s[i].n > ntest) m->s[i].popular = 1;
    }
}

static void b2j_free(b2j *m)
{
    for (size_t i = 0; i < m->cap; i++) free(m->s[i].idx);
    free(m->s);
}

typedef struct { size_t a, b, k; } match;
typedef struct { char tag; size_t i1, i2, j1, j2; } opcode;   /* tag: e r d i */

typedef struct {
    const line *a, *b;
    size_t na, nb;
    b2j m;
    size_t *j2len, *newlen;          /* by j + 1, with touched lists for clearing */
    size_t *touched, *ntouched, nt, nnt;
} sm;

static match longest(sm *x, size_t alo, size_t ahi, size_t blo, size_t bhi)
{
    size_t besti = alo, bestj = blo, bestsize = 0;
    for (size_t t = 0; t < x->nt; t++) x->j2len[x->touched[t]] = 0;
    x->nt = 0;
    for (size_t i = alo; i < ahi; i++) {
        slot *s = find(&x->m, x->a[i], 0);
        x->nnt = 0;
        if (s && !s->popular)
            for (size_t q = 0; q < s->n; q++) {
                size_t j = s->idx[q];
                if (j < blo) continue;
                if (j >= bhi) break;
                size_t k = x->j2len[j] + 1;          /* j2len[j-1] lives at index j */
                x->newlen[j + 1] = k;
                x->ntouched[x->nnt++] = j + 1;
                if (k > bestsize) { besti = i - k + 1; bestj = j - k + 1; bestsize = k; }
            }
        /* j2len = newj2len */
        for (size_t t = 0; t < x->nt; t++) x->j2len[x->touched[t]] = 0;
        for (size_t t = 0; t < x->nnt; t++) {
            size_t j = x->ntouched[t];
            x->j2len[j] = x->newlen[j];
            x->newlen[j] = 0;
            x->touched[t] = j;
        }
        x->nt = x->nnt;
    }
    while (besti > alo && bestj > blo && eq(x->a[besti - 1], x->b[bestj - 1])) { besti--; bestj--; bestsize++; }
    while (besti + bestsize < ahi && bestj + bestsize < bhi && eq(x->a[besti + bestsize], x->b[bestj + bestsize])) bestsize++;
    return (match){ besti, bestj, bestsize };
}

static int cmp_match(const void *p, const void *q)
{
    const match *a = p, *b = q;
    if (a->a != b->a) return a->a < b->a ? -1 : 1;
    if (a->b != b->b) return a->b < b->b ? -1 : 1;
    return a->k < b->k ? -1 : a->k > b->k;
}

static opcode *opcodes(const line *a, size_t na, const line *b, size_t nb, size_t *nops)
{
    sm x = { a, b, na, nb, { 0 }, 0, 0, 0, 0, 0, 0 };
    b2j_build(&x.m, b, nb);
    x.j2len = calloc(nb + 2, sizeof(size_t));
    x.newlen = calloc(nb + 2, sizeof(size_t));
    x.touched = calloc(nb + 1, sizeof(size_t));
    x.ntouched = calloc(nb + 1, sizeof(size_t));
    size_t cap = 16, nm = 0, qn = 0, qcap = 16;
    match *ms = malloc(cap * sizeof *ms);
    size_t (*queue)[4] = malloc(qcap * sizeof *queue);
    queue[qn][0] = 0; queue[qn][1] = na; queue[qn][2] = 0; queue[qn][3] = nb; qn++;
    while (qn) {
        qn--;
        size_t alo = queue[qn][0], ahi = queue[qn][1], blo = queue[qn][2], bhi = queue[qn][3];
        match m = longest(&x, alo, ahi, blo, bhi);
        if (!m.k) continue;
        if (nm == cap) ms = realloc(ms, (cap *= 2) * sizeof *ms);
        ms[nm++] = m;
        if (qn + 2 > qcap) queue = realloc(queue, (qcap *= 2) * sizeof *queue);
        if (alo < m.a && blo < m.b) { queue[qn][0] = alo; queue[qn][1] = m.a; queue[qn][2] = blo; queue[qn][3] = m.b; qn++; }
        if (m.a + m.k < ahi && m.b + m.k < bhi) {
            queue[qn][0] = m.a + m.k; queue[qn][1] = ahi; queue[qn][2] = m.b + m.k; queue[qn][3] = bhi; qn++;
        }
    }
    free(queue);
    qsort(ms, nm, sizeof *ms, cmp_match);
    /* collapse adjacent blocks, then the sentinel */
    match *blocks = malloc((nm + 1) * sizeof *blocks);
    size_t nb2 = 0, i1 = 0, j1 = 0, k1 = 0;
    for (size_t t = 0; t < nm; t++) {
        if (i1 + k1 == ms[t].a && j1 + k1 == ms[t].b) k1 += ms[t].k;
        else {
            if (k1) blocks[nb2++] = (match){ i1, j1, k1 };
            i1 = ms[t].a; j1 = ms[t].b; k1 = ms[t].k;
        }
    }
    if (k1) blocks[nb2++] = (match){ i1, j1, k1 };
    blocks[nb2++] = (match){ na, nb, 0 };
    free(ms);

    opcode *ops = malloc((2 * nb2 + 1) * sizeof *ops);
    size_t n = 0, i = 0, j = 0;
    for (size_t t = 0; t < nb2; t++) {
        size_t ai = blocks[t].a, bj = blocks[t].b, size = blocks[t].k;
        char tag = 0;
        if (i < ai && j < bj) tag = 'r';
        else if (i < ai) tag = 'd';
        else if (j < bj) tag = 'i';
        if (tag) ops[n++] = (opcode){ tag, i, ai, j, bj };
        i = ai + size;
        j = bj + size;
        if (size) ops[n++] = (opcode){ 'e', ai, i, bj, j };
    }
    free(blocks);
    free(x.j2len);
    free(x.newlen);
    free(x.touched);
    free(x.ntouched);
    b2j_free(&x.m);
    *nops = n;
    return ops;
}

static size_t mx(size_t a, size_t b) { return a > b ? a : b; }
static size_t mn(size_t a, size_t b) { return a < b ? a : b; }

/* _format_range_unified */
static void range(h2_sb *o, size_t start, size_t stop)
{
    size_t beginning = start + 1, length = stop - start;
    if (length == 1) { h2_sb_printf(o, "%zu", beginning); return; }
    if (!length) beginning--;
    h2_sb_printf(o, "%zu,%zu", beginning, length);
}

static void emit_group(h2_sb *o, const opcode *g, size_t ng, const line *a, const line *b, int *started,
                       const char *from, const char *to)
{
    if (!*started) {
        *started = 1;
        h2_sb_printf(o, "--- %s\n+++ %s\n", from, to);
    }
    h2_sb_put(o, "@@ -");
    range(o, g[0].i1, g[ng - 1].i2);
    h2_sb_put(o, " +");
    range(o, g[0].j1, g[ng - 1].j2);
    h2_sb_put(o, " @@\n");
    for (size_t t = 0; t < ng; t++) {
        if (g[t].tag == 'e') {
            for (size_t i = g[t].i1; i < g[t].i2; i++) { h2_sb_put(o, " "); h2_sb_putn(o, a[i].p, a[i].n); }
            continue;
        }
        if (g[t].tag == 'r' || g[t].tag == 'd')
            for (size_t i = g[t].i1; i < g[t].i2; i++) { h2_sb_put(o, "-"); h2_sb_putn(o, a[i].p, a[i].n); }
        if (g[t].tag == 'r' || g[t].tag == 'i')
            for (size_t j = g[t].j1; j < g[t].j2; j++) { h2_sb_put(o, "+"); h2_sb_putn(o, b[j].p, b[j].n); }
    }
}

void h2_unified_diff(h2_sb *o, const char *atext, const char *btext, const char *fromfile, const char *tofile)
{
    const size_t n = 3, nn = 6;
    size_t na, nb, nops;
    line *a = split(atext, &na), *b = split(btext, &nb);
    opcode *codes = opcodes(a, na, b, nb, &nops);
    if (!nops) { codes[0] = (opcode){ 'e', 0, 1, 0, 1 }; nops = 1; }
    if (codes[0].tag == 'e') {
        codes[0].i1 = mx(codes[0].i1, codes[0].i2 >= n ? codes[0].i2 - n : 0);
        codes[0].j1 = mx(codes[0].j1, codes[0].j2 >= n ? codes[0].j2 - n : 0);
    }
    if (codes[nops - 1].tag == 'e') {
        opcode *c = &codes[nops - 1];
        c->i2 = mn(c->i2, c->i1 + n);
        c->j2 = mn(c->j2, c->j1 + n);
    }
    opcode *group = malloc((nops + 1) * sizeof *group);
    size_t ng = 0;
    int started = 0;
    for (size_t t = 0; t < nops; t++) {
        opcode c = codes[t];
        if (c.tag == 'e' && c.i2 - c.i1 > nn) {
            group[ng++] = (opcode){ 'e', c.i1, mn(c.i2, c.i1 + n), c.j1, mn(c.j2, c.j1 + n) };
            emit_group(o, group, ng, a, b, &started, fromfile, tofile);
            ng = 0;
            c.i1 = mx(c.i1, c.i2 - n);
            c.j1 = mx(c.j1, c.j2 - n);
        }
        group[ng++] = c;
    }
    if (ng && !(ng == 1 && group[0].tag == 'e')) emit_group(o, group, ng, a, b, &started, fromfile, tofile);
    free(group);
    free(codes);
    free(a);
    free(b);
}
#endif /* OC_BLOOD */
