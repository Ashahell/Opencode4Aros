/* glue_context.c - the pure decisions of the Harness² context
 * (h2/h2_context.c), unchanged, on top of the Blood library
 * (blood/hc.blood): the fnmatch glob rule and the answer-key
 * leak problem. The JSON tree building stays in C. Every Blood
 * call runs under the lock (ocb_lock.h) and a trap fails the
 * decision, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include "h2_context.h"
#include "ocb.h"
#include "ocb_lock.h"

#ifdef OC_BLOOD

int h2_fnmatch(const char *s, const char *p)
{
    int64_t r;
    ocb_enter();
    r = hc_fnmatch((const uint8_t *)s, strlen(s), (const uint8_t *)p, strlen(p));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

static uint8_t *pack_strings(size_t n, const char *const *vals, size_t *outlen)
{
    size_t len = 4;
    for (size_t i = 0; i < n; i++) len += 4 + strlen(vals[i]);
    uint8_t *p = malloc(len);
    if (!p) return NULL;
    size_t at = 0;
    uint32_t cnt = (uint32_t)n;
    memcpy(p + at, &cnt, 4); at += 4;
    for (size_t i = 0; i < n; i++) {
        uint32_t l = (uint32_t)strlen(vals[i]);
        memcpy(p + at, &l, 4); at += 4;
        memcpy(p + at, vals[i], l); at += l;
    }
    *outlen = at;
    return p;
}

char *h2_leak_problem(const json_t *files, const json_t *globs)
{
    if (!json_array_size(globs)) return NULL;
    size_t n = json_object_size(files);
    const char **keys = malloc((n ? n : 1) * sizeof *keys);
    if (!keys) return NULL;
    size_t k = 0;
    const char *name;
    json_t *v;
    json_object_foreach((json_t *)files, name, v) keys[k++] = name;
    size_t glen = json_array_size(globs);
    const char **gvals = malloc((glen ? glen : 1) * sizeof *gvals);
    if (!gvals) { free(keys); return NULL; }
    size_t i;
    json_t *g;
    json_array_foreach((json_t *)globs, i, g) gvals[i] = json_string_value(g) ? json_string_value(g) : "";
    size_t flen = 0, glen2 = 0;
    uint8_t *fp = pack_strings(n, keys, &flen);
    uint8_t *gp = pack_strings(glen, gvals, &glen2);
    free(keys);
    free(gvals);
    if (!fp || !gp) { free(fp); free(gp); return NULL; }
    int64_t need;
    ocb_enter();
    need = hc_leak_problem(fp, flen, gp, glen2, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) { free(fp); free(gp); return NULL; }
    char *p = malloc((size_t)need + 1);
    if (!p) { free(fp); free(gp); return NULL; }
    ocb_enter();
    int64_t r = hc_leak_problem(fp, flen, gp, glen2, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    free(fp);
    free(gp);
    if (trap != 0 || r != need) { free(p); return NULL; }
    p[need] = 0;
    return p;
}

#endif /* OC_BLOOD */
