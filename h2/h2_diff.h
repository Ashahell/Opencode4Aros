/* h2_diff.h - difflib.unified_diff(a.splitlines(True), b.splitlines(True), fromfile, tofile),
 * joined, as Harness² writes a pool candidate's harness.diff. */
#ifndef H2_DIFF_H
#define H2_DIFF_H

#include "h2_util.h"

/* appends the diff of two NUL-terminated texts to o (nothing when they are equal) */
void h2_unified_diff(h2_sb *o, const char *a, const char *b, const char *fromfile, const char *tofile);

#endif
