/* oc_diff.h - a unified patch (FileDiff.Info.patch) as rows to draw, unified or side by side.
 * No UI. File headers ("Index:", "===", "---", "+++") are skipped; hunk headers stay as rows.
 *
 *   oc_diff *d = oc_diff_parse(patch);
 *   for (int i = 0; i < d->n; i++) d->lines[i] ...        // unified
 *   for (int i = 0; i < d->np; i++) d->pairs[i] ...        // side by side
 *   oc_diff_free(d);
 *
 * Plain text can be shown the same way: oc_diff_text() makes every line a context row. */
#ifndef OC_DIFF_H
#define OC_DIFF_H

#include <stddef.h>

enum { OC_DIFF_SAME = ' ', OC_DIFF_ADD = '+', OC_DIFF_DEL = '-', OC_DIFF_HUNK = '@', OC_DIFF_NOTE = '\\' };

typedef struct oc_diff_line {
    char kind;                  /* OC_DIFF_* */
    int old_no, new_no;         /* 1-based line numbers; 0 where the side has none */
    const char *text;           /* into the copy the diff owns; not 0-terminated */
    int len;
} oc_diff_line;

/* side by side: indexes into lines, -1 for an empty cell; a hunk or note row has left == right */
typedef struct oc_diff_pair { int left, right; } oc_diff_pair;

typedef struct oc_diff {
    oc_diff_line *lines;
    int n;
    oc_diff_pair *pairs;
    int np;
    int adds, dels;
    int plain;                  /* from oc_diff_text: one line number is enough */
    char *buf;
} oc_diff;

oc_diff *oc_diff_parse(const char *patch);
/* Every line of text as a context row numbered on both sides (a file view). */
oc_diff *oc_diff_text(const char *text, size_t len);
void     oc_diff_free(oc_diff *d);

#endif
