/* codesets bisect: the UTF-8 -> local conversion octranscript does, step by step */
#include <exec/types.h>
#include <libraries/codesets.h>
#include <proto/exec.h>
#include <proto/codesets.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
struct Library *CodesetsBase;
static FILE *lg;
#define MARK(...) do { fprintf(lg, __VA_ARGS__); fputc('\n', lg); fflush(lg); } while (0)
int main(int argc, char **argv)
{
    int mode = argc > 1 ? atoi(argv[1]) : 0;   /* bit0: MapForeignChars, bit1: explicit dest codeset */
    lg = fopen(argc > 2 ? argv[2] : "RAM:cs.log", "w");
    CodesetsBase = OpenLibrary("codesets.library", 6);
    MARK("open %p", (void *)CodesetsBase);
    if (!CodesetsBase) return 20;
    struct codeset *cs = CodesetsFindA(NULL, NULL);
    MARK("default codeset %p %s", (void *)cs, cs ? (char *)cs->name : "-");
    const char *tests[] = { "plain ascii", "caf\xc3\xa9", "na\xc3\xafve \xc3\xbc" "ber", "\xe2\x86\x92 arrow \xe2\x82\xac", "emoji \xf0\x9f\x99\x82" };
    for (int i = 0; i < 5; i++) {
        const char *s = tests[i];
        MARK("convert %d len %d", i, (int)strlen(s));
        STRPTR r;
        if (mode & 2)
            r = CodesetsUTF8ToStr(CSA_Source, (IPTR)s, CSA_SourceLen, strlen(s), CSA_DestCodeset, (IPTR)cs,
                                  CSA_MapForeignChars, (mode & 1) ? TRUE : FALSE, TAG_DONE);
        else
            r = CodesetsUTF8ToStr(CSA_Source, (IPTR)s, CSA_SourceLen, strlen(s),
                                  CSA_MapForeignChars, (mode & 1) ? TRUE : FALSE, TAG_DONE);
        MARK("  -> %p '%s'", (void *)r, r ? (char *)r : "");
        if (r) CodesetsFreeA(r, NULL);
        MARK("  freed");
    }
    CloseLibrary(CodesetsBase);
    MARK("PASS cs mode %d", mode);
    fclose(lg);
    return 0;
}
