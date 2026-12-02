/* open muimaster.library by hand after main has logged, to see whether OpenLibrary itself fails */
#include <proto/exec.h>
#include <stdio.h>
int main(int argc, char **argv)
{
    const char *name = argc > 2 ? argv[2] : "muimaster.library";
    FILE *f = fopen(argc > 1 ? argv[1] : "RAM:bo.log", "w");
    if (f) { fprintf(f, "main ok, opening %s\n", name); fflush(f); }
    struct Library *b = OpenLibrary(name, 0);
    if (f) { fprintf(f, "opened %p v%d.%d\n", (void *)b, b ? b->lib_Version : 0, b ? b->lib_Revision : 0); fflush(f); }
    if (b) CloseLibrary(b);
    if (f) { fprintf(f, "closed\n"); fclose(f); }
    return 0;
}
