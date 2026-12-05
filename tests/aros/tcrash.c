/* tcrash.c - crashes on purpose, to check the crash report (oc_aros_crash.c, Phase 7).
 *   tcrash task|main
 * "task": a NULL write in a task from oc_task_start(); "main": in the main task. Expect
 * "*** tcrash ... crash report" on the serial log and T:tcrash.crash, then the system's
 * "Program failed" requester with the same address. */
#include "oc_sys.h"
#include <stdio.h>
#include <string.h>
#include <proto/dos.h>

static volatile int *nowhere;

__attribute__((noinline)) static void deep_write(int depth)
{
    if (depth > 0) { deep_write(depth - 1); return; }
    *nowhere = 42;                       /* illegal address access */
}

static void crasher(oc_task *self, void *arg)
{
    (void)arg;
    oc_task_ready(self);
    deep_write(3);
}

int main(int argc, char **argv)
{
    oc_crash_install("tcrash", "test");
    if (argc > 1 && !strcmp(argv[1], "task")) {
        printf("tcrash: crashing in a task\n");
        oc_task *t = oc_task_start("tcrash task", crasher, NULL);
        if (!t) { printf("FAIL tcrash: no task\n"); return 1; }
        Delay(250);
        printf("FAIL tcrash: still running after 5 s\n");
        return 1;
    }
    printf("tcrash: crashing in main\n");
    deep_write(3);
    printf("FAIL tcrash: still running\n");
    return 1;
}
