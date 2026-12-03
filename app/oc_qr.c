/* oc_qr.c - see oc_qr.h. Follows the layout of the standard: function patterns, format and
 * version bits, Reed-Solomon blocks interleaved, zigzag placement, best of the eight masks. */
#include "oc_qr.h"
#include <string.h>

/* error correction level M, versions 1-10 */
static const int ECC_PER_BLOCK[11] = { 0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26 };
static const int BLOCKS[11]        = { 0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5 };
static const int ALIGN[11][3] = {
    { 0 }, { 0 }, { 6, 18 }, { 6, 22 }, { 6, 26 }, { 6, 30 }, { 6, 34 },
    { 6, 22, 38 }, { 6, 24, 42 }, { 6, 26, 46 }, { 6, 28, 50 },
};

typedef struct { oc_qr *q; unsigned char fn[OC_QR_MAX][OC_QR_MAX]; } grid;

static int raw_modules(int v)
{
    int r = (16 * v + 128) * v + 64;
    if (v >= 2) {
        int na = v / 7 + 2;
        r -= (25 * na - 10) * na - 55;
        if (v >= 7) r -= 36;
    }
    return r;
}

static int data_codewords(int v) { return raw_modules(v) / 8 - ECC_PER_BLOCK[v] * BLOCKS[v]; }

/* ---------------------------------------------------------------- Reed-Solomon over GF(256) */

static unsigned char gmul(unsigned char x, unsigned char y)
{
    int z = 0;
    for (int i = 7; i >= 0; i--) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return (unsigned char)z;
}

static void rs_divisor(int degree, unsigned char *out)
{
    memset(out, 0, (size_t)degree);
    out[degree - 1] = 1;
    unsigned char root = 1;
    for (int i = 0; i < degree; i++) {
        for (int j = 0; j < degree; j++) {
            out[j] = gmul(out[j], root);
            if (j + 1 < degree) out[j] ^= out[j + 1];
        }
        root = gmul(root, 0x02);
    }
}

static void rs_remainder(const unsigned char *data, int len, const unsigned char *div, int degree, unsigned char *out)
{
    memset(out, 0, (size_t)degree);
    for (int i = 0; i < len; i++) {
        unsigned char f = data[i] ^ out[0];
        memmove(out, out + 1, (size_t)degree - 1);
        out[degree - 1] = 0;
        for (int j = 0; j < degree; j++) out[j] ^= gmul(div[j], f);
    }
}

/* ---------------------------------------------------------------- function patterns */

static void setf(grid *g, int x, int y, int dark)
{
    g->q->m[y][x] = (unsigned char)(dark != 0);
    g->fn[y][x] = 1;
}

static void finder(grid *g, int cx, int cy)
{
    int n = g->q->size;
    for (int dy = -4; dy <= 4; dy++)
        for (int dx = -4; dx <= 4; dx++) {
            int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= n || y >= n) continue;
            int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy;
            int dist = d > e ? d : e;
            setf(g, x, y, dist != 2 && dist != 4);
        }
}

static void alignment(grid *g, int cx, int cy)
{
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy;
            setf(g, cx + dx, cy + dy, (d > e ? d : e) != 1);
        }
}

static void format_bits(grid *g, int mask)
{
    int n = g->q->size;
    int data = (0 << 3) | mask;          /* level M = 00 */
    int rem = data;
    for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = ((data << 10) | rem) ^ 0x5412;
#define BIT(i) ((bits >> (i)) & 1)
    for (int i = 0; i <= 5; i++) setf(g, 8, i, BIT(i));
    setf(g, 8, 7, BIT(6));
    setf(g, 8, 8, BIT(7));
    setf(g, 7, 8, BIT(8));
    for (int i = 9; i < 15; i++) setf(g, 14 - i, 8, BIT(i));
    for (int i = 0; i < 8; i++) setf(g, n - 1 - i, 8, BIT(i));
    for (int i = 8; i < 15; i++) setf(g, 8, n - 15 + i, BIT(i));
#undef BIT
    setf(g, 8, n - 8, 1);                /* the dark module */
}

