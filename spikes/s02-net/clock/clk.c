/* clk.c - do clock_gettime(MONOTONIC)/gettimeofday/time advance on AROS? */
#include <stdio.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>
static void show(const char *tag)
{
    struct timespec ts = {0, 0}; struct timeval tv = {0, 0};
    int r = clock_gettime(CLOCK_MONOTONIC, &ts);
    gettimeofday(&tv, NULL);
    printf("%s mono rc=%d %ld.%09ld  tod %ld.%06ld  time %ld\n", tag, r, (long)ts.tv_sec, (long)ts.tv_nsec,
           (long)tv.tv_sec, (long)tv.tv_usec, (long)time(NULL));
}
int main(void) { show("t0"); sleep(2); show("t2"); usleep(500000); show("t2.5"); return 0; }
