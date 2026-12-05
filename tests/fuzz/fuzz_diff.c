/* fuzz_diff.c - oc_diff_parse (unified patches from the server) and oc_diff_text on arbitrary
 * text; every row and side-by-side pair is checked against the line table. */
#include "oc_diff.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void check(const oc_diff *df)
{
    if (!df) return;
    for (int i = 0; i < df->np; i++) {
        if (df->pairs[i].left >= df->n || df->pairs[i].right >= df->n) abort();
        if (df->pairs[i].left < -1 || df->pairs[i].right < -1) abort();
    }
    volatile char sink = 0;
    for (int i = 0; i < df->n; i++) {
        if (df->lines[i].len < 0) abort();
        for (int k = 0; k < df->lines[i].len; k++) sink ^= df->lines[i].text[k];
    }
    (void)sink;
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    char *s = malloc(n + 1);
    memcpy(s, d, n); s[n] = 0;
    oc_diff *df = oc_diff_parse(s);
    check(df); oc_diff_free(df);
    df = oc_diff_text((const char *)d, n);
    check(df); oc_diff_free(df);
    free(s);
    return 0;
}
