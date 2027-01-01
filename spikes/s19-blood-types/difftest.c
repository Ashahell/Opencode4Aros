/* difftest.c - the generated C types against the generated Blood types (spike s19).
 *   difftest FILE   one JSON document per line
 * Every document goes to every root type, decoded and encoded again by both. They must agree on
 * which documents they refuse, and on the JSON they write. The C here is ocgen's with one change
 * (build.sh): structs forget their source document, so both write only the fields they know. */
#include "oc_types.h"
#include "ot.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct { const char *name; size_t size; int (*dec)(oc_arena *, json_t *, void *); json_t *(*enc)(const void *); } root;
#define R(t) { #t, sizeof(t), (int (*)(oc_arena *, json_t *, void *))t##_decode, (json_t *(*)(const void *))t##_encode },
static const root roots[] = {
#include "roots.inc"
};
#define NR (int)(sizeof roots / sizeof *roots)

static int same(json_t *a, json_t *b)          /* json_equal, with numbers compared by value */
{
    if (json_is_number(a) && json_is_number(b)) return json_number_value(a) == json_number_value(b);
    if (json_typeof(a) != json_typeof(b)) return 0;
    if (json_is_array(a)) {
        if (json_array_size(a) != json_array_size(b)) return 0;
        for (size_t i = 0; i < json_array_size(a); i++) if (!same(json_array_get(a, i), json_array_get(b, i))) return 0;
        return 1;
    }
    if (json_is_object(a)) {
        const char *k; json_t *v;
        if (json_object_size(a) != json_object_size(b)) return 0;
        json_object_foreach(a, k, v) { json_t *w = json_object_get(b, k); if (!w || !same(v, w)) return 0; }
        return 1;
    }
    return json_equal(a, b);
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char **argv)
{
    static char out[1 << 20];
    FILE *f = fopen(argv[1], "r"); char *line = NULL; size_t cap = 0; ssize_t n;
    long docs = 0, tries = 0, ok[64] = {0}, bad = 0; double tc = 0, tb = 0;
    while ((n = getline(&line, &cap, f)) > 0) {
        if (line[n - 1] == '\n') line[--n] = 0;
        docs++;
        for (int k = 0; k < NR; k++) {
            oc_arena a; oc_arena_init(&a, 0); tries++;
            double t0 = now();
            json_t *j = json_loadb(line, n, 0, NULL), *want = NULL, *got = NULL; char *s = NULL;
            void *v = oc_arena_alloc(&a, roots[k].size);
            if (j && roots[k].dec(&a, j, v) == OC_OK) { want = roots[k].enc(v); s = json_dumps(want, JSON_COMPACT); }
            double t1 = now();
            long r = ot_root(k, (const uint8_t *)line, n, (uint8_t *)out, sizeof out);
            double t2 = now(); tc += t1 - t0; tb += t2 - t1;
            if (blood_last_trap_code()) { printf("trap %d\n", blood_last_trap_code()); return 1; }
            if (r >= 0) got = json_loadb(out, r, 0, NULL);
            if ((want != NULL) != (r >= 0) || (want && (!got || !same(want, got)))) {
                if (bad++ < 12) printf("DIFFER %s\n  in    %.300s\n  C     %.300s\n  Blood %.*s\n", roots[k].name, line, s ? s : "refused", r < 0 ? 7 : r > 300 ? 300 : (int)r, r < 0 ? "refused" : out);
            } else if (want) ok[k]++;
            free(s); json_decref(want); json_decref(got); json_decref(j); oc_arena_free(&a);
        }
    }
    printf("documents %ld, decodes %ld, differed %ld\n", docs, tries, bad);
    for (int k = 0; k < NR; k++) printf("  accepted %6ld  %s\n", ok[k], roots[k].name);
    printf("time: C %.1f ms, Blood %.1f ms\n%s\n", tc, tb, bad ? "FAIL" : "PASS");
    return bad != 0;
}
