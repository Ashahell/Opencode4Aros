/* difftest.c - compare app/oc_diff.c (compiled as ref_diff_*) with the Blood twin
 * behind glue.c (spike s16). Every field of every row and pair, n, np, adds, dels,
 * plain and the text bytes must match.
 *
 * Inputs: every file of the committed fuzz corpus, the texts of tests/unit/test_diff.c,
 * and 100000 patches generated from a fixed seed (valid patches, plus lines dropped,
 * swapped, cut, '\r', empty lines and odd headers).
 *
 * Numbers too big for an int are undefined in C: they are kept out of the comparison
 * and run through a separate pass that only checks the Blood side finishes and says
 * what it returned.
 *
 * usage: difftest [corpus-dir]   (default tests/fuzz/corpus/diff) */
#include "oc_diff.h"
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

oc_diff *ref_diff_parse(const char *patch);
oc_diff *ref_diff_text(const char *text, size_t len);
void ref_diff_free(oc_diff *d);

#define GEN_PATCHES 100000
#define SEED 0x5EED2026ULL
#define MAX_REPORT 20
#define MAXLINES 1024

static long compared, diffs, reported;

static uint64_t rng;
static uint64_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return rng;
}
static uint32_t rnd_below(uint32_t n) { return n ? (uint32_t)(rnd() % n) : 0; }

static void report(const char *what, const char *input, size_t len, const char *detail)
{
    diffs++;
    if (reported >= MAX_REPORT) return;
    reported++;
    printf("DIFF #%ld %s: %s\n  input (%zu bytes): ", diffs, what, detail, len);
    size_t show = len < 160 ? len : 160;
    for (size_t i = 0; i < show; i++) {
        unsigned char c = (unsigned char)input[i];
        putchar(c >= 32 && c < 127 ? c : '.');
    }
    if (len > show) printf("...");
    putchar('\n');
}

/* One input, one mode: run both implementations and compare everything. */
static void cmp_one(const char *what, const char *input, size_t len, int is_text)
{
    oc_diff *a, *b;
    compared++;
    if (is_text) { a = ref_diff_text(input, len); b = oc_diff_text(input, len); }
    else { a = ref_diff_parse(input); b = oc_diff_parse(input); }
    if (!a && !b) goto fre;
    if (!a || !b) {
        report(what, input, len, !a ? "the C ref returned NULL" : "the Blood glue returned NULL (a trap?)");
        goto fre;
    }
    if (a->n != b->n) { report(what, input, len, "n differs"); goto fre; }
    if (a->np != b->np) { report(what, input, len, "np differs"); goto fre; }
    if (a->adds != b->adds) { report(what, input, len, "adds differ"); goto fre; }
    if (a->dels != b->dels) { report(what, input, len, "dels differ"); goto fre; }
    if (a->plain != b->plain) { report(what, input, len, "plain differs"); goto fre; }
    for (int i = 0; i < a->n; i++) {
        const oc_diff_line *x = &a->lines[i], *y = &b->lines[i];
        if (x->kind != y->kind) { report(what, input, len, "row kind differs"); goto fre; }
        if (x->old_no != y->old_no) { report(what, input, len, "row old_no differs"); goto fre; }
        if (x->new_no != y->new_no) { report(what, input, len, "row new_no differs"); goto fre; }
        if (x->len != y->len) { report(what, input, len, "row len differs"); goto fre; }
        if (x->len && memcmp(x->text, y->text, (size_t)x->len)) {
            report(what, input, len, "row text differs"); goto fre;
        }
    }
    for (int i = 0; i < a->np; i++) {
        if (a->pairs[i].left != b->pairs[i].left || a->pairs[i].right != b->pairs[i].right) {
            report(what, input, len, "pair differs"); goto fre;
        }
    }
fre:
    ref_diff_free(a);
    oc_diff_free(b);
}

/* ---------------------------------------------------------------- generators */

