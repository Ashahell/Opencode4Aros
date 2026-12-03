/* ocrexx - sends one ARexx command to a port and prints its answer, for testing an ARexx
 * host where no Rexx interpreter is installed.
 *   ocrexx PORT/A,COMMAND/A/F
 * Prints "rc=N result=TEXT" and returns N (20 when the port is missing). */
#include <exec/ports.h>
#include <rexx/storage.h>
#include <rexx/errors.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/rexxsyslib.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    IPTR args[2] = { 0 };
    struct RDArgs *rda = ReadArgs("PORT/A,COMMAND/A/F", args, NULL);
    if (!rda) { PrintFault(IoErr(), "ocrexx"); return 20; }
    const char *port = (const char *)args[0], *cmd = (const char *)args[1];
    int rc = 20;
    struct MsgPort *reply = CreateMsgPort();
    struct RexxMsg *rm = reply ? CreateRexxMsg(reply, NULL, NULL) : NULL;
    if (!rm) { printf("ocrexx: no message\n"); goto out; }
    rm->rm_Args[0] = (IPTR)CreateArgstring(cmd, strlen(cmd));
    rm->rm_Action = RXCOMM | RXFF_RESULT;
    Forbid();
    struct MsgPort *to = FindPort(port);
    if (to) PutMsg(to, &rm->rm_Node);
    Permit();
    if (!to) { printf("ocrexx: no port %s\n", port); goto free; }
    WaitPort(reply);
    GetMsg(reply);
    rc = (int)rm->rm_Result1;
    if (rc == 0 && rm->rm_Result2) {
        printf("rc=0 result=%s\n", (const char *)rm->rm_Result2);
        DeleteArgstring((UBYTE *)rm->rm_Result2);
    } else printf("rc=%d result=\n", rc);
free:
    DeleteArgstring((UBYTE *)rm->rm_Args[0]);
    DeleteRexxMsg(rm);
out:
    if (reply) DeleteMsgPort(reply);
    FreeArgs(rda);
    return rc;
}
