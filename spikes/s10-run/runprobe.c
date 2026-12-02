/* runprobe.c - what a process started with Run sees before the C startup code runs.
 * No startup files: writes pr_CLI, pr_MsgPort state and the task name to RAM:runprobe.out.
 *   Run >NIL: RAM:oc/runprobe      vs.   RAM:oc/runprobe */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;

__startup int __startup_entry(STRPTR argstr, LONG argsize, struct ExecBase *sb)
{
    (void)argstr; (void)argsize;
    SysBase = sb;
    if (!SysBase) return 20;
    DOSBase = (struct DosLibrary *)OpenLibrary((CONST_STRPTR)"dos.library", 0);
    if (!DOSBase) return 20;
    struct Process *me = (struct Process *)FindTask(NULL);
    struct MsgPort *mp = &me->pr_MsgPort;
    int pending = 0;
    Forbid();
    for (struct Node *n = mp->mp_MsgList.lh_Head; n && n->ln_Succ && pending < 100; n = n->ln_Succ) pending++;
    Permit();
    BPTR fh = Open((CONST_STRPTR)"RAM:runprobe.out", MODE_READWRITE);
    if (fh) {
        Seek(fh, 0, OFFSET_END);
        IPTR a0[] = { (IPTR)me->pr_Task.tc_Node.ln_Name }; VFPrintf(fh, (CONST_STRPTR)"name=%s", (RAWARG)a0);
        IPTR a1[] = { (IPTR)me->pr_CLI };                  VFPrintf(fh, (CONST_STRPTR)" cli=%lx", (RAWARG)a1);
        IPTR a2[] = { (IPTR)me->pr_Task.tc_Node.ln_Type };  VFPrintf(fh, (CONST_STRPTR)" type=%lu", (RAWARG)a2);
        IPTR a3[] = { (IPTR)pending };                      VFPrintf(fh, (CONST_STRPTR)" msgs=%lu", (RAWARG)a3);
        IPTR a4[] = { (IPTR)SysBase->LibNode.lib_Version }; VFPrintf(fh, (CONST_STRPTR)" exec=%lu\n", (RAWARG)a4);
        Close(fh);
    }
    CloseLibrary((struct Library *)DOSBase);
    return 0;
}