static void version_bits(grid *g)
{
    int v = g->q->version, n = g->q->size;
    if (v < 7) return;
    int rem = v;
    for (int i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    long bits = (long)v << 12 | rem;
    for (int i = 0; i < 18; i++) {
        int bit = (int)((bits >> i) & 1), a = n - 11 + i % 3, b = i / 3;
        setf(g, a, b, bit);
        setf(g, b, a, bit);
    }
}

static void function_patterns(grid *g)
{
    int n = g->q->size, v = g->q->version;
    for (int i = 0; i < n; i++) { setf(g, 6, i, i % 2 == 0); setf(g, i, 6, i % 2 == 0); }
    finder(g, 3, 3);
    finder(g, n - 4, 3);
    finder(g, 3, n - 4);
    int na = v == 1 ? 0 : v / 7 + 2;
    for (int i = 0; i < na; i++)
        for (int j = 0; j < na; j++) {
            if ((i == 0 && j == 0) || (i == 0 && j == na - 1) || (i == na - 1 && j == 0)) continue;
            alignment(g, ALIGN[v][i], ALIGN[v][j]);
        }
    format_bits(g, 0);                   /* reserve; the real bits come with the mask */
    version_bits(g);
}

/* ---------------------------------------------------------------- data */

static int mask_bit(int mask, int x, int y)
{
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

static void apply_mask(grid *g, int mask)
{
    int n = g->q->size;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (!g->fn[y][x] && mask_bit(mask, x, y)) g->q->m[y][x] ^= 1;
}

static void place(grid *g, const unsigned char *cw, int len)
{
    int n = g->q->size, i = 0;
    for (int right = n - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < n; vert++)
            for (int j = 0; j < 2; j++) {
                int x = right - j, up = ((right + 1) & 2) == 0;
                int y = up ? n - 1 - vert : vert;
                if (g->fn[y][x]) continue;
                if (i < len * 8) g->q->m[y][x] = (cw[i >> 3] >> (7 - (i & 7))) & 1;
                i++;
            }
    }
}

/* penalty rules N1-N4 */
static long penalty(const oc_qr *q)
{
    int n = q->size;
    long p = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int a = 0; a < n; a++) {
            int run = 1;
            for (int b = 1; b <= n; b++) {
                int cur = b < n ? (pass ? q->m[b][a] : q->m[a][b]) : -1;
                int prev = pass ? q->m[b - 1][a] : q->m[a][b - 1];
                if (cur == prev) run++;
                else { if (run >= 5) p += 3 + run - 5; run = 1; }
            }
            for (int b = 0; b + 7 <= n; b++) {          /* 1:1:3:1:1 with four light on a side */
                static const unsigned char pat[7] = { 1, 0, 1, 1, 1, 0, 1 };
                int hit = 1;
                for (int k = 0; k < 7 && hit; k++) hit = (pass ? q->m[b + k][a] : q->m[a][b + k]) == pat[k];
                if (!hit) continue;
                int before = 1, after = 1;
                for (int k = 1; k <= 4; k++) {
                    int bi = b - k, ai = b + 6 + k;
                    if (bi >= 0 && (pass ? q->m[bi][a] : q->m[a][bi])) before = 0;
                    if (ai < n && (pass ? q->m[ai][a] : q->m[a][ai])) after = 0;
                }
                if (before || after) p += 40;
            }
        }
    for (int y = 0; y + 1 < n; y++)
        for (int x = 0; x + 1 < n; x++) {
            int c = q->m[y][x];
            if (c == q->m[y][x + 1] && c == q->m[y + 1][x] && c == q->m[y + 1][x + 1]) p += 3;
        }
    long dark = 0;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) dark += q->m[y][x];
    long total = (long)n * n;
    long k = 0;
    while ((dark * 20 < (9 - k) * total) || (dark * 20 > (11 + k) * total)) k++;
    return p + k * 10;
}

int oc_qr_encode(const void *data, size_t len, oc_qr *q)
{
    int v;
    for (v = 1; v <= 10; v++) {
        int bits = 4 + (v <= 9 ? 8 : 16) + (int)len * 8;
        if (bits <= data_codewords(v) * 8) break;
    }
    if (v > 10) return -1;
    memset(q, 0, sizeof *q);
    q->version = v;
    q->size = 17 + 4 * v;

    /* the bit stream: mode, count, bytes, terminator, padding */
    int cap = data_codewords(v);
    unsigned char buf[400];
    memset(buf, 0, sizeof buf);
    int bp = 0;
#define PUT(val, nb) do { for (int i_ = (nb) - 1; i_ >= 0; i_--, bp++) if (((val) >> i_) & 1) buf[bp >> 3] |= (unsigned char)(0x80 >> (bp & 7)); } while (0)
    PUT(4, 4);
    PUT((int)len, v <= 9 ? 8 : 16);
    for (size_t i = 0; i < len; i++) PUT(((const unsigned char *)data)[i], 8);
    int term = cap * 8 - bp < 4 ? cap * 8 - bp : 4;
    bp += term;
    bp = (bp + 7) & ~7;
    for (int pad = 0xEC; bp < cap * 8; pad ^= 0xEC ^ 0x11) PUT(pad, 8);
#undef PUT

    /* blocks with their error correction, interleaved */
    int nb = BLOCKS[v], ecc = ECC_PER_BLOCK[v], raw = raw_modules(v) / 8;
    int nshort = nb - raw % nb, shortlen = raw / nb;
    unsigned char div[30], eccs[8][30], out[400];
    rs_divisor(ecc, div);
    int start[8], dlen[8], k = 0;
    for (int i = 0; i < nb; i++) {
        dlen[i] = shortlen - ecc + (i < nshort ? 0 : 1);
        start[i] = k;
        rs_remainder(buf + k, dlen[i], div, ecc, eccs[i]);
        k += dlen[i];
    }
    int o = 0;
    for (int i = 0; i <= shortlen - ecc; i++)
        for (int b = 0; b < nb; b++)
            if (i < dlen[b]) out[o++] = buf[start[b] + i];
    for (int i = 0; i < ecc; i++)
        for (int b = 0; b < nb; b++) out[o++] = eccs[b][i];

    static grid g;
    memset(&g, 0, sizeof g);
    g.q = q;
    function_patterns(&g);
    place(&g, out, o);

    long best = -1;
    int bestmask = 0;
    for (int m = 0; m < 8; m++) {
        apply_mask(&g, m);
        format_bits(&g, m);
        long p = penalty(q);
        if (best < 0 || p < best) { best = p; bestmask = m; }
        apply_mask(&g, m);               /* undo */
    }
    apply_mask(&g, bestmask);
    format_bits(&g, bestmask);
    q->mask = bestmask;
    return 0;
}
