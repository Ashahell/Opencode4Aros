/* h2_util.c - see h2_util.h. */
#include "h2_util.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void h2_sb_putn(h2_sb *b, const char *s, size_t n)
{
    if (b->len + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 64;
        while (c < b->len + n + 1) c *= 2;
        char *p = realloc(b->p, c);
        if (!p) return;
        b->p = p;
        b->cap = c;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
}

void h2_sb_put(h2_sb *b, const char *s) { if (s) h2_sb_putn(b, s, strlen(s)); }

void h2_sb_printf(h2_sb *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    char *t = malloc((size_t)n + 1);
    if (!t) return;
    va_start(ap, fmt);
    vsnprintf(t, (size_t)n + 1, fmt, ap);
    va_end(ap);
    h2_sb_putn(b, t, (size_t)n);
    free(t);
}

char *h2_sb_take(h2_sb *b) { if (!b->p) h2_sb_putn(b, "", 0); return b->p; }

#ifndef OC_BLOOD
/* the byte length of the whitespace character (str.isspace) at s, or 0 */
static size_t ws_at(const char *s, const char *end)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t n = (size_t)(end - s);
    if (!n) return 0;
    if (u[0] == ' ' || (u[0] >= 0x09 && u[0] <= 0x0d) || (u[0] >= 0x1c && u[0] <= 0x1f)) return 1;
    if (n >= 2 && u[0] == 0xc2 && (u[1] == 0x85 || u[1] == 0xa0)) return 2;
    if (n >= 3 && u[0] == 0xe1 && u[1] == 0x9a && u[2] == 0x80) return 3;
    if (n >= 3 && u[0] == 0xe2 && u[1] == 0x80 && ((u[2] >= 0x80 && u[2] <= 0x8a) || u[2] == 0xa8 || u[2] == 0xa9 || u[2] == 0xaf)) return 3;
    if (n >= 3 && u[0] == 0xe2 && u[1] == 0x81 && u[2] == 0x9f) return 3;
    if (n >= 3 && u[0] == 0xe3 && u[1] == 0x80 && u[2] == 0x80) return 3;
    return 0;
}

char *h2_strip(const char *s)
{
    const char *a = s ? s : "", *e = a + strlen(a);
    size_t w;
    while (a < e && (w = ws_at(a, e))) a += w;
    while (e > a) {
        const char *p = e;
        do p--; while (p > a && ((unsigned char)*p & 0xC0) == 0x80);
        if (!ws_at(p, e)) break;
        e = p;
    }
    char *o = malloc((size_t)(e - a) + 1);
    if (o) { memcpy(o, a, (size_t)(e - a)); o[e - a] = 0; }
    return o;
}

char *h2_format(const char *tpl, int n, const char *const *names, const char *const *vals)
{
    h2_sb b = { 0 };
    for (const char *p = tpl; *p;) {
        if (p[0] == '{' && p[1] == '{') { h2_sb_put(&b, "{"); p += 2; continue; }
        if (p[0] == '}' && p[1] == '}') { h2_sb_put(&b, "}"); p += 2; continue; }
        if (*p == '{') {
            const char *e = strchr(p, '}');
            int hit = 0;
            for (int i = 0; e && i < n; i++)
                if (strlen(names[i]) == (size_t)(e - p - 1) && !strncmp(p + 1, names[i], (size_t)(e - p - 1))) {
                    h2_sb_put(&b, vals[i]);
                    p = e + 1;
                    hit = 1;
                    break;
                }
            if (hit) continue;
        }
        h2_sb_putn(&b, p++, 1);
    }
    return h2_sb_take(&b);
}

#endif /* OC_BLOOD */

void h2_join(h2_sb *b, const char *sep, int n, const char *const *parts)
{
    for (int i = 0; i < n; i++) {
        if (i) h2_sb_put(b, sep);
        h2_sb_put(b, parts[i]);
    }
}

#ifndef OC_BLOOD
char *h2_tidy(char *text)
{
    h2_sb b = { 0 };
    for (const char *p = text; *p;) {
        if (*p == '\n') {
            size_t r = 0;
            while (p[r] == '\n') r++;
            h2_sb_putn(&b, "\n\n", r >= 3 ? 2 : r);
            p += r;
        } else h2_sb_putn(&b, p++, 1);
    }
    free(text);
    char *s = h2_strip(h2_sb_take(&b));
    free(b.p);
    h2_sb o = { 0 };
    h2_sb_put(&o, s);
    h2_sb_put(&o, "\n");
    free(s);
    return h2_sb_take(&o);
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
void h2_sb_thousands(h2_sb *b, long n)
{
    char t[32];
    snprintf(t, sizeof t, "%ld", n < 0 ? -n : n);
    if (n < 0) h2_sb_put(b, "-");
    size_t l = strlen(t);
    for (size_t i = 0; i < l; i++) {
        if (i && (l - i) % 3 == 0) h2_sb_put(b, ",");
        h2_sb_putn(b, t + i, 1);
    }
}
#endif /* OC_BLOOD */
