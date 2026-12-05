/* ocrexx - sends one ARexx command to a port and prints its answer, for testing an ARexx
 * host where no Rexx interpreter is installed.
 *   ocrexx PORT/A,EVERY/K/N,TIMES/K/N,CHECK/K,COMMAND/A/F
 * Prints "rc=N result=TEXT" and returns N (20 when the port is missing). With EVERY it sends
 * COMMAND TIMES times (default 1), EVERY seconds apart, for long runs: each line then starts
 * with "t=Ns", and CHECK (another command, e.g. LASTREPLY) is sent just before each next
 * COMMAND and once at the end, so the answer to the previous one is in the log. */
#include <exec/ports.h>
#include <rexx/storage.h>
#include <rexx/errors.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/rexxsyslib.h>
#include <stdio.h>
#include <string.h>

static int send1(const char *port, const char *cmd, const char *tag)
{
    int rc = 20;
    struct MsgPort *reply = CreateMsgPort();
    struct RexxMsg *rm = reply ? CreateRexxMsg(reply, NULL, NULL) : NULL;
    if (!rm) { printf("%socrexx: no message\n", tag); goto out; }
    rm->rm_Args[0] = (IPTR)CreateArgstring((CONST_STRPTR)cmd, strlen(cmd));
    rm->rm_Action = RXCOMM | RXFF_RESULT;
    Forbid();
    struct MsgPort *to = FindPort((CONST_STRPTR)port);
    if (to) PutMsg(to, &rm->rm_Node);
    Permit();
    if (!to) { printf("%socrexx: no port %s\n", tag, port); goto free; }
    WaitPort(reply);
    GetMsg(reply);
    rc = (int)rm->rm_Result1;
    if (rc == 0 && rm->rm_Result2) {
        printf("%src=0 result=%s\n", tag, (const char *)rm->rm_Result2);
        DeleteArgstring((UBYTE *)rm->rm_Result2);
    } else printf("%src=%d result=\n", tag, rc);
free:
    DeleteArgstring((UBYTE *)rm->rm_Args[0]);
    DeleteRexxMsg(rm);
out:
    if (reply) DeleteMsgPort(reply);
    fflush(stdout);
    return rc;
}

int main(void)
{
    IPTR args[5] = { 0 };
    struct RDArgs *rda = ReadArgs((CONST_STRPTR)"PORT/A,EVERY/K/N,TIMES/K/N,CHECK/K,COMMAND/A/F", (SIPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), (CONST_STRPTR)"ocrexx"); return 20; }
    const char *port = (const char *)args[0], *check = (const char *)args[3], *cmd = (const char *)args[4];
    if (!args[1]) { int rc = send1(port, cmd, ""); FreeArgs(rda); return rc; }
    LONG every = *(LONG *)args[1], times = args[2] ? *(LONG *)args[2] : 1;
    int rc = 0, fails = 0;
    char tag[48];
    for (LONG i = 0; i < times; i++) {
        if (i) {
            for (LONG s = 0; s < every; s++) Delay(50);
            if (check) { snprintf(tag, sizeof tag, "t=%lds check: ", (long)(i * every)); send1(port, check, tag); }
        }
        snprintf(tag, sizeof tag, "t=%lds %ld: ", (long)(i * every), (long)i + 1);
        rc = send1(port, cmd, tag);
        if (rc) fails++;
    }
    if (check) {
        for (LONG s = 0; s < every && s < 300; s++) Delay(50);
        send1(port, check, "end check: ");
    }
    printf("ocrexx: %ld sent, %d failed\n", (long)times, fails);
    FreeArgs(rda);
    return fails ? 5 : 0;
}
