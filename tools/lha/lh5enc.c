/* lh5enc.c - compress stdin into an LHA -lh5- stream on stdout, for tools/lha/mklha.py.
 *
 * -lh5- is LZSS with an 8 KB window and matches of 3..256 bytes, coded in blocks with static
 * Huffman tables, as in LHa for UNIX (Okumura and Yoshizaki's "ar002"): per block a 16-bit code
 * count, the code-length table of the "T" codes, the literal/length code lengths written with
 * them, and the position code lengths. The decoder is lh5 in ocore/src/oc_update.c; libarchive
 * (bsdtar) reads the output too, which tests/tools/test_mklha.py checks.
 *
 *   cc -O2 -o build/host/lh5enc tools/lha/lh5enc.c        (mklha.py builds it when needed) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DICBIT 13
#define DICSIZ (1 << DICBIT)
#define MAXMATCH 256
#define THRESHOLD 3
#define NC (256 + MAXMATCH + 2 - THRESHOLD)   /* 510: bytes, then lengths 3..256 */
#define NT 19
#define NP (DICBIT + 1)
#define TBIT 5
#define CBIT 9
#define PBIT 4
#define BLOCK 16384                            /* codes per block (at most 65535) */
#define HBITS 15
#define CHAIN 512

static unsigned char *in;
static size_t n;

/* ---------------------------------------------------------------- bits, MSB first */
static unsigned long acc;
static int accn;
static void putbits(int k, unsigned v)
{
    for (int i = k - 1; i >= 0; i--) {
        acc = acc << 1 | ((v >> i) & 1);
        if (++accn == 8) { putchar((int)(acc & 0xff)); accn = 0; acc = 0; }
    }
}
static void flushbits(void) { while (accn) putbits(1, 0); }

/* ---------------------------------------------------------------- Huffman code lengths, at most 16 */
static void make_len(int ns, const unsigned *freq, unsigned char *len)
{
    static unsigned long f[2 * NC];
    static int parent[2 * NC];
    unsigned scale = 0;
    for (;;) {
        int nodes = 0, used = 0;
        for (int i = 0; i < ns; i++) {
            f[i] = freq[i] ? ((freq[i] >> scale) | 1) : 0;
            parent[i] = -1;
            if (freq[i]) used++;
        }
        memset(len, 0, (size_t)ns);
        if (used < 2) return;                  /* the caller writes the one-symbol form */
        nodes = ns;
        /* repeatedly join the two smallest live nodes */
        static char live[2 * NC];
        for (int i = 0; i < ns; i++) live[i] = freq[i] != 0;
        for (int left = used; left > 1; left--) {
            int a = -1, b = -1;
            for (int i = 0; i < nodes; i++) {
                if (!live[i]) continue;
                if (a < 0 || f[i] < f[a]) { b = a; a = i; }
                else if (b < 0 || f[i] < f[b]) b = i;
            }
            f[nodes] = f[a] + f[b];
            parent[nodes] = -1;
            live[nodes] = 1;
            live[a] = live[b] = 0;
            parent[a] = parent[b] = nodes;
            nodes++;
        }
        int maxl = 0;
        for (int i = 0; i < ns; i++) {
            if (!freq[i]) continue;
            int d = 0;
            for (int p = i; parent[p] >= 0; p = parent[p]) d++;
            len[i] = (unsigned char)d;
            if (d > maxl) maxl = d;
        }
        if (maxl <= 16) return;
        scale++;                               /* flatten the counts and try again */
    }
}

static void make_code(int ns, const unsigned char *len, unsigned short *code)
{
    unsigned count[18] = { 0 }, start[18] = { 0 };
    for (int i = 0; i < ns; i++) count[len[i]]++;
    count[0] = 0;
    for (int i = 1; i <= 16; i++) start[i + 1] = (start[i] + count[i]) << 1;
    for (int i = 0; i < ns; i++) code[i] = len[i] ? (unsigned short)start[len[i]]++ : 0;
}

