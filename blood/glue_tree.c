/* glue_tree.c - the pure decisions of the Harness² tree (h2/h2_tree.c),
 * unchanged, on top of the Blood library (blood/bi.blood): the character
 * count, the relative-path normaliser, the surface allowance patterns and
 * the frontmatter value rule. The JSON census, the file walking and the
 * validation stay in C. Every Blood call runs under the lock (ocb_lock.h)
 * and a trap fails the decision, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include "h2_tree.h"
#include "ocb.h"
#include "ocb_lock.h"

#ifdef OC_BLOOD

long h2_chars(const char *s)
{
    int64_t r;
    ocb_enter();
    r = bi_chars((const uint8_t *)(s ? s : ""), strlen(s ? s : ""));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (long)r;
}

int h2_normalize_rel(const char *rel, char *out, size_t n)
{
    int64_t need;
    ocb_enter();
    need = bi_normalize((const uint8_t *)rel, strlen(rel), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) return -1;
    if (!n) return 0;
    size_t take = (size_t)need < n - 1 ? (size_t)need : n - 1;
    ocb_enter();
    int64_t r = bi_normalize((const uint8_t *)rel, strlen(rel), (uint8_t *)out, take + 1);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) return -1;
    out[take] = 0;
    return 0;
}

static uint8_t *pack_strings(const char *const *list, size_t *outlen)
{
    size_t count = 0, len = 4;
    while (list && list[count]) { len += 4 + strlen(list[count]); count++; }
    uint8_t *p = malloc(len);
    if (!p) return NULL;
    size_t at = 0;
    uint32_t cnt = (uint32_t)count;
    memcpy(p + at, &cnt, 4); at += 4;
    for (size_t i = 0; i < count; i++) {
        uint32_t l = (uint32_t)strlen(list[i]);
        memcpy(p + at, &l, 4); at += 4;
        memcpy(p + at, list[i], l); at += l;
    }
    *outlen = at;
    return p;
}

int h2_is_allowed(const h2_surface *s, const char *rel)
{
    size_t plen = 0;
    uint8_t *packed = pack_strings(s->always_on, &plen);
    if (!packed) return 0;
    int64_t r;
    ocb_enter();
    r = bi_allowed((const uint8_t *)rel, strlen(rel),
                   (const uint8_t *)s->skill_dir, strlen(s->skill_dir),
                   (const uint8_t *)(s->plugin_dir ? s->plugin_dir : ""), strlen(s->plugin_dir ? s->plugin_dir : ""),
                   packed, plen);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(packed);
    return trap != 0 ? 0 : (int)r;
}

char *h2_frontmatter(const char *text, const char *key)
{
    int64_t need;
    ocb_enter();
    need = bi_frontmatter((const uint8_t *)(text ? text : ""), strlen(text ? text : ""),
                          (const uint8_t *)key, strlen(key), NULL, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || need < 0) return NULL;
    char *p = malloc((size_t)need + 1);
    if (!p) return NULL;
    ocb_enter();
    int64_t r = bi_frontmatter((const uint8_t *)(text ? text : ""), strlen(text ? text : ""),
                               (const uint8_t *)key, strlen(key), (uint8_t *)p, (size_t)need);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r != need) { free(p); return NULL; }
    p[need] = 0;
    return p;
}

#endif /* OC_BLOOD */
