/* h2_util.h - the small string tools the Harness² port shares: a growing buffer and the few
 * Python str methods the original leans on (strip, format with {name}, the prompts' tidy). */
#ifndef H2_UTIL_H
#define H2_UTIL_H

#include <stddef.h>

typedef struct h2_sb { char *p; size_t len, cap; } h2_sb;

void  h2_sb_putn(h2_sb *b, const char *s, size_t n);
void  h2_sb_put(h2_sb *b, const char *s);
void  h2_sb_printf(h2_sb *b, const char *fmt, ...);
void  h2_sb_thousands(h2_sb *b, long n);          /* f"{n:,}" */
char *h2_sb_take(h2_sb *b);                       /* the text (malloc'd, never NULL) */

/* str.strip() (Unicode whitespace), malloc'd */
char *h2_strip(const char *s);
/* str.format(**kw) for {name}, {{ and }}: names[i] -> vals[i], n pairs; malloc'd */
char *h2_format(const char *tpl, int n, const char *const *names, const char *const *vals);
/* "\n\n".join(parts) skipping nothing (empty parts give blank runs, as in Python) */
void  h2_join(h2_sb *b, const char *sep, int n, const char *const *parts);
/* prompts._tidy: \n{3,} -> \n\n, strip, + "\n"; takes text (malloc'd) and frees it */
char *h2_tidy(char *text);

#endif
