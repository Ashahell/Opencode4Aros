/* t.h - minimal test helpers: CHECK counts failures, t_done() prints the result line. */
#ifndef T_H
#define T_H
#include <stdio.h>
static int t_fails, t_checks;
#define CHECK(c, ...) do { t_checks++; if (!(c)) { t_fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)
static int t_done(const char *name)
{
    printf("%s %s: %d checks, %d failure(s)\n", t_fails ? "FAIL" : "PASS", name, t_checks, t_fails);
    return t_fails ? 1 : 0;
}
#endif
