/* h2_oc.c - see h2_oc.h. Python's str methods and the few regular expressions are matched by
 * hand; each helper names what it stands for. Lengths and cuts count code points.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_oc.h"
#include "h2_tree.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- strings */

typedef struct sb { char *p; size_t len, cap; } sb;

static void sb_putn(sb *b, const char *s, size_t n)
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
static void sb_put(sb *b, const char *s) { sb_putn(b, s, strlen(s)); }
static char *sb_take(sb *b) { if (!b->p) sb_putn(b, "", 0); return b->p; }
static void sb_fmt(sb *b, const char *f, long v) { char t[64]; snprintf(t, sizeof t, f, v); sb_put(b, t); }

static const char TRUNC_A[] = "\xe2\x80\xa6(+";                       /* "…(+{n} chars — render truncation)" */
static const char TRUNC_B[] = " chars \xe2\x80\x94 render truncation)";

/* code points in s[0..n) */
static long u8_count(const char *s, size_t n)
{
    long c = 0;
    for (size_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80;
    return c;
}

/* byte offset of code point k in s[0..n) (n when there are fewer) */
static size_t u8_off(const char *s, size_t n, long k)
{
    size_t i = 0;
    long c = 0;
    for (; i < n; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80 && c++ == k) break;
    return i;
}

/* the byte length of the whitespace character (str.isspace) at s, or 0 */
static size_t ws_at(const char *s, const char *end)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t n = (size_t)(end - s);
    if (!n) return 0;
    if (u[0] == ' ' || (u[0] >= 0x09 && u[0] <= 0x0d) || (u[0] >= 0x1c && u[0] <= 0x1f)) return 1;
    if (n >= 2 && u[0] == 0xc2 && (u[1] == 0x85 || u[1] == 0xa0)) return 2;
    if (n >= 3 && u[0] == 0xe1 && u[1] == 0x9a && u[2] == 0x80) return 3;                     /* U+1680 */
    if (n >= 3 && u[0] == 0xe2 && u[1] == 0x80 && ((u[2] >= 0x80 && u[2] <= 0x8a) || u[2] == 0xa8 || u[2] == 0xa9 || u[2] == 0xaf)) return 3;
    if (n >= 3 && u[0] == 0xe2 && u[1] == 0x81 && u[2] == 0x9f) return 3;                     /* U+205F */
    if (n >= 3 && u[0] == 0xe3 && u[1] == 0x80 && u[2] == 0x80) return 3;                     /* U+3000 */
    return 0;
}

/* the start of the character that ends at e (> s) */
static const char *u8_prev(const char *s, const char *e)
{
    do e--; while (e > s && ((unsigned char)*e & 0xC0) == 0x80);
    return e;
}

/* str.strip(): [*a, *b) */
static void py_strip(const char **a, const char **b)
{
    size_t w;
    while (*a < *b && (w = ws_at(*a, *b))) *a += w;
    while (*b > *a) {
        const char *p = u8_prev(*a, *b);
        if (!ws_at(p, *b)) break;
        *b = p;
    }
}

static char *strip_dup(const char *s)
{
    const char *a = s ? s : "", *b = a + strlen(a);
    py_strip(&a, &b);
    return strndup(a, (size_t)(b - a));
}

static int blank(const char *s)
{
    const char *a = s ? s : "", *b = a + strlen(a);
    py_strip(&a, &b);
    return a == b;
}

/* Python's truthiness of a json value (NULL is None) */
static int py_true(const json_t *v)
{
    if (!v || json_is_null(v) || json_is_false(v)) return 0;
    if (json_is_string(v)) return json_string_length(v) > 0;
    if (json_is_integer(v)) return json_integer_value(v) != 0;
    if (json_is_real(v)) return json_real_value(v) != 0;
    if (json_is_array(v)) return json_array_size(v) > 0;
    if (json_is_object(v)) return json_object_size(v) > 0;
    return 1;
}

/* a or b or c ...: the first truthy, else the last (NULL-terminated, NULL items are None) */
static const json_t *py_or(int n, const json_t *const *v)
{
    for (int i = 0; i < n - 1; i++) if (py_true(v[i])) return v[i];
    return v[n - 1];
}

static const json_t *get(const json_t *o, const char *k) { return json_is_object(o) ? json_object_get(o, k) : NULL; }
static int is_none(const json_t *v) { return !v || json_is_null(v); }

/* ---------------------------------------------------------------- json.dumps and str() */

