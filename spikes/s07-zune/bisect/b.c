/* startup bisect: which auto-opened library crashes before main on the Dell */
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#ifdef USE_MUI
#include <proto/muimaster.h>
#endif
#ifdef USE_DF
#include <proto/diskfont.h>
#endif
#ifdef USE_GFX
#include <proto/graphics.h>
#include <proto/intuition.h>
#endif
int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "RAM:b.log", "w");
    if (f) { fprintf(f, "main ok\n"); fclose(f); }
    if (argc > 5) {   /* never taken: only forces the auto-open */
#ifdef USE_MUI
        MUI_NewObjectA(NULL, NULL);
#endif
#ifdef USE_DF
        OpenDiskFont(NULL);
#endif
#ifdef USE_GFX
        SetAPen(NULL, 1); OpenWindowTagList(NULL, NULL);
#endif
    }
    return 0;
}