static char gbuf[1 << 16];

/* A valid patch: optional file headers, then hunks of context, deletions, additions,
 * all numbers small enough for an int. */
static size_t gen_patch(void)
{
    char *b = gbuf;
    size_t p = 0;
    if (rnd() & 1) {
        p += (size_t)snprintf(b + p, sizeof gbuf - p, "Index: file%u\n", rnd_below(100));
        p += (size_t)snprintf(b + p, sizeof gbuf - p, "===================================================================\n");
        p += (size_t)snprintf(b + p, sizeof gbuf - p, "--- file%u\n", rnd_below(100));
        p += (size_t)snprintf(b + p, sizeof gbuf - p, "+++ file%u\n", rnd_below(100));
    }
    unsigned hunks = 1 + rnd_below(3);
    unsigned o = 1 + rnd_below(100), n = 1 + rnd_below(100);
    for (unsigned h = 0; h < hunks; h++) {
        unsigned ctx = rnd_below(4), del = rnd_below(4), add = rnd_below(4);
        p += (size_t)snprintf(b + p, sizeof gbuf - p, "@@ -%u,%u +%u,%u @@\n",
                              o, ctx + del, n, ctx + add);
        for (unsigned i = 0; i < ctx; i++)
            p += (size_t)snprintf(b + p, sizeof gbuf - p, " context line %u.%u\n", h, i), o++, n++;
        for (unsigned i = 0; i < del; i++)
            p += (size_t)snprintf(b + p, sizeof gbuf - p, "-deleted %u.%u\n", h, i), o++;
        for (unsigned i = 0; i < add; i++)
            p += (size_t)snprintf(b + p, sizeof gbuf - p, "+added %u.%u\n", h, i), n++;
        if (del && (rnd() & 1))
            p += (size_t)snprintf(b + p, sizeof gbuf - p, "\\ No newline at end of file\n");
        o += rnd_below(50); n += rnd_below(50);
    }
    return p;
}

