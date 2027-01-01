/* glue.c - the app/oc_diff.h interface, unchanged, on top of the Blood library (spike s16).
 *
 * oc_diff_parse keeps the C contract: the text ends at the first NUL byte (strdup).
 * oc_diff_text takes a length and keeps NUL bytes. The text copy, the row and pair
 * arrays and the oc_diff struct are allocated here; Blood only fills the arrays.
 * A Blood trap (a write past the end of an array, which cannot happen with the sizes
 * below but would mean a bug in bd.blood) returns NULL, as the C returns NULL on OOM. */
#include "oc_diff.h"
#include "ocb.h"
#include "ocb_lock.h"
#include <stdlib.h>
#include <string.h>

typedef int64_t (*bd_call)(const uint8_t *, size_t, bd_BdLine *, size_t,
                           bd_BdPair *, size_t, bd_BdSummary *);

void oc_diff_free(oc_diff *d)
{
    if (!d) return;
    free(d->lines);
    free(d->pairs);
    free(d->buf);
    free(d);
}

/* One row per input line at most, so the input line count sizes the arrays. */
static long count_lines(const char *buf, size_t len)
{
    long n = 0;
    for (const char *q = buf, *e = buf + len; q < e && (q = memchr(q, '\n', (size_t)(e - q))); q++) n++;
    if (len > 0 && buf[len - 1] != '\n') n++;
    return n;
}

static oc_diff *run(const uint8_t *buf, size_t len, int plain, bd_call call)
{
    long nlines = count_lines((const char *)buf, len);
    bd_BdLine *bl = nlines > 0 ? calloc((size_t)nlines, sizeof *bl) : NULL;
    bd_BdPair *bp = malloc((size_t)(nlines + 1) * sizeof *bp);
    if ((nlines > 0 && !bl) || !bp) { free(bl); free(bp); return NULL; }
    bd_BdSummary sum = { 0, 0, 0, 0 };
    /* One lock for every Blood call (ocb_lock.h): taken just before the call, trap code read
     * while still holding it, released before anything else runs - no callback, malloc or
     * realloc under the lock. */
    ocb_enter();
    int64_t r = call(buf, len, bl, (size_t)nlines, bp, (size_t)(nlines + 1), &sum);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0 || r != (int64_t)sum.n) {
        free(bl); free(bp); return NULL;
    }
    oc_diff *d = calloc(1, sizeof *d);
    if (!d) { free(bl); free(bp); return NULL; }
    char *b = malloc(len + 1);
    if (!b) { free(d); free(bl); free(bp); return NULL; }
    if (len) memcpy(b, buf, len);
    b[len] = 0;
    d->buf = b;
    d->plain = plain;
    d->n = sum.n;
    d->np = sum.np;
    d->adds = sum.adds;
    d->dels = sum.dels;
    if (sum.n > 0) {
        d->lines = calloc((size_t)sum.n, sizeof *d->lines);
        if (!d->lines) goto fail;
        for (int i = 0; i < sum.n; i++) {
            d->lines[i].kind = (char)bl[i].kind;
            d->lines[i].old_no = bl[i].old_no;
            d->lines[i].new_no = bl[i].new_no;
            d->lines[i].len = bl[i].len;
            d->lines[i].text = b + bl[i].off;
        }
    }
    d->pairs = malloc(((size_t)sum.n + 1) * sizeof *d->pairs);
    if (!d->pairs) goto fail;
    for (int i = 0; i < sum.np; i++) {
        d->pairs[i].left = bp[i].left;
        d->pairs[i].right = bp[i].right;
    }
    free(bl);
    free(bp);
    return d;
fail:
    oc_diff_free(d);
    free(bl);
    free(bp);
    return NULL;
}

oc_diff *oc_diff_parse(const char *patch)
{
    /* strdup semantics: the text ends at the first NUL byte. */
    size_t len = patch ? strlen(patch) : 0;
    return run((const uint8_t *)patch, len, 0, bd_parse);
}

oc_diff *oc_diff_text(const char *text, size_t len)
{
    return run((const uint8_t *)text, len, 1, bd_text);
}
