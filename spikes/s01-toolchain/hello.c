#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    struct Library *l = OpenLibrary("utility.library", 0);
    char *p = malloc(64);
    snprintf(p, 64, "ocore hello %s", l ? "ok" : "nolib");
    Printf("%s\n", (IPTR)p);
    printf("stdio %zu\n", strlen(p));
    free(p);
    if (l) CloseLibrary(l);
    return 0;
}
