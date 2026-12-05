/* tsexit.c - returns from main with a network task and its stream still running (Phase 7).
 *   tsexit BASE PASSWORD
 * Before oc_task_on_exit() the program's code was unloaded under the running "ocore network"
 * task, which then crashed in freed memory (seen under Mungwall). Now the exit handler stops it.
 * Prints PASS before returning; a crash afterwards shows on the serial log. */
#include "oc_net.h"
#include "oc_sys.h"
#include <stdio.h>
#include <proto/dos.h>

int main(int argc, char **argv)
{
    oc_net_cfg c = { .base = argc > 1 ? argv[1] : "http://10.0.2.2:9", .password = argc > 2 ? argv[2] : "x",
                     .events = 1 };
    oc_net *n = oc_net_new(&c);
    if (!n || oc_net_start(n)) { printf("FAIL tsexit: network task\n"); return 1; }
    oc_net_send(n, "GET", "/api/location", NULL, NULL, 0, NULL);
    Delay(100);                         /* 2 s: the stream opens (or retries) */
    printf("PASS tsexit: returning with the network task running\n");
    return 0;                           /* no oc_net_free on purpose */
}
