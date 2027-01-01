/* bench.c - speed and stack of the generated decoders, C and Blood: bench DOCS KIND [ROUNDS]
 * Only documents that root type KIND accepts. Both read text, decode, encode and write text;
 * this C is ocgen's unchanged one. Stack: the deepest byte touched on a painted thread stack. */
#include "oc_types.h"
#include "ot.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define R(t) { sizeof(t), (int (*)(oc_arena *, json_t *, void *))t##_decode, (json_t *(*)(const void *))t##_encode },
static const struct { size_t size; int (*dec)(oc_arena *, json_t *, void *); json_t *(*enc)(const void *); } roots[] = {
#include "roots.inc"
};
static char out[1 << 20], *doc[40000]; static size_t len[40000]; static int nd, kind, rounds;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int c_one(int i)
{
    oc_arena a; oc_arena_init(&a, 0); int ok = 0;
    json_t *j = json_loadb(doc[i], len[i], 0, NULL); void *v = oc_arena_alloc(&a, roots[kind].size);
    if (j && roots[kind].dec(&a, j, v) == OC_OK) { json_t *e = roots[kind].enc(v); char *s = json_dumps(e, JSON_COMPACT); ok = s != NULL; free(s); json_decref(e); }
    json_decref(j); oc_arena_free(&a); return ok;
}
static int b_one(int i) { return ot_root(kind, (const uint8_t *)doc[i], len[i], (uint8_t *)out, sizeof out) >= 0; }
static void *run(void *f) { for (int i = 0; i < nd; i++) ((int (*)(int))f)(i); return NULL; }
#define STK (4u << 20)
static size_t depth(int (*f)(int))
{
    unsigned char *s = aligned_alloc(4096, STK); memset(s, 0xa5, STK); pthread_attr_t a; pthread_t t;
    pthread_attr_init(&a); pthread_attr_setstack(&a, s, STK); pthread_create(&t, &a, run, (void *)f); pthread_join(t, NULL);
    size_t i = 0; while (i < STK && s[i] == 0xa5) i++;
    free(s); return STK - i;
}
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "r"); char *l = NULL; size_t cap = 0, bytes = 0; ssize_t n; kind = atoi(v[2]); rounds = c > 3 ? atoi(v[3]) : 20;
    while ((n = getline(&l, &cap, f)) > 0 && nd < 40000) { doc[nd] = l; len[nd] = n - 1; if (c_one(nd)) { bytes += n; nd++; l = NULL; cap = 0; } }
    double best[2] = { 1e9, 1e9 };
    for (int r = 0; r < rounds; r++) for (int w = 0; w < 2; w++) {
        double t = now(); for (int i = 0; i < nd; i++) (w ? b_one : c_one)(i); t = now() - t; if (t < best[w]) best[w] = t; }
    printf("kind %d: %d documents, %zu bytes; best of %d: C %.2f ms, Blood %.2f ms; stack: C %zu, Blood %zu\n", kind, nd, bytes, rounds, best[0], best[1], depth(c_one), depth(b_one));
}
