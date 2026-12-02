/* clockprobe.c - is oc_now_ms() monotonic and advancing on AROS? Compares it with
 * DateStamp over 10 x Delay(25) (0.5 s each). Prints per-step values and PASS/FAIL. */
#include "oc_sys.h"
#include <proto/dos.h>
#include <stdio.h>
static long long ds_ms(void) { struct DateStamp d; DateStamp(&d); return ((long long)d.ds_Days * 86400 + d.ds_Minute * 60) * 1000 + d.ds_Tick * 20; }
int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    long long a0 = oc_now_ms(), d0 = ds_ms(), prev = a0; int mono = 1;
    for (int i = 0; i < 10; i++) {
        Delay(25);
        long long a = oc_now_ms(), d = ds_ms();
        if (a < prev) mono = 0;
        prev = a;
        printf("step %d: oc_now_ms +%lld  DateStamp +%lld\n", i, a - a0, d - d0);
    }
    long long da = prev - a0, dd = ds_ms() - d0;
    int ok = mono && da > 4000 && da < 6500;
    printf("%s clock: oc_now_ms advanced %lld ms, DateStamp %lld ms\n", ok ? "PASS" : "FAIL", da, dd);
    return ok ? 0 : 1;
}