/* Break a patch: drop, swap, cut, '\r', empty lines, odd headers. */
static void mutate(size_t *plen)
{
    static size_t starts[MAXLINES], lens[MAXLINES];
    static int hasnl[MAXLINES], crs[MAXLINES];
    static const char *itext[MAXLINES];
    static size_t ilen[MAXLINES];
    static char tmp[1 << 16];
    char *b = gbuf;
    size_t len = *plen, nl = 0, i = 0;
    while (i < len && nl < MAXLINES) {
        starts[nl] = i;
        size_t j = i;
        while (j < len && b[j] != '\n') j++;
        lens[nl] = j - i;
        hasnl[nl] = j < len;
        crs[nl] = 0;
        itext[nl] = NULL;
        nl++;
        i = j < len ? j + 1 : j;
    }
    if (nl == 0) return;
    unsigned ops = 1 + rnd_below(3);
    for (unsigned op = 0; op < ops && nl > 0; op++) {
        uint32_t c = rnd_below(8);
        size_t k = rnd_below((uint32_t)nl);
        if (c == 0 && nl > 1) {                     /* drop a line */
            for (size_t t = k; t + 1 < nl; t++) {
                starts[t] = starts[t + 1]; lens[t] = lens[t + 1];
                hasnl[t] = hasnl[t + 1]; crs[t] = crs[t + 1];
                itext[t] = itext[t + 1]; ilen[t] = ilen[t + 1];
            }
            nl--;
        } else if (c == 1 && nl > 1) {              /* swap two adjacent lines */
            size_t k2 = k ? k - 1 : 0;
            size_t s = starts[k]; size_t l = lens[k]; int hn = hasnl[k], cr = crs[k];
            const char *it = itext[k]; size_t il = ilen[k];
            starts[k] = starts[k2]; lens[k] = lens[k2]; hasnl[k] = hasnl[k2]; crs[k] = crs[k2];
            itext[k] = itext[k2]; ilen[k] = ilen[k2];
            starts[k2] = s; lens[k2] = l; hasnl[k2] = hn; crs[k2] = cr;
            itext[k2] = it; ilen[k2] = il;
        } else if (c == 2) {                        /* one more '\r' at the end */
            crs[k] = 1;
        } else if (c == 3 && lens[k] > 0 && !itext[k]) {  /* an odd first character */
            static const char odd[] = "@-+ \\x\tI=d\n";
            b[starts[k]] = odd[rnd_below(sizeof odd - 1)];
        } else if (c == 4) {                        /* an empty line */
            for (size_t t = nl; t > k; t--) {
                starts[t] = starts[t - 1]; lens[t] = lens[t - 1];
                hasnl[t] = hasnl[t - 1]; crs[t] = crs[t - 1];
                itext[t] = itext[t - 1]; ilen[t] = ilen[t - 1];
            }
            starts[k] = 0; lens[k] = 0; hasnl[k] = 1; crs[k] = 0; itext[k] = NULL; ilen[k] = 0;
            nl++;
        } else if (c == 5) {                        /* an odd header line */
            static const char *heads[] = { "@@", "@@ -x +y", "@@ - + @@", "--- ", "+++",
                                           "diff --git a/x b/x", "index 1..2 100644",
                                           "@@ -0,0 +1 @@", "@@ - -1 +2 @@" };
            const char *h = heads[rnd_below(sizeof heads / sizeof *heads)];
            for (size_t t = nl; t > k; t--) {
                starts[t] = starts[t - 1]; lens[t] = lens[t - 1];
                hasnl[t] = hasnl[t - 1]; crs[t] = crs[t - 1];
                itext[t] = itext[t - 1]; ilen[t] = ilen[t - 1];
            }
            starts[k] = 0; lens[k] = 0; hasnl[k] = 1; crs[k] = 0;
            itext[k] = h; ilen[k] = strlen(h);
            nl++;
        } else if (c == 6) {                        /* cut at a random byte */
            len = rnd_below((uint32_t)len + 1);
            break;
        } else if (nl > 1) {                        /* drop the last line */
            nl--;
        }
    }
    /* Rebuild: original lines are clamped to the (possibly cut) length, inserted
     * lines and the added '\r' are appended as they stand. */
    size_t p = 0;
    for (size_t t = 0; t < nl; t++) {
        int has_nl;
        if (itext[t]) {
            if (p + ilen[t] + 2 >= sizeof tmp) break;
            memcpy(tmp + p, itext[t], ilen[t]); p += ilen[t];
            has_nl = hasnl[t];
        } else {
            size_t s = starts[t];
            if (s >= len) break;
            size_t e = s + lens[t] < len ? s + lens[t] : len;
            if (p + (e - s) + 2 >= sizeof tmp) break;
            memcpy(tmp + p, b + s, e - s); p += e - s;
            has_nl = s + lens[t] < len;
        }
        if (crs[t] && p + 1 < sizeof tmp) tmp[p++] = '\r';
        if (has_nl && p + 1 < sizeof tmp) tmp[p++] = '\n';
    }
    if (p < sizeof tmp) { memcpy(b, tmp, p); b[p] = 0; *plen = p; }
}

/* ---------------------------------------------------------------- corpus */

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static long run_corpus(const char *dir)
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
        buf[n > 0 ? n : 0] = 0;
        cmp_one("corpus parse", buf, (size_t)(n > 0 ? n : 0), 0);
        cmp_one("corpus text", buf, (size_t)(n > 0 ? n : 0), 1);
        free(buf); free(names[i]);
    }
    free(names);
    return (long)nn;
}

