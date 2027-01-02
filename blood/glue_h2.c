/* glue_h2.c - the pure decisions of the Harness² harness (h2/h2_guard.c,
 * h2/h2_util.c), unchanged, on top of the Blood library (blood/bh.blood):
 * the install guard's path rule and cleanup command, and the string tools
 * (strip, format, tidy, thousands). The JSON iteration, the growing buffer
 * and the shell calls stay in C. Every Blood call runs under the lock
 * (ocb_lock.h) and a trap fails the decision, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include "h2_guard.h"
#include "h2_util.h"
#include "ocb.h"
#include "ocb_lock.h"

#ifdef OC_BLOOD

/* size-first: returns a malloc'd copy of the decision, NULL on trap */
static char *bh_text(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t), const uint8_t *in, size_t inlen)
{
    int64_t need;
    ocb_enter();
    need = fn(in, inlen, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) return NULL;
    char *p = malloc((size_t)need + 1);
    if (!p) return NULL;
    ocb_enter();
    int64_t r = fn(in, inlen, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); return NULL; }
    p[need] = 0;
    return p;
}

int h2_rel_safe(const char *rel)
{
    if (!rel) return 0;
    int64_t r;
    ocb_enter();
    r = bh_rel_safe((const uint8_t *)rel, strlen(rel));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

char *h2_strip(const char *s)
{
    char *r = bh_text(bh_strip, (const uint8_t *)(s ? s : ""), strlen(s ? s : ""));
    return r ? r : strdup(s ? s : "");
}

char *h2_tidy(char *text)
{
    if (!text) return NULL;
    char *r = bh_text(bh_tidy, (const uint8_t *)text, strlen(text));
    free(text);
    return r ? r : strdup("");
}

/* length-prefixed u32-LE records, as bh.unpack_pairs expects */
static uint8_t *pack_pairs(int n, const char *const *names, const char *const *vals, size_t *outlen)
{
    size_t len = 4;
    for (int i = 0; i < n; i++) len += 8 + strlen(names[i]) + strlen(vals[i]);
    uint8_t *p = malloc(len);
    if (!p) return NULL;
    size_t at = 0;
    memcpy(p + at, &n, 4); at += 4;                       /* count, u32-LE on x86-64 */
    for (int i = 0; i < n; i++) {
        uint32_t l = (uint32_t)strlen(names[i]);
        memcpy(p + at, &l, 4); at += 4;
        memcpy(p + at, names[i], l); at += l;
        l = (uint32_t)strlen(vals[i]);
        memcpy(p + at, &l, 4); at += 4;
        memcpy(p + at, vals[i], l); at += l;
    }
    *outlen = at;
    return p;
}

char *h2_format(const char *tpl, int n, const char *const *names, const char *const *vals)
{
    size_t plen = 0;
    uint8_t *packed = pack_pairs(n, names, vals, &plen);
    if (!packed) return strdup(tpl ? tpl : "");
    int64_t need;
    ocb_enter();
    need = bh_format((const uint8_t *)tpl, strlen(tpl), packed, plen, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || need < 0) return strdup(tpl ? tpl : "");
    char *p = malloc((size_t)need + 1);
    if (!p) return NULL;
    packed = pack_pairs(n, names, vals, &plen);
    if (!packed) return NULL;
    ocb_enter();
    int64_t r = bh_format((const uint8_t *)tpl, strlen(tpl), packed, plen, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || r != need) { free(p); return NULL; }
    p[need] = 0;
    return p;
}

void h2_sb_thousands(h2_sb *b, long n)
{
    uint8_t buf[32];
    int64_t need;
    ocb_enter();
    need = bh_thousands((int64_t)n, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0 || need > (int64_t)sizeof buf) return;
    ocb_enter();
    int64_t r = bh_thousands((int64_t)n, buf, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) return;
    h2_sb_putn(b, (const char *)buf, (size_t)need);
}

char *h2_cleanup_command(const json_t *created)
{
    size_t n = json_array_size(created);
    if (!n) return strdup("true");
    size_t len = 4;
    size_t i;
    json_t *v;
    json_array_foreach((json_t *)created, i, v) {
        const char *rel = json_string_value(v);
        len += 4 + (rel ? strlen(rel) : 0);
    }
    uint8_t *packed = malloc(len);
    if (!packed) return strdup("true");
    size_t at = 0;
    uint32_t cnt = (uint32_t)n;
    memcpy(packed + at, &cnt, 4); at += 4;
    json_array_foreach((json_t *)created, i, v) {
        const char *rel = json_string_value(v) ? json_string_value(v) : "";
        uint32_t l = (uint32_t)strlen(rel);
        memcpy(packed + at, &l, 4); at += 4;
        memcpy(packed + at, rel, l); at += l;
    }
    int64_t need;
    ocb_enter();
    need = bh_cleanup(packed, at, NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || need < 0) return strdup("true");
    char *p = malloc((size_t)need + 1);
    if (!p) return strdup("true");
    packed = malloc(len);
    if (!packed) return strdup("true");
    at = 0;
    memcpy(packed + at, &cnt, 4); at += 4;
    json_array_foreach((json_t *)created, i, v) {
        const char *rel = json_string_value(v) ? json_string_value(v) : "";
        uint32_t l = (uint32_t)strlen(rel);
        memcpy(packed + at, &l, 4); at += 4;
        memcpy(packed + at, rel, l); at += l;
    }
    ocb_enter();
    int64_t r = bh_cleanup(packed, at, (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    if (trap != 0 || r != need) { free(p); return strdup("true"); }
    p[need] = 0;
    return p;
}

#endif /* OC_BLOOD */