/* float repr: the shortest round-tripping digits, fixed for -4 <= exp < 16 */
static void py_float(sb *b, double v)
{
    char t[40], d[24];
    int p, e = 0, neg = v < 0 || (v == 0 && 1 / v < 0);     /* -0.0: some printf drop its sign */
    if (neg) v = -v;
    for (p = 1; p <= 17; p++) {
        snprintf(t, sizeof t, "%.*e", p - 1, v);
        if (strtod(t, NULL) == v) break;
    }
    /* t = [-]D[.DDD]e±XX */
    const char *s = t;
    size_t nd = 0;
    for (; *s && *s != 'e'; s++) if (*s != '.') d[nd++] = *s;
    d[nd] = 0;
    if (*s == 'e') e = atoi(s + 1);
    while (nd > 1 && d[nd - 1] == '0') d[--nd] = 0;
    if (neg) sb_put(b, "-");
    if (e >= -4 && e < 16) {
        if (e < 0) {
            sb_put(b, "0.");
            for (int i = -1; i > e; i--) sb_put(b, "0");
            sb_put(b, d);
        } else if ((size_t)e + 1 >= nd) {
            sb_put(b, d);
            for (size_t i = nd; i < (size_t)e + 1; i++) sb_put(b, "0");
            sb_put(b, ".0");
        } else {
            sb_putn(b, d, (size_t)e + 1);
            sb_put(b, ".");
            sb_put(b, d + e + 1);
        }
    } else {
        sb_putn(b, d, 1);
        if (nd > 1) { sb_put(b, "."); sb_put(b, d + 1); }
        snprintf(t, sizeof t, "e%c%02d", e < 0 ? '-' : '+', e < 0 ? -e : e);
        sb_put(b, t);
    }
}

/* the code point at s (valid UTF-8 from jansson) and its length */
static unsigned long u8_cp(const unsigned char *s, size_t *len)
{
    if (s[0] < 0x80) { *len = 1; return s[0]; }
    if (s[0] < 0xe0) { *len = 2; return ((s[0] & 0x1fUL) << 6) | (s[1] & 0x3f); }
    if (s[0] < 0xf0) { *len = 3; return ((s[0] & 0x0fUL) << 12) | ((s[1] & 0x3fUL) << 6) | (s[2] & 0x3f); }
    *len = 4;
    return ((s[0] & 0x07UL) << 18) | ((s[1] & 0x3fUL) << 12) | ((s[2] & 0x3fUL) << 6) | (s[3] & 0x3f);
}

static void dumps_str(sb *b, const char *s, size_t n, int ascii)
{
    char t[32];
    sb_put(b, "\"");
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') sb_put(b, "\\\"");
        else if (c == '\\') sb_put(b, "\\\\");
        else if (c == '\n') sb_put(b, "\\n");
        else if (c == '\r') sb_put(b, "\\r");
        else if (c == '\t') sb_put(b, "\\t");
        else if (c == '\b') sb_put(b, "\\b");
        else if (c == '\f') sb_put(b, "\\f");
        else if (c < 0x20 || (ascii && c == 0x7f)) { snprintf(t, sizeof t, "\\u%04x", c); sb_put(b, t); }
        else if (c >= 0x80 && ascii) {
            size_t l;
            unsigned long cp = u8_cp((const unsigned char *)s + i, &l);
            if (cp >= 0x10000) {
                cp -= 0x10000;
                snprintf(t, sizeof t, "\\u%04lx\\u%04lx", 0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff));
            } else snprintf(t, sizeof t, "\\u%04lx", cp);
            sb_put(b, t);
            i += l;
            continue;
        } else { sb_putn(b, s + i, 1); }
        i++;
    }
    sb_put(b, "\"");
}

static void dumps(sb *b, const json_t *v, int ascii)
{
    const char *k;
    json_t *x;
    size_t i;
    int first = 1;
    switch (json_typeof(v)) {
    case JSON_OBJECT:
        sb_put(b, "{");
        json_object_foreach((json_t *)v, k, x) {
            if (!first) sb_put(b, ", ");
            first = 0;
            dumps_str(b, k, strlen(k), ascii);
            sb_put(b, ": ");
            dumps(b, x, ascii);
        }
        sb_put(b, "}");
        break;
    case JSON_ARRAY:
        sb_put(b, "[");
        json_array_foreach(v, i, x) {
            if (i) sb_put(b, ", ");
            dumps(b, x, ascii);
        }
        sb_put(b, "]");
        break;
    case JSON_STRING: dumps_str(b, json_string_value(v), json_string_length(v), ascii); break;
    case JSON_INTEGER: { char t[32]; snprintf(t, sizeof t, "%" JSON_INTEGER_FORMAT, json_integer_value(v)); sb_put(b, t); break; }
    case JSON_REAL: py_float(b, json_real_value(v)); break;
    case JSON_TRUE: sb_put(b, "true"); break;
    case JSON_FALSE: sb_put(b, "false"); break;
    default: sb_put(b, "null"); break;
    }
}