static int only_symbol(int ns, const unsigned *freq)   /* the one used symbol, -1 for none, -2 for more */
{
    int s = -1;
    for (int i = 0; i < ns; i++) if (freq[i]) { if (s >= 0) return -2; s = i; }
    return s;
}

/* ---------------------------------------------------------------- one block */
static unsigned short bc[BLOCK], bp[BLOCK];   /* codes, and position (distance - 1) of each match */
static int bn;
static unsigned cfreq[NC], pfreq[NP], tfreq[NT];
static unsigned char clen[NC], ptlen[NC];
static unsigned short ccode[NC], ptcode[NC];

static void put_code(int k, const unsigned char *len, const unsigned short *code) { putbits(len[k], code[k]); }

static int cn(void) { int k = NC; while (k > 0 && clen[k - 1] == 0) k--; return k; }

static void count_t_freq(void)
{
    memset(tfreq, 0, sizeof tfreq);
    int k = cn();
    for (int i = 0; i < k; ) {
        int l = clen[i++];
        if (l == 0) {
            int c = 1;
            while (i < k && clen[i] == 0) { i++; c++; }
            if (c <= 2) tfreq[0] += (unsigned)c;
            else if (c <= 18) tfreq[1]++;
            else if (c == 19) { tfreq[0]++; tfreq[1]++; }
            else tfreq[2]++;
        } else tfreq[l + 2]++;
    }
}

static void write_pt_len(int k, int nbit, int special)
{
    while (k > 0 && ptlen[k - 1] == 0) k--;
    putbits(nbit, (unsigned)k);
    for (int i = 0; i < k; ) {
        int l = ptlen[i++];
        if (l <= 6) putbits(3, (unsigned)l);
        else putbits(l - 3, (1u << (l - 3)) - 2);
        if (i == special) {
            while (i < 6 && ptlen[i] == 0) i++;
            putbits(2, (unsigned)((i - 3) & 3));
        }
    }
}

static void write_c_len(void)
{
    int k = cn();
    putbits(CBIT, (unsigned)k);
    for (int i = 0; i < k; ) {
        int l = clen[i++];
        if (l == 0) {
            int c = 1;
            while (i < k && clen[i] == 0) { i++; c++; }
            if (c <= 2) for (int j = 0; j < c; j++) put_code(0, ptlen, ptcode);
            else if (c <= 18) { put_code(1, ptlen, ptcode); putbits(4, (unsigned)(c - 3)); }
            else if (c == 19) { put_code(0, ptlen, ptcode); put_code(1, ptlen, ptcode); putbits(4, 15); }
            else { put_code(2, ptlen, ptcode); putbits(CBIT, (unsigned)(c - 20)); }
        } else put_code(l + 2, ptlen, ptcode);
    }
}

static int pcode_of(unsigned d) { int c = 0; while (d) { d >>= 1; c++; } return c; }

static void send_block(void)
{
    if (!bn) return;
    memset(cfreq, 0, sizeof cfreq);
    memset(pfreq, 0, sizeof pfreq);
    for (int i = 0, j = 0; i < bn; i++) {
        cfreq[bc[i]]++;
        if (bc[i] >= 256) pfreq[pcode_of(bp[j++])]++;
    }
    putbits(16, (unsigned)bn);
    int one = only_symbol(NC, cfreq);
    if (one == -2) {
        make_len(NC, cfreq, clen);
        make_code(NC, clen, ccode);
        count_t_freq();
        int t = only_symbol(NT, tfreq);
        if (t == -2) {
            make_len(NT, tfreq, ptlen);
            make_code(NT, ptlen, ptcode);
            write_pt_len(NT, TBIT, 3);
        } else {
            memset(ptlen, 0, sizeof ptlen);
            putbits(TBIT, 0); putbits(TBIT, (unsigned)t);
        }
        write_c_len();
    } else {
        memset(clen, 0, sizeof clen);
        putbits(TBIT, 0); putbits(TBIT, 0);
        putbits(CBIT, 0); putbits(CBIT, (unsigned)one);
    }
    int p = only_symbol(NP, pfreq);
    if (p == -2) {
        make_len(NP, pfreq, ptlen);
        make_code(NP, ptlen, ptcode);
        write_pt_len(NP, PBIT, -1);
    } else {
        memset(ptlen, 0, sizeof ptlen);
        putbits(PBIT, 0); putbits(PBIT, (unsigned)(p < 0 ? 0 : p));
    }
    for (int i = 0, j = 0; i < bn; i++) {
        put_code(bc[i], clen, ccode);
        if (bc[i] >= 256) {
            unsigned d = bp[j++];
            int c = pcode_of(d);
            put_code(c, ptlen, ptcode);
            if (c > 1) putbits(c - 1, d & ((1u << (c - 1)) - 1));
        }
    }
    bn = 0;
}

