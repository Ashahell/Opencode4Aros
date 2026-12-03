/* cs.h - UTF-8 <-> the system codeset through codesets.library (ASCII with '?' without it).
 * Results are malloc'd (free()), so callers never mix allocators. */
#ifndef OC_CS_H
#define OC_CS_H
#include <exec/types.h>

extern struct Library *CodesetsBase;

void  cs_open(void);
void  cs_close(void);
char *cs_to_local(const char *utf8, long len);   /* len < 0: strlen; a split tail is dropped */
char *cs_to_utf8(const char *local);
#endif