char *h2_py_dumps(const json_t *v)
{
    sb b = { 0 };
    if (v) dumps(&b, v, 0);
    else sb_put(&b, "null");
    return sb_take(&b);
}

/* repr(str): single quotes unless the text has ' and no ". Non-printable: C0, DEL, C1, NBSP,
 * soft hyphen, U+2028/9 (the others Python escapes are rare enough to leave). */
static void repr_str(sb *b, const char *s, size_t n)
{
    int sq = 0, dq = 0;
    for (size_t i = 0; i < n; i++) { sq |= s[i] == '\''; dq |= s[i] == '"'; }
    char q = sq && !dq ? '"' : '\'', t[16];
    sb_putn(b, &q, 1);
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        size_t l = 1;
        unsigned long cp = c >= 0x80 ? u8_cp((const unsigned char *)s + i, &l) : c;
        if (c == '\\') sb_put(b, "\\\\");
        else if (c == (unsigned char)q) { sb_put(b, "\\"); sb_putn(b, &q, 1); }
        else if (c == '\n') sb_put(b, "\\n");
        else if (c == '\r') sb_put(b, "\\r");
        else if (c == '\t') sb_put(b, "\\t");
        else if (cp < 0x20 || (cp >= 0x7f && cp <= 0xa0) || cp == 0xad) { snprintf(t, sizeof t, "\\x%02lx", cp); sb_put(b, t); }
        else if (cp == 0x2028 || cp == 0x2029) { snprintf(t, sizeof t, "\\u%04lx", cp); sb_put(b, t); }
        else sb_putn(b, s + i, l);
        i += l;
    }
    sb_putn(b, &q, 1);
}

char *h2_py_repr_str(const char *s, size_t n)
{
    sb b = { 0 };
    repr_str(&b, s, n);
    return sb_take(&b);
}

static void repr(sb *b, const json_t *v)
{
    const char *k;
    json_t *x;
    size_t i;
    int first = 1;
    switch (v ? json_typeof(v) : JSON_NULL) {
    case JSON_OBJECT:
        sb_put(b, "{");
        json_object_foreach((json_t *)v, k, x) {
            if (!first) sb_put(b, ", ");
            first = 0;
            repr_str(b, k, strlen(k));
            sb_put(b, ": ");
            repr(b, x);
        }
        sb_put(b, "}");
        break;
    case JSON_ARRAY:
        sb_put(b, "[");
        json_array_foreach(v, i, x) {
            if (i) sb_put(b, ", ");
            repr(b, x);
        }
        sb_put(b, "]");
        break;
    case JSON_STRING: repr_str(b, json_string_value(v), json_string_length(v)); break;
    case JSON_TRUE: sb_put(b, "True"); break;
    case JSON_FALSE: sb_put(b, "False"); break;
    case JSON_NULL: sb_put(b, "None"); break;
    default: dumps(b, v, 0); break;
    }
}

/* str(v) appended */
static void py_str(sb *b, const json_t *v)
{
    if (json_is_string(v)) sb_putn(b, json_string_value(v), json_string_length(v));
    else repr(b, v);
}

/* _clip(s, n) of text s[0..len) appended: NULs dropped, cut at n code points */
static void clip_text(sb *out, const char *s, size_t len, long n)
{
    sb t = { 0 };
    for (size_t i = 0; i < len; i++) if (s[i]) sb_putn(&t, s + i, 1);
    const char *p = t.p ? t.p : "";
    long c = u8_count(p, t.len);
    if (n <= 0 || c <= n) sb_putn(out, p, t.len);
    else {
        sb_putn(out, p, u8_off(p, t.len, n));
        sb_put(out, TRUNC_A);
        sb_fmt(out, "%ld", c - n);
        sb_put(out, TRUNC_B);
    }
    free(t.p);
}

/* _clip(v, n): None is "" */
static void clip(sb *out, const json_t *v, long n)
{
    if (is_none(v)) return;
    sb t = { 0 };
    py_str(&t, v);
    clip_text(out, t.p ? t.p : "", t.len, n);
    free(t.p);
}

/* ---------------------------------------------------------------- the workspace */

/* _interp: \{\{\s*(\w+)\s*\}\} -> str(slots.get(name, "")) */
static int is_word(unsigned char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }

static char *interp(const char *text, const json_t *slots)
{
    sb b = { 0 };
    const char *p = text, *end = text + strlen(text);
    while (*p) {
        if (p[0] == '{' && p[1] == '{') {
            const char *q = p + 2, *ns, *ne;
            size_t w;
            while ((w = ws_at(q, end))) q += w;
            ns = q;
            while (*q && is_word((unsigned char)*q) && !ws_at(q, end)) q++;
            ne = q;
            while ((w = ws_at(q, end))) q += w;
            if (ne > ns && q[0] == '}' && q[1] == '}') {
                char *name = strndup(ns, (size_t)(ne - ns));
                json_t *v = json_object_get(slots, name);
                free(name);
                if (v) py_str(&b, v);
                p = q + 2;
                continue;
            }
        }
        sb_putn(&b, p++, 1);
    }
    return sb_take(&b);
}

/* _strip_comments: <!--.*?--> (DOTALL) removed, then strip() */
static char *strip_comments(const char *text)
{
    sb b = { 0 };
    const char *p = text;
    for (;;) {
        const char *o = strstr(p, "<!--"), *c = o ? strstr(o + 4, "-->") : NULL;
        if (!c) { sb_put(&b, p); break; }
        sb_putn(&b, p, (size_t)(o - p));
        p = c + 3;
    }
    char *r = strip_dup(sb_take(&b));
    free(b.p);
    return r;
}

static char *component(const json_t *tree, const char *rel, const json_t *slots)
{
    const char *v = json_string_value(json_object_get(tree, rel));
    char *i = interp(v ? v : "", slots), *r = strip_comments(i);
    free(i);
    return r;
}

/* the key matches prefix + one path component + suffix ("skills/" "*" "/SKILL.md"), the
 * component not starting with '.' (glob's *); its span in *ns, *nl */