static int pn;   /* matches in the block so far (index into bp) */
static void out_char(int c) { bc[bn++] = (unsigned short)c; if (bn == BLOCK) { send_block(); pn = 0; } }
static void out_match(int len, unsigned dist)
{
    bp[pn++] = (unsigned short)(dist - 1);
    out_char(len + 256 - THRESHOLD);
}

/* ---------------------------------------------------------------- LZ77 with hash chains */
static int *head, *prev;
static unsigned hash3(size_t i) { return ((unsigned)in[i] << 10 ^ (unsigned)in[i + 1] << 5 ^ in[i + 2]) & ((1u << HBITS) - 1); }
static void insert(size_t i) { if (i + 2 < n) { unsigned h = hash3(i); prev[i] = head[h]; head[h] = (int)i; } }

static int longest(size_t i, unsigned *dist)
{
    if (i + THRESHOLD > n) return 0;
    int best = 0, tries = CHAIN;
    size_t lim = n - i < MAXMATCH ? n - i : MAXMATCH;
    for (int c = head[hash3(i)]; c >= 0 && tries--; c = prev[c]) {
        size_t d = i - (size_t)c;
        if (d >= DICSIZ) break;
        if (in[c + best] != in[i + best]) continue;
        size_t l = 0;
        while (l < lim && in[c + l] == in[i + l]) l++;
        if ((int)l > best) { best = (int)l; *dist = (unsigned)d; if (l == lim) break; }
    }
    return best >= THRESHOLD ? best : 0;
}

int main(void)
{
    size_t cap = 1 << 20;
    in = malloc(cap);
    for (size_t r; in && (r = fread(in + n, 1, cap - n, stdin)) > 0; ) {
        n += r;
        if (n == cap) in = realloc(in, cap *= 2);
    }
    if (!in) { fprintf(stderr, "lh5enc: out of memory\n"); return 1; }
    head = malloc(sizeof *head << HBITS);
    prev = malloc(sizeof *prev * (n + 1));
    if (!head || !prev) { fprintf(stderr, "lh5enc: out of memory\n"); return 1; }
    for (size_t i = 0; i < (size_t)1 << HBITS; i++) head[i] = -1;
    size_t i = 0;
    unsigned d = 0;
    int len = longest(i, &d);
    while (i < n) {
        if (len) {
            /* one step lazy: a longer match at the next byte wins over this one */
            unsigned d2 = 0;
            insert(i);
            int len2 = len < MAXMATCH ? longest(i + 1, &d2) : 0;
            if (len2 > len) { out_char(in[i]); i++; len = len2; d = d2; continue; }
            out_match(len, d);
            for (int k = 1; k < len; k++) insert(i + (size_t)k);
            i += (size_t)len;
        } else {
            out_char(in[i]);
            insert(i);
            i++;
        }
        len = i < n ? longest(i, &d) : 0;
    }
    send_block();
    flushbits();
    return fflush(stdout) ? 1 : 0;
}
