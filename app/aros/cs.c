/* cs.c - see cs.h. */
#include "cs.h"
#include <libraries/codesets.h>
#include <proto/exec.h>
#include <proto/codesets.h>
#include <stdlib.h>
#include <string.h>

struct Library *CodesetsBase;
static struct codeset *sys;

void cs_open(void)
{
    CodesetsBase = OpenLibrary("codesets.library", 6);
    if (CodesetsBase) sys = CodesetsFindA(NULL, NULL);
}

void cs_close(void)
{
    if (CodesetsBase) CloseLibrary(CodesetsBase);
    CodesetsBase = NULL;
    sys = NULL;
}

static char *dup_n(const char *s, size_t n)
{
    char *r = malloc(n + 1);
    if (r) { memcpy(r, s, n); r[n] = 0; }
    return r;
}

#ifdef OC_BLOOD
/* The UTF-8 tail trim is in Blood under OC_BLOOD (blood/bg.blood +
 * glue_gui.c); the codesets calls stay in C. */
long gui_cs_trim(const char *s, long n);
#endif

char *cs_to_local(const char *s, long n)
{
    if (n < 0) n = (long)strlen(s);
#ifdef OC_BLOOD
    /* never hand codesets a split sequence: trim an incomplete tail */
    long tn = gui_cs_trim(s, n);
    if (tn < 0) return NULL;
    n = tn;
#else
    /* never hand codesets a split sequence: trim an incomplete tail */
    long k = n;
    while (k > 0 && (s[k - 1] & 0xC0) == 0x80) k--;
    if (k > 0) {
        unsigned char c = (unsigned char)s[k - 1];
        long need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (n - (k - 1) < need) n = k - 1;
    }
#endif
    if (n <= 0) return dup_n("", 0);
    if (!CodesetsBase || !sys) {
        char *r = malloc((size_t)n + 1);
        long o = 0;
        if (!r) return NULL;
        for (long i = 0; i < n; i++) {
            unsigned char c = (unsigned char)s[i];
            if (c < 0x80) r[o++] = (char)c;
            else if ((c & 0xC0) != 0x80) r[o++] = '?';     /* one '?' per character */
        }
        r[o] = 0;
        return r;
    }
    STRPTR t = CodesetsUTF8ToStr(CSA_Source, (IPTR)s, CSA_SourceLen, n, CSA_DestCodeset, (IPTR)sys,
                                 CSA_MapForeignChars, TRUE, TAG_DONE);
    if (!t) return NULL;
    char *r = dup_n((const char *)t, strlen((const char *)t));
    CodesetsFreeA(t, NULL);
    return r;
}

char *cs_to_utf8(const char *s)
{
    if (!CodesetsBase || !sys) {
        size_t n = strlen(s);
        char *r = dup_n(s, n);
        if (r) for (size_t i = 0; i < n; i++) if ((unsigned char)r[i] > 127) r[i] = '?';
        return r;
    }
    UTF8 *t = CodesetsUTF8Create(CSA_Source, (IPTR)s, CSA_SourceCodeset, (IPTR)sys, TAG_DONE);
    if (!t) return NULL;
    char *r = dup_n((const char *)t, strlen((const char *)t));
    CodesetsFreeA(t, NULL);
    return r;
}