static int glob1(const char *rel, const char *prefix, const char *suffix, const char **ns, size_t *nl)
{
    size_t pl = strlen(prefix), sl = strlen(suffix), rl = strlen(rel);
    if (rl <= pl + sl || strncmp(rel, prefix, pl) || strcmp(rel + rl - sl, suffix)) return 0;
    const char *n = rel + pl;
    size_t len = rl - pl - sl;
    if (*n == '.' || memchr(n, '/', len)) return 0;
    if (ns) { *ns = n; *nl = len; }
    return 1;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

/* the keys matching prefix*suffix, sorted (by the component, which sorts the same) */
static const char **matching(const json_t *tree, const char *prefix, const char *suffix, size_t *n)
{
    const char **v = calloc(json_object_size(tree) + 1, sizeof *v);
    const char *k;
    json_t *x;
    *n = 0;
    if (!v) return NULL;
    json_object_foreach((json_t *)tree, k, x) if (json_is_string(x) && glob1(k, prefix, suffix, NULL, NULL)) v[(*n)++] = k;
    qsort(v, *n, sizeof *v, cmp_str);
    return v;
}

/* _script_doc: ^\s*(?:"""|''')(.+) without re.M, stripped, [:120]; else "helper script" */
static void script_doc(sb *b, const char *src)
{
    const char *p = src, *end = src + strlen(src);
    size_t w;
    while ((w = ws_at(p, end))) p += w;
    if (strncmp(p, "\"\"\"", 3) && strncmp(p, "'''", 3)) { sb_put(b, "helper script"); return; }
    p += 3;
    const char *e = strchr(p, '\n');
    if (!e) e = end;
    if (e == p) { sb_put(b, "helper script"); return; }
    py_strip(&p, &e);
    sb_putn(b, p, u8_off(p, (size_t)(e - p), 120));
}

static int script_listed(const char *rel) { const char *n; size_t l; return glob1(rel, "scripts/", ".py", &n, &l) && *n != '_'; }

char *h2_agent_body(const json_t *tree, const json_t *slots)
{
    sb b = { 0 };
    int any = 0;
    char *sp = component(tree, "systemprompt.md", slots);
    char *gr = component(tree, "guardrails.md", slots);
    char *tg = component(tree, "tool_descriptions/tool_guidance.md", slots);
    char *mem = component(tree, "LongTermMEMORY.md", slots);
#define PART(head, s) do { if (*(s)) { if (any) sb_put(&b, "\n\n"); sb_put(&b, head); sb_put(&b, s); any = 1; } } while (0)
    PART("", sp);
    PART("# Operating Guardrails\n\n", gr);
    PART("", tg);
    PART("# Long-Term Memory\n\n", mem);
    size_t n;
    const char **keys = matching(tree, "scripts/", ".py", &n);
    int listed = 0;
    for (size_t i = 0; keys && i < n; i++) {
        if (!script_listed(keys[i])) continue;
        if (!listed) {
            if (any) sb_put(&b, "\n\n");
            sb_put(&b, "# Helper scripts (run via Bash)\n\nDeterministic helpers are available "
                       "in `./scripts`. Prefer them over hand-rolling the same logic:\n\n");
            any = listed = 1;
        } else sb_put(&b, "\n");
        sb_put(&b, "- `python scripts/");
        sb_put(&b, keys[i] + 8);
        sb_put(&b, "` \xe2\x80\x94 ");
        script_doc(&b, json_string_value(json_object_get(tree, keys[i])));
    }
#undef PART
    free(keys);
    free(sp); free(gr); free(tg); free(mem);
    sb_put(&b, "\n");
    return sb_take(&b);
}

/* _ensure_mode_subagent */
static char *ensure_subagent(const char *text)
{
    for (const char *p = text; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (strncmp(p, "mode:", 5)) continue;
        const char *q = p + 5, *end = text + strlen(text);
        size_t w;
        while ((w = ws_at(q, end))) q += w;
        if (!strncmp(q, "subagent", 8)) return strdup(text);
    }
    const char *a = text, *e = text + strlen(text);
    size_t w;
    while ((w = ws_at(a, e))) a += w;
    sb b = { 0 };
    if (!strncmp(a, "---", 3)) {
        if (!strncmp(text, "---\n", 4)) { sb_put(&b, "---\nmode: subagent\n"); sb_put(&b, text + 4); }
        else sb_put(&b, text);
    } else {
        sb_put(&b, "---\nmode: subagent\ndescription: delegated subagent\n---\n\n");
        sb_put(&b, text);
    }
    return sb_take(&b);
}

json_t *h2_render_workspace(const json_t *tree, const json_t *slots)
{
    json_t *ws = json_object();
    char *body = h2_agent_body(tree, slots);
    if (!blank(body)) json_object_set_new(ws, "AGENTS.md", json_string(body));
    free(body);

    const char *k, *ns;
    size_t nl;
    json_t *x;
    char rel[1024];
    json_object_foreach((json_t *)tree, k, x) {
        const char *v = json_string_value(x);
        if (!v) continue;
        /* skills/<n>/... where skills/<n>/SKILL.md exists: the whole directory */
        if (!strncmp(k, "skills/", 7)) {
            const char *s = strchr(k + 7, '/');
            if (s && s > k + 7 && k[7] != '.') {
                snprintf(rel, sizeof rel, "%.*s/SKILL.md", (int)(s - k), k);
                if (json_is_string(json_object_get(tree, rel))) {
                    snprintf(rel, sizeof rel, ".opencode/%s", k);
                    json_object_set_new(ws, rel, json_string(v));
                }
            }
        }
        if (glob1(k, "sub_agents/", "/AGENT.md", &ns, &nl)) {
            snprintf(rel, sizeof rel, ".opencode/agent/%.*s.md", (int)nl, ns);
            char *t = ensure_subagent(v);
            json_object_set_new(ws, rel, json_string(t));
            free(t);
        }
        if (script_listed(k)) json_object_set_new(ws, k, json_string(v));
        if (glob1(k, "plugin/", ".ts", &ns, &nl) && *ns != '_') {
            snprintf(rel, sizeof rel, ".opencode/%s", k);
            json_object_set_new(ws, rel, json_string(v));
        }
    }
    return ws;
}

/* ---------------------------------------------------------------- the prompt template */

static const char PLACEHOLDER[] = "{{ instruction }}";

/* _component_index: "- `name`: description" lines, or nothing */
static int component_index(sb *b, const json_t *tree, const char *prefix, const char *suffix, const char *head)
{
    size_t n;
    const char **keys = matching(tree, prefix, suffix, &n);
    for (size_t i = 0; keys && i < n; i++) {
        const char *ns;
        size_t nl;
        glob1(keys[i], prefix, suffix, &ns, &nl);
        if (!i) sb_put(b, head);
        else sb_put(b, "\n");
        sb_put(b, "- `");
        sb_putn(b, ns, nl);
        sb_put(b, "`: ");
        char *d = h2_frontmatter(json_string_value(json_object_get(tree, keys[i])), "description:");
        char *s = d ? strip_dup(d) : NULL;
        sb_put(b, s ? s : "(no description)");
        free(d);
        free(s);
    }
    free(keys);
    return n > 0;
}

char *h2_compose_prompt(const json_t *tree)
{
    sb b = { 0 };
    const char *const sep = "\n\n---\n\n";
    for (int i = 0; h2_opencode_surface.always_on[i]; i++) {
        const char *v = json_string_value(json_object_get(tree, h2_opencode_surface.always_on[i]));
        if (!v) continue;
        char *t = strip_dup(v);
        if (*t) { sb_put(&b, t); sb_put(&b, sep); }
        free(t);
    }
    if (component_index(&b, tree, "skills/", "/SKILL.md",
                        "# AVAILABLE SKILLS\nLoad with the `skill` tool when the situation matches:\n"))
        sb_put(&b, sep);
    if (component_index(&b, tree, "sub_agents/", "/AGENT.md",
                        "# AVAILABLE SUBAGENTS\nDelegate with the `task` tool when the situation matches:\n"))
        sb_put(&b, sep);
    size_t n;
    const char **keys = matching(tree, "scripts/", ".py", &n);
    if (keys && n) {
        sb_put(&b, "# HELPER SCRIPTS\nAvailable at `~/harness_scripts/`: ");
        for (size_t i = 0; i < n; i++) {
            if (i) sb_put(&b, ", ");
            sb_put(&b, keys[i] + 8);
        }
        sb_put(&b, "\nRun with `python ~/harness_scripts/<name>.py`.");
        sb_put(&b, sep);
    }
    free(keys);
    sb_put(&b, PLACEHOLDER);
    return sb_take(&b);
}

char *h2_jinja_problem(const char *composed)
{
    char t[600];
    long n = 0;
    for (const char *p = composed; (p = strstr(p, PLACEHOLDER)); p += sizeof PLACEHOLDER - 1) n++;
    if (n != 1) {
        snprintf(t, sizeof t,
                 "composed template must contain the '{{ instruction }}' placeholder exactly once "
                 "(found %ld); Harbor renders it with StrictUndefined and substitutes the task "
                 "instruction there, so a literal placeholder in always-on text would inject the "
                 "task twice", n);
        return strdup(t);
    }
    const char *at = strstr(composed, PLACEHOLDER);
    size_t pre = (size_t)(at - composed);
    sb w = { 0 };
    sb_putn(&w, composed, pre);
    sb_put(&w, at + sizeof PLACEHOLDER - 1);
    const char *p = sb_take(&w);
    for (; *p; p++)
        if (p[0] == '{' && (p[1] == '{' || p[1] == '%' || p[1] == '#')) break;
    if (*p) {
        snprintf(t, sizeof t,
                 "always-on text or a skill/subagent description contains a Jinja brace pair "
                 "('%.2s'); the composed prompt template renders with StrictUndefined, so any "
                 "braces other than the one '{{ instruction }}' placeholder kill the job "
                 "pre-trial (and '{#' comments delete text silently). Use a single brace, or words.", p);
        free(w.p);
        return strdup(t);
    }
    free(w.p);
    const char *a = composed, *e = composed + strlen(composed);
    py_strip(&a, &e);                         /* rstrip: the start does not matter here */
    size_t pl = sizeof PLACEHOLDER - 1;
    if ((size_t)(e - composed) < pl || strncmp(e - pl, PLACEHOLDER, pl))
        return strdup("composed template must END with the instruction placeholder "
                      "(StrictUndefined render contract)");
    return NULL;
}

/* ---------------------------------------------------------------- trajectories */

typedef struct lines { sb b; int any; } lines;

static void line_start(lines *l, const char *tag)
{
    if (l->any) sb_put(&l->b, "\n");
    l->any = 1;
    sb_put(&l->b, tag);
}

/* "\n".join(lines).strip(), then the max_chars cut */
static char *finish(lines *l, long max_chars)
{
    const char *a = l->b.p ? l->b.p : "", *e = a + l->b.len;
    py_strip(&a, &e);
    sb o = { 0 };
    if (a == e) sb_put(&o, "(no parseable events in trajectory)");
    else {
        long c = u8_count(a, (size_t)(e - a));
        if (c > max_chars && max_chars >= 0) {
            sb_putn(&o, a, u8_off(a, (size_t)(e - a), max_chars));
            sb_put(&o, "\n");
            sb_put(&o, TRUNC_A);
            sb_fmt(&o, "%ld", c - max_chars);
            sb_put(&o, TRUNC_B);
        } else sb_putn(&o, a, (size_t)(e - a));
    }
    free(l->b.p);
    return sb_take(&o);
}

static void text_line(lines *l, const char *tag, const json_t *txt, long obs)
{
    if (!json_is_string(txt) || blank(json_string_value(txt))) return;
    line_start(l, tag);
    clip(&l->b, txt, obs);
}

static void action_line(lines *l, const json_t *name, const json_t *tin, long args_trunc)
{
    line_start(l, "[ACTION] ");
    py_str(&l->b, name);
    sb_put(&l->b, "(");
    if (!is_none(tin)) {
        char *a = h2_py_dumps(tin);
        clip_text(&l->b, a, strlen(a), args_trunc);
        free(a);
    }
    sb_put(&l->b, ")");
}

static void event(lines *l, const json_t *ev, long obs, long args_trunc)
{
    const json_t *err = get(ev, "error");
    if (json_is_object(err)) {
        const json_t *data = get(err, "data");
        if (!py_true(data)) data = NULL;
        sb e = { 0 };
        dumps(&e, err, 1);
        json_t *cut = json_stringn(e.p, u8_off(e.p, e.len, 300));
        free(e.p);
        const json_t *v[] = { get(data, "message"), get(err, "message"), cut };
        line_start(l, "[ERROR] ");
        clip(&l->b, py_or(3, v), 300);
        json_decref(cut);
        return;
    }
    const json_t *part = json_is_object(get(ev, "part")) ? get(ev, "part") : ev;
    const json_t *pt = json_object_get(part, "type") ? json_object_get(part, "type") : get(ev, "type");
    const char *ptype = json_string_value(pt);
    if (!ptype) return;
    if (!strcmp(ptype, "text") || !strcmp(ptype, "reasoning")) {
        const json_t *v[] = { get(part, "text"), get(part, "content") };
        text_line(l, *ptype == 't' ? "[ASSISTANT] " : "[THINKING] ", py_or(2, v), obs);
    } else if (!strcmp(ptype, "tool") || !strcmp(ptype, "tool_use") || !strcmp(ptype, "tool_call") ||
               !strcmp(ptype, "tool-invocation")) {
        json_t *dflt = json_string("tool");
        const json_t *inv = get(part, "toolInvocation");
        const json_t *nv[] = { get(part, "tool"), get(ev, "tool"), get(part, "name"), get(inv, "toolName"), dflt };
        const json_t *state = json_is_object(get(part, "state")) ? get(part, "state") : part;
        const json_t *iv[] = { get(state, "input"), get(part, "input"), get(part, "args") };
        const json_t *ov[] = { get(state, "output"), get(state, "result"), get(part, "output") };
        const json_t *st = get(state, "status");
        action_line(l, py_or(5, nv), py_or(3, iv), args_trunc);
        const json_t *tout = py_or(3, ov);
        if (json_is_string(st) && !strcmp(json_string_value(st), "error")) {
            line_start(l, "[OBSERVATION ERROR] ");
            clip(&l->b, get(state, "error"), obs);
        } else if (!is_none(tout)) {
            line_start(l, "[OBSERVATION] ");
            clip(&l->b, tout, obs);
        }
        json_decref(dflt);
    }
}

/* the length of the line break (str.splitlines) at s, or 0 */
static size_t break_at(const char *s, const char *end)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t n = (size_t)(end - s);
    if (u[0] == '\r') return n >= 2 && u[1] == '\n' ? 2 : 1;
    if (u[0] == '\n' || u[0] == 0x0b || u[0] == 0x0c || (u[0] >= 0x1c && u[0] <= 0x1e)) return 1;
    if (n >= 2 && u[0] == 0xc2 && u[1] == 0x85) return 2;
    if (n >= 3 && u[0] == 0xe2 && u[1] == 0x80 && (u[2] == 0xa8 || u[2] == 0xa9)) return 3;
    return 0;
}

