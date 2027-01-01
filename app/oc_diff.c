/* oc_diff.c - see oc_diff.h. */
#include "oc_diff.h"
#include <stdlib.h>
#include <string.h>

#ifndef OC_BLOOD
static int grow(oc_diff *d, int *cap)
{
    if (d->n < *cap) return 0;
    int nc = *cap ? *cap * 2 : 64;
    oc_diff_line *l = realloc(d->lines, (size_t)nc * sizeof *l);
    if (!l) return -1;
    d->lines = l;
    *cap = nc;
    return 0;
}

static int add(oc_diff *d, int *cap, char kind, int o, int nn, const char *t, int len)
{
    if (grow(d, cap)) return -1;
    if (len && t[len - 1] == '\r') len--;
    d->lines[d->n++] = (oc_diff_line){ kind, o, nn, t, len };
    return 0;
}

/* "@@ -a,b +c,d @@" -> a and c (b and d default to 1) */
static int hunk_start(const char *s, int *o, int *nn)
{
    const char *m = strchr(s, '-'), *p = strchr(s, '+');
    if (!m || !p) return -1;
    *o = atoi(m + 1);
    *nn = atoi(p + 1);
    return 0;
}

static int make_pairs(oc_diff *d)
{
    d->pairs = malloc(((size_t)d->n + 1) * sizeof *d->pairs);
    if (!d->pairs) return -1;
    int i = 0;
    while (i < d->n) {
        char k = d->lines[i].kind;
        if (k == OC_DIFF_DEL || k == OC_DIFF_ADD) {
            /* a block of deletions then additions: put them side by side row by row */
            int ds = i, de = i;
            while (de < d->n && d->lines[de].kind == OC_DIFF_DEL) de++;
            int as = de, ae = de;
            while (ae < d->n && d->lines[ae].kind == OC_DIFF_ADD) ae++;
            int nd = de - ds, na = ae - as, rows = nd > na ? nd : na;
            for (int r = 0; r < rows; r++)
                d->pairs[d->np++] = (oc_diff_pair){ r < nd ? ds + r : -1, r < na ? as + r : -1 };
            i = ae;
            continue;
        }
        d->pairs[d->np++] = (oc_diff_pair){ i, i };
        i++;
    }
    return 0;
}

oc_diff *oc_diff_parse(const char *patch)
{
    oc_diff *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->buf = strdup(patch ? patch : "");
    if (!d->buf) { free(d); return NULL; }
    int cap = 0, o = 0, nn = 0, in_hunk = 0;
    char *p = d->buf;
    while (*p) {
        char *e = strchr(p, '\n');
        int len = e ? (int)(e - p) : (int)strlen(p);
        if (!strncmp(p, "@@", 2)) {
            if (hunk_start(p, &o, &nn) == 0) {
                in_hunk = 1;
                if (add(d, &cap, OC_DIFF_HUNK, 0, 0, p, len)) goto fail;
            }
        } else if (!in_hunk) {
            /* file headers before the first hunk: Index:, ====, ---, +++, diff --git, ... */
        } else if (*p == '+') {
            if (add(d, &cap, OC_DIFF_ADD, 0, nn++, p + 1, len - 1)) goto fail;
            d->adds++;
        } else if (*p == '-') {
            if (!strncmp(p, "--- ", 4) && e && !strncmp(e + 1, "+++ ", 4)) { in_hunk = 0; goto next; }  /* next file */
            if (add(d, &cap, OC_DIFF_DEL, o++, 0, p + 1, len - 1)) goto fail;
            d->dels++;
        } else if (*p == ' ' || len == 0) {
            if (add(d, &cap, OC_DIFF_SAME, o++, nn++, len ? p + 1 : p, len ? len - 1 : 0)) goto fail;
        } else if (*p == '\\') {
            if (add(d, &cap, OC_DIFF_NOTE, 0, 0, p, len)) goto fail;
        } else in_hunk = 0;            /* "Index:" or another header: a new file starts */
    next:
        if (!e) break;
        p = e + 1;
    }
    if (make_pairs(d)) goto fail;
    return d;
fail:
    oc_diff_free(d);
    return NULL;
}

oc_diff *oc_diff_text(const char *text, size_t len)
{
    oc_diff *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->buf = malloc(len + 1);
    if (!d->buf) { free(d); return NULL; }
    d->plain = 1;
    memcpy(d->buf, text, len);
    d->buf[len] = 0;
    int cap = 0, no = 1;
    size_t i = 0;
    while (i < len) {
        size_t s = i;
        while (i < len && d->buf[i] != '\n') i++;
        if (add(d, &cap, OC_DIFF_SAME, no, no, d->buf + s, (int)(i - s))) goto fail;
        no++;
        i++;                       /* past '\n' */
    }
    if (make_pairs(d)) goto fail;
    return d;
fail:
    oc_diff_free(d);
    return NULL;
}

void oc_diff_free(oc_diff *d)
{
    if (!d) return;
    free(d->lines);
    free(d->pairs);
    free(d->buf);
    free(d);
}
#endif /* OC_BLOOD */
