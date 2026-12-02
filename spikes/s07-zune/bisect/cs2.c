/* codesets bisect 2: every prefix the transcript converts while streaming */
#include <exec/types.h>
#include <libraries/codesets.h>
#include <proto/exec.h>
#include <proto/codesets.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
struct Library *CodesetsBase;
static const char LINE[] = "- UTF-8 is converted per draw: caf\xc3\xa9, na\xc3\xafve, \xc3\xbc" "ber, \xe2\x86\x92 arrow, \xe2\x82\xac euro.";
int main(int argc, char **argv)
{
    int map = argc > 1 ? atoi(argv[1]) : 1;
    FILE *lg = fopen(argc > 2 ? argv[2] : "RAM:cs2.log", "w");
    CodesetsBase = OpenLibrary("codesets.library", 6);
    struct codeset *cs = CodesetsFindA(NULL, NULL);
    for (LONG full = 1; full <= (LONG)strlen(LINE); full++) {
        const char *s = LINE; LONG n = full, k = n;
        while (k > 0 && (s[k - 1] & 0xC0) == 0x80) k--;
        if (k > 0) {
            unsigned char c = (unsigned char)s[k - 1];
            LONG need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
            if (n - (k - 1) < need) n = k - 1;
        }
        fprintf(lg, "prefix %ld -> n %ld ...", (long)full, (long)n); fflush(lg);
        STRPTR r = CodesetsUTF8ToStr(CSA_Source, (IPTR)s, CSA_SourceLen, n, CSA_DestCodeset, (IPTR)cs,
                                     CSA_MapForeignChars, map, TAG_DONE);
        fprintf(lg, " ok '%s'\n", r ? (char *)r : "(null)"); fflush(lg);
        if (r) CodesetsFreeA(r, NULL);
    }
    fprintf(lg, "PASS cs2\n"); fclose(lg);
    CloseLibrary(CodesetsBase);
    return 0;
}