/* invalid UTF-8 bytes become U+FFFD (errors="replace"), NULs stay */
static char *utf8_clean(const char *s, size_t n, size_t *on)
{
    sb b = { 0 };
    for (size_t i = 0; i < n;) {
        const unsigned char *u = (const unsigned char *)s + i;
        size_t l = u[0] < 0x80 ? 1 : (u[0] & 0xe0) == 0xc0 && u[0] >= 0xc2 ? 2 : (u[0] & 0xf0) == 0xe0 ? 3
                 : (u[0] & 0xf8) == 0xf0 && u[0] <= 0xf4 ? 4 : 0;
        int ok = l && i + l <= n;
        for (size_t k = 1; ok && k < l; k++) ok = (u[k] & 0xc0) == 0x80;
        if (ok && l == 3) ok = !(u[0] == 0xe0 && u[1] < 0xa0) && !(u[0] == 0xed && u[1] >= 0xa0);
        if (ok && l == 4) ok = !(u[0] == 0xf0 && u[1] < 0x90) && !(u[0] == 0xf4 && u[1] >= 0x90);
        if (ok) { sb_putn(&b, s + i, l); i += l; }
        else { sb_put(&b, "\xef\xbf\xbd"); i++; }
    }
    *on = b.len;
    return sb_take(&b);
}

