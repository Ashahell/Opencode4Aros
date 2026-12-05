/* mwscan.c - asks exec to check every Mungwall wall now (Phase 7). AvailMem() with MEMF_CLEAR
 * scans all allocations when the system was booted with "mungwall"; a damaged wall raises
 * an AN_MemoryInsane alert (on the serial log with debug=serial). Without mungwall it does
 * nothing. Run it after a test program:   mwscan [label] */
#include <exec/memory.h>
#include <proto/exec.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    ULONG before = AvailMem(MEMF_ANY);
    AvailMem(MEMF_ANY | MEMF_CLEAR);
    printf("mwscan %s: scanned, avail %lu\n", argc > 1 ? argv[1] : "-", (unsigned long)before);
    return 0;
}
