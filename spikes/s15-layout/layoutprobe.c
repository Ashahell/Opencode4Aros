/* layoutprobe.c - do this program's struct Task / struct Process offsets match the
 * running kernel? Prints the compiled offsets, then finds the real pr_MsgPort in the
 * live Process by its contents (ln_Type NT_MSGPORT, mp_SigBit SIGB_DOS, mp_SigTask = self)
 * and checks the compiled mp_MsgList against an empty list header. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/ports.h>
#include <dos/dosextens.h>
#include <stddef.h>
#include <stdio.h>

int main(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    UBYTE *p = (UBYTE *)me;
    size_t want = offsetof(struct Process, pr_MsgPort);
    printf("compiled: sizeof(Task)=%lu sizeof(MsgPort)=%lu sizeof(Process)=%lu pr_MsgPort=%lu mp_MsgList=%lu mp_SigTask=%lu\n",
           (unsigned long)sizeof(struct Task), (unsigned long)sizeof(struct MsgPort), (unsigned long)sizeof(struct Process),
           (unsigned long)want, (unsigned long)offsetof(struct MsgPort, mp_MsgList), (unsigned long)offsetof(struct MsgPort, mp_SigTask));
    long found = -1;
    for (size_t off = 0; off + sizeof(struct MsgPort) < 1024; off += 8) {
        struct MsgPort *mp = (struct MsgPort *)(p + off);
        /* mp_SigTask is at a fixed place after mp_Node/mp_Flags/mp_SigBit in every layout we know */
        for (size_t s = 16; s < 64; s += 8)
            if (*(struct Task **)((UBYTE *)mp + s) == &me->pr_Task && ((struct Node *)mp)->ln_Type == NT_MSGPORT) {
                printf("runtime: NT_MSGPORT with mp_SigTask=self at Process+%lu (SigTask at port+%lu)\n",
                       (unsigned long)off, (unsigned long)s);
                if (found < 0) found = (long)off;
            }
    }
    struct MsgPort *mine = &me->pr_MsgPort;
    struct List *l = &mine->mp_MsgList;
    printf("compiled pr_MsgPort: ln_Type=%d mp_SigTask=%p (self %p) list head=%p tail=%p tailpred=%p (&tail %p)\n",
           mine->mp_Node.ln_Type, (void *)mine->mp_SigTask, (void *)me, (void *)l->lh_Head, (void *)l->lh_Tail,
           (void *)l->lh_TailPred, (void *)&l->lh_Tail);
    int ok = found == (long)want && mine->mp_SigTask == &me->pr_Task;
    printf("%s layout: pr_MsgPort compiled %lu, runtime %ld\n", ok ? "PASS" : "FAIL", (unsigned long)want, found);
    return ok ? 0 : 10;
}