char *h2_render_events(const char *jsonl, long obs_trunc, long max_chars, long args_trunc)
{
    lines l = { { 0 }, 0 };
    size_t n;
    char *text = utf8_clean(jsonl ? jsonl : "", jsonl ? strlen(jsonl) : 0, &n);
    const char *p = text, *end = text + n;
    while (p < end) {
        const char *e = p;
        size_t br = 0;
        while (e < end && !(br = break_at(e, end))) e++;
        const char *a = p, *b = e;
        py_strip(&a, &b);
        if (a < b && *a == '{') {
            json_t *ev = json_loadb(a, (size_t)(b - a), JSON_ALLOW_NUL, NULL);
            if (json_is_object(ev)) event(&l, ev, obs_trunc, args_trunc);
            json_decref(ev);
        }
        p = e + br;
        if (!br) break;
    }
    free(text);
    return finish(&l, max_chars);
}

char *h2_render_messages(const json_t *messages, long obs_trunc, long max_chars, long args_trunc)
{
    lines l = { { 0 }, 0 };
    size_t i, k;
    json_t *m, *c;
    json_array_foreach(messages, i, m) {
        if (json_is_string(get(m, "type")) && !strcmp(json_string_value(get(m, "type")), "idle")) {
            /* a run that did not succeed ends with its outcome */
            const char *o = json_string_value(get(m, "outcome"));
            if (o && strcmp(o, "succeeded")) {
                const json_t *em = get(get(m, "error"), "message");
                line_start(&l, "[ERROR] ");
                if (json_is_string(em)) clip(&l.b, em, 300);
                else sb_put(&l.b, o);
            }
            continue;
        }
        if (!json_is_string(get(m, "type")) || strcmp(json_string_value(get(m, "type")), "assistant")) continue;
        json_array_foreach(get(m, "content"), k, c) {
            const char *type = json_string_value(get(c, "type"));
            if (!type) continue;
            if (!strcmp(type, "text")) text_line(&l, "[ASSISTANT] ", get(c, "text"), obs_trunc);
            else if (!strcmp(type, "reasoning")) text_line(&l, "[THINKING] ", get(c, "text"), obs_trunc);
            else if (!strcmp(type, "tool")) {
                const json_t *state = get(c, "state"), *in = get(state, "input");
                json_t *dflt = json_string("tool");
                const json_t *nv[] = { get(c, "name"), dflt };
                action_line(&l, py_or(2, nv), py_true(in) ? in : NULL, args_trunc);
                json_decref(dflt);
                const char *st = json_string_value(get(state, "status"));
                if (st && !strcmp(st, "error")) {
                    const json_t *e = get(state, "error");
                    line_start(&l, "[OBSERVATION ERROR] ");
                    clip(&l.b, json_is_object(e) ? get(e, "message") : e, obs_trunc);
                } else if (st && !strcmp(st, "completed")) {
                    /* the output text, else the text items of its content */
                    json_t *out = json_is_string(get(state, "output")) ? json_incref((json_t *)get(state, "output")) : NULL;
                    if (!out) {
                        sb t = { 0 };
                        size_t j;
                        json_t *x;
                        json_array_foreach(get(state, "content"), j, x) {
                            if (!json_is_string(get(x, "text"))) continue;
                            if (t.len) sb_put(&t, "\n");
                            sb_put(&t, json_string_value(get(x, "text")));
                        }
                        out = json_string(sb_take(&t));
                        free(t.p);
                    }
                    line_start(&l, "[OBSERVATION] ");
                    clip(&l.b, out, obs_trunc);
                    json_decref(out);
                }
            }
        }
        const json_t *err = get(m, "error");
        if (json_is_object(err)) {
            const json_t *data = get(err, "data");
            const json_t *v[] = { get(data, "message"), get(err, "message") };
            const json_t *msg = py_or(2, v);
            line_start(&l, "[ERROR] ");
            if (is_none(msg)) {
                sb e = { 0 };
                dumps(&e, err, 1);
                clip_text(&l.b, e.p, u8_off(e.p, e.len, 300), 300);
                free(e.p);
            } else clip(&l.b, msg, 300);
        }
    }
    return finish(&l, max_chars);
}
