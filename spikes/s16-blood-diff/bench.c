/* bench.c - time the C diff (ref_diff_*), the Blood twin through glue.c, and the Blood
 * call alone (preallocated buffers: no glue copy, no glue allocation, no conversion),
 * on the same inputs in one program (spike s16).
 *
 * Patches of 1,000, 10,000 and 100,000 lines in three shapes: mostly context, mostly
 * changes, very long lines (4096 bytes each). Each measurement repeats a mode until at
 * least 200 ms elapsed; 7 measurements per mode; within a measurement the modes take
 * turns going first, so no mode is always first. Prints the median and the minimum per
 * call and the Blood/C ratio, and checks the two results are equal.
 *
 * gettimeofday: the same source builds for AROS. Compile C with -O2. */
#include "oc_diff.h"
#include "bd.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

oc_diff *ref_diff_parse(const char *patch);
void ref_diff_free(oc_diff *d);

#define MEASURES 7
#define MIN_MS 200
#define LONG_LINE 4096
#define MAXLINES 100000

static const long SIZES[] = { 1000, 10000, 100000 };
#define NSIZES 3
static const char *SHAPES[] = { "context", "changes", "long" };
#define NSHAPES 3

enum { MODE_C, MODE_GLUE, MODE_BLOOD, NMODES };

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

/* The patch: nlines content lines in the given shape, one hunk header on top. */
static char *gen_patch(long nlines, const char *shape)
{
    long linelen = strcmp(shape, "long") == 0 ? LONG_LINE + 64 : 96;
    size_t cap = (size_t)(nlines + 1) * (size_t)linelen + 256;
    char *b = malloc(cap);
    if (!b) { printf("bench: out of memory\n"); exit(2); }
    size_t p = (size_t)snprintf(b, cap, "@@ -1,%ld +1,%ld @@\n", nlines, nlines);
    for (long i = 0; i < nlines; i++) {
        if (strcmp(shape, "changes") == 0) {
            if (i & 1) p += (size_t)snprintf(b + p, cap - p, "-old line %ld\n", i);
            else p += (size_t)snprintf(b + p, cap - p, "+new line %ld\n", i);
        } else if (strcmp(shape, "context") == 0) {
            p += (size_t)snprintf(b + p, cap - p, " context line %ld padding padding\n", i);
        } else {
            p += (size_t)snprintf(b + p, cap - p, " ");
            for (long k = 0; k < LONG_LINE - 2; k++) b[p++] = 'x';
            p += (size_t)snprintf(b + p, cap - p, " %ld\n", i);
        }
        if (p + 64 >= cap) { printf("bench: patch buffer too small\n"); exit(2); }
    }
    b[p] = 0;
    return b;
}

/* Preallocated buffers for the Blood-direct mode, sized as the glue sizes them. */
static bd_BdLine *g_bl;
static bd_BdPair *g_bp;
static size_t g_cap;
static bd_BdSummary g_sum;

static void run_once(int mode, const char *patch, size_t plen)
{
    if (mode == MODE_C) {
        oc_diff *d = ref_diff_parse(patch);
        if (!d) { printf("bench: C ref returned NULL\n"); exit(1); }
        ref_diff_free(d);
    } else if (mode == MODE_GLUE) {
        oc_diff *d = oc_diff_parse(patch);
        if (!d) { printf("bench: glue returned NULL (a trap?)\n"); exit(1); }
        oc_diff_free(d);
    } else {
        bd_parse((const uint8_t *)patch, plen, g_bl, g_cap, g_bp, g_cap + 1, &g_sum);
        if (blood_last_trap_code() != 0) { printf("bench: blood trap\n"); exit(1); }
    }
}

/* 7 measurements per mode, each at least MIN_MS; the mode order rotates per
 * measurement. times[mode][m] is the seconds per call. */