/* ---------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    const char *corpus = argc > 1 ? argv[1] : "tests/fuzz/corpus/diff";
    rng = SEED;

    long nfiles = run_corpus(corpus);

    /* the texts of tests/unit/test_diff.c, verbatim */
    static const char *p1 =
        "Index: src/a.c\n"
        "===================================================================\n"
        "--- src/a.c\t\n"
        "+++ src/a.c\t\n"
        "@@ -1,4 +1,5 @@\n"
        " #include <stdio.h>\n"
        "-int main()\n"
        "-{\n"
        "+int main(void)\n"
        "+{\n"
        "+    puts(\"hi\");\n"
        " }\n"
        "@@ -10,2 +11,1 @@\n"
        " x\n"
        "-y\n"
        "\\ No newline at end of file\n";
    static const char *p2 = "diff --git a/x b/x\nindex 1..2 100644\n--- a/x\n+++ b/x\n@@ -1 +1 @@\n-a\r\n+b\r\n"
                      "diff --git a/y b/y\n--- a/y\n+++ b/y\n@@ -0,0 +1 @@\n+new\n";
    cmp_one("test_diff text", p1, strlen(p1), 0);
    cmp_one("test_diff text", p2, strlen(p2), 0);
    cmp_one("test_diff text", "", 0, 0);
    cmp_one("test_diff NULL", "", 0, 0);
    { oc_diff *a = ref_diff_parse(NULL), *b = oc_diff_parse(NULL); compared++;
      if ((!a || a->n != 0) || (!b || b->n != 0)) report("test_diff NULL", "", 0, "NULL patch gave rows");
      ref_diff_free(a); oc_diff_free(b); }
    cmp_one("test_diff text", "one\ntwo\n\nfour", 13, 1);
    cmp_one("test_diff text", "a\n", 2, 1);

    /* generated patches: a quarter stay valid, the rest get 1-3 mutations */
    for (long g = 0; g < GEN_PATCHES; g++) {
        size_t len = gen_patch();
        if (rnd() & 3) mutate(&len);
        cmp_one("generated parse", gbuf, len, 0);
        if ((g % 100) == 0) cmp_one("generated text", gbuf, len, 1);
        if ((g % 20000) == 19999) printf("difftest: %ld generated patches done\n", g + 1);
    }

    /* Numbers too big for an int: undefined in C, kept out of the comparison. The
     * Blood side must finish (no trap, no loop) and says what it returns. */
    static const char *huge[] = {
        "@@ -99999999999999999999 +1 @@\n-x\n",
        "@@ -2147483648 +1 @@\n-x\n",
        "@@ -9223372036854775807 +1 @@\n-x\n",
        "@@ -9999999999999999999999999999 +1 @@\n-x\n",
        "@@ - +99999999999999999999 @@\n-x\n",
    };
    printf("difftest: huge numbers (not compared, the C is undefined there):\n");
    for (unsigned h = 0; h < sizeof huge / sizeof *huge; h++) {
        char label[64];
        snprintf(label, sizeof label, "%.*s", (int)strcspn(huge[h], "\n"), huge[h]);
        oc_diff *d = oc_diff_parse(huge[h]);
        if (!d) { printf("  %-40s -> blood glue NULL (trap)\n", label); diffs++; continue; }
        printf("  %-40s -> blood n=%d old_no=%d\n", label, d->n, d->n > 1 ? d->lines[1].old_no : 0);
        oc_diff_free(d);
        oc_diff *r = ref_diff_parse(huge[h]);
        if (r) { printf("  %-40s -> C     n=%d old_no=%d\n", "", r->n, r->n > 1 ? r->lines[1].old_no : 0);
                 ref_diff_free(r); }
    }

    printf("difftest: %s: %ld inputs compared, %ld difference(s)\n",
           diffs ? "FAIL" : "PASS", compared, diffs);
    printf("difftest:   %ld corpus files (parse and text) + test_diff texts + %ld generated patches"
           " (+ %ld of them as text), seed %llX\n",
           nfiles, (long)GEN_PATCHES, (long)GEN_PATCHES / 100, (unsigned long long)SEED);
    return diffs ? 1 : 0;
}