/* traceprobe.c - oc_trace() alone: five lines to argv[1], five to argv[2]. No network. */
#include "oc_sys.h"
#include <stdio.h>
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int f = 1; f < argc; f++) {
        oc_trace_path = argv[f];
        for (int i = 0; i < 5; i++) oc_trace("traceprobe line %d", i);
        printf("wrote %s\n", argv[f]);
    }
    printf("PASS traceprobe\n");
    return 0;
}
