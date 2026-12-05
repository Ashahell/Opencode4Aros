/* ocspawn - start a program in the background with its own CLI, for long unattended runs.
 *   ocspawn OUT/A,STACK/K/N,PROGRAM/A,ARGS/F
 * The spike agent waits for every command it starts (and gives up after about 900 s on the
 * Dell), and C:Run on the Dell gives the new process no CLI, so a C program's startup takes it
 * for a Workbench start and waits for a message that never comes. ocspawn loads PROGRAM and
 * starts it with CreateNewProc and NP_Cli, its output to the file OUT, input from NIL:, and
 * PROGDIR: set to the program's folder. It prints "ocspawn: started PROGRAM" and returns. */
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    IPTR args[4] = { 0 };
    struct RDArgs *rda = ReadArgs((CONST_STRPTR)"OUT/A,STACK/K/N,PROGRAM/A,ARGS/F", (SIPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), (CONST_STRPTR)"ocspawn"); return 20; }
    const char *out = (const char *)args[0], *prog = (const char *)args[2];
    const char *rest = args[3] ? (const char *)args[3] : "";
    LONG stack = args[1] ? *(LONG *)args[1] : 262144;
    /* The child may read these after ocspawn has exited and its memory is gone, so they live
     * in memory of their own that is never freed (a few hundred bytes per start). */
    size_t ll = strlen(rest) + 2, nl = strlen((const char *)FilePart((CONST_STRPTR)prog)) + 1;
    char *line = AllocVec(ll, MEMF_PUBLIC), *name = AllocVec(nl, MEMF_PUBLIC);
    if (!line || !name) { printf("ocspawn: no memory\n"); FreeArgs(rda); return 20; }
    snprintf(line, ll, "%s\n", rest);                /* ReadArgs in the child wants the newline */
    memcpy(name, FilePart((CONST_STRPTR)prog), nl);
    int rc = 20;
    BPTR seg = LoadSeg((CONST_STRPTR)prog);
    if (!seg) { PrintFault(IoErr(), (STRPTR)prog); goto done; }
    BPTR lock = Lock((CONST_STRPTR)prog, SHARED_LOCK);
    BPTR home = lock ? ParentDir(lock) : BNULL;
    if (lock) UnLock(lock);
    BPTR fo = Open((CONST_STRPTR)out, MODE_NEWFILE);
    BPTR fi = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    if (!fo || !fi) {
        printf("ocspawn: cannot open %s\n", fo ? "NIL:" : out);
        if (fo) Close(fo);
        if (fi) Close(fi);
        if (home) UnLock(home);
        UnLoadSeg(seg);
        goto done;
    }
    struct Process *p = CreateNewProcTags(
        NP_Seglist, (IPTR)seg, NP_FreeSeglist, TRUE,
        NP_Name, (IPTR)name, NP_CommandName, (IPTR)name,
        NP_Cli, TRUE, NP_Arguments, (IPTR)line,
        NP_Input, (IPTR)fi, NP_CloseInput, TRUE,
        NP_Output, (IPTR)fo, NP_CloseOutput, TRUE,
        NP_HomeDir, (IPTR)home,
        NP_StackSize, stack, TAG_DONE);
    if (!p) {
        printf("ocspawn: cannot start %s\n", prog);
        Close(fo); Close(fi);
        if (home) UnLock(home);
        UnLoadSeg(seg);
        goto done;
    }
    printf("ocspawn: started %s\n", prog);
    rc = 0;
done:
    FreeArgs(rda);
    return rc;
}