static void time_case(const char *patch, size_t plen, double times[NMODES][MEASURES])
{
    for (int m = 0; m < MEASURES; m++) {
        for (int step = 0; step < NMODES; step++) {
            int mode = (m + step) % NMODES;
            long calls = 0;
            double t0 = now_s(), elapsed;
            do {
                run_once(mode, patch, plen);
                calls++;
                elapsed = now_s() - t0;
            } while (elapsed * 1000.0 < MIN_MS);
            times[mode][m] = elapsed / (double)calls;
        }
    }
}

int main(void)
{
    g_cap = (size_t)MAXLINES + 2;
    g_bl = calloc(g_cap, sizeof *g_bl);
    g_bp = malloc((g_cap + 1) * sizeof *g_bp);
    if (!g_bl || !g_bp) { printf("bench: out of memory\n"); return 2; }
    printf("bench: %d measurements per mode, each at least %d ms; build -O2\n", MEASURES, MIN_MS);
    printf("%-7s %-8s | %10s %10s %10s | %8s %8s\n",
           "lines", "shape", "C med ms", "glue med", "blood med", "glue/C med", "glue/C min");
    int fail = 0;
    for (int si = 0; si < NSIZES; si++) {
        for (int hi = 0; hi < NSHAPES; hi++) {
            long nlines = SIZES[si];
            const char *shape = SHAPES[hi];
            char *patch = gen_patch(nlines, shape);
            size_t plen = strlen(patch);
            /* equality check once per case: every field of every row and pair */
            {
                oc_diff *a = ref_diff_parse(patch);
                oc_diff *b = oc_diff_parse(patch);
                if (!a || !b || a->n != b->n || a->np != b->np || a->adds != b->adds ||
                    a->dels != b->dels || a->plain != b->plain) {
                    printf("bench: FAIL equality (n/np/adds/dels/plain) %ld %s\n", nlines, shape);
                    fail = 1;
                } else {
                    for (int i = 0; i < a->n && !fail; i++) {
                        if (a->lines[i].kind != b->lines[i].kind ||
                            a->lines[i].old_no != b->lines[i].old_no ||
                            a->lines[i].new_no != b->lines[i].new_no ||
                            a->lines[i].len != b->lines[i].len ||
                            (a->lines[i].len && memcmp(a->lines[i].text, b->lines[i].text, (size_t)a->lines[i].len))) {
                            printf("bench: FAIL equality row %d %ld %s\n", i, nlines, shape);
                            fail = 1;
                        }
                    }
                    for (int i = 0; i < a->np && !fail; i++) {
                        if (a->pairs[i].left != b->pairs[i].left ||
                            a->pairs[i].right != b->pairs[i].right) {
                            printf("bench: FAIL equality pair %d %ld %s\n", i, nlines, shape);
                            fail = 1;
                        }
                    }
                }
                ref_diff_free(a);
                oc_diff_free(b);
            }
            static double times[NMODES][MEASURES];
            time_case(patch, plen, times);
            double med[NMODES], min[NMODES];
            for (int mode = 0; mode < NMODES; mode++) {
                double tmp[MEASURES];
                for (int m = 0; m < MEASURES; m++) tmp[m] = times[mode][m] * 1000.0;
                qsort(tmp, MEASURES, sizeof tmp[0], cmp_d);
                med[mode] = tmp[MEASURES / 2];
                min[mode] = tmp[0];
            }
            printf("%-7ld %-8s | %10.4f %10.4f %10.4f | %8.2f %8.2f\n",
                   nlines, shape, med[MODE_C], med[MODE_GLUE], med[MODE_BLOOD],
                   med[MODE_GLUE] / med[MODE_C], min[MODE_GLUE] / min[MODE_C]);
            printf("        min ms: C %8.4f  glue %8.4f  blood %8.4f | glue cost (glue-blood med) %8.4f ms\n",
                   min[MODE_C], min[MODE_GLUE], min[MODE_BLOOD], med[MODE_GLUE] - med[MODE_BLOOD]);
            free(patch);
        }
    }
    printf("bench: %s\n", fail ? "FAIL (results differ)" : "ok (results equal everywhere)");
    return fail;
}