/* h2_guard.c - see h2_guard.h. */
#include "h2_guard.h"
#include "h2_util.h"
#include <stdlib.h>
#include <string.h>

#ifndef OC_BLOOD
int h2_rel_safe(const char *rel)
{
    if (!rel || !*rel || *rel == '/') return 0;
    for (const char *s = rel;;) {
        size_t l = strcspn(s, "/");
        if (l == 0) return 0;                                   /* "a//b", "a/" */
        if ((l == 1 && s[0] == '.') || (l == 2 && s[0] == '.' && s[1] == '.')) return 0;
        s += l;
        if (!*s) return 1;
        s++;
    }
}
#endif /* OC_BLOOD */

json_t *h2_collisions(const json_t *files, const json_t *existing)
{
    json_t *out = json_array();
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)files, rel, v) {
        json_t *was = json_object_get(existing, rel);
        if (!h2_rel_safe(rel) || (was && !json_equal(was, v))) json_array_append_new(out, json_string(rel));
    }
    return out;
}

json_t *h2_created(const json_t *files, const json_t *existing)
{
    json_t *out = json_array();
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)files, rel, v)
        if (!json_object_get(existing, rel)) json_array_append_new(out, json_string(rel));
    return out;
}

char *h2_fence_config(const char *ws)
{
    h2_sb all = { 0 };
    h2_sb_printf(&all, "%s/**", ws);
    char *a = h2_sb_take(&all);
    json_t *oc = json_pack("{s:s,s:{s:{s:s,s:s,s:s}}}", "$schema", "https://opencode.ai/config.json", "permission",
                           "external_directory", "*", "deny", ws, "allow", a, "allow");
    char *s = oc ? json_dumps(oc, JSON_INDENT(2)) : NULL;
    json_decref(oc);
    free(a);
    return s;
}

#ifndef OC_BLOOD
/* 'text' for sh: ' becomes '\'' */
static void quote(h2_sb *b, const char *s, size_t n)
{
    h2_sb_put(b, "'");
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\'') h2_sb_put(b, "'\\''");
        else h2_sb_putn(b, s + i, 1);
    }
    h2_sb_put(b, "'");
}

static int deeper_first(const void *a, const void *b)
{
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    size_t cx = 0, cy = 0;
    for (const char *p = x; *p; p++) cx += *p == '/';
    for (const char *p = y; *p; p++) cy += *p == '/';
    if (cx != cy) return cx > cy ? -1 : 1;
    return strcmp(x, y);
}

char *h2_cleanup_command(const json_t *created)
{
    size_t n = json_array_size(created);
    if (!n) return strdup("true");
    h2_sb b = { 0 };
    h2_sb_put(&b, "rm -f --");
    json_t *dirs = json_object();                   /* every parent directory, as a set */
    size_t i;
    json_t *v;
    json_array_foreach((json_t *)created, i, v) {
        const char *rel = json_string_value(v);
        if (!rel || !h2_rel_safe(rel)) continue;
        h2_sb_put(&b, " ");
        quote(&b, rel, strlen(rel));
        for (const char *s = strchr(rel, '/'); s; s = strchr(s + 1, '/')) {
            char *d = strndup(rel, (size_t)(s - rel));
            json_object_set_new(dirs, d, json_true());
            free(d);
        }
    }
    size_t nd = json_object_size(dirs), k = 0;
    const char **list = calloc(nd ? nd : 1, sizeof *list);
    const char *key;
    json_object_foreach(dirs, key, v) list[k++] = key;
    qsort(list, nd, sizeof *list, deeper_first);
    for (k = 0; k < nd; k++) {                      /* only directories left empty go */
        h2_sb_put(&b, "; rmdir -- ");
        quote(&b, list[k], strlen(list[k]));
        h2_sb_put(&b, " 2>/dev/null");
    }
    h2_sb_put(&b, "; true");
    free(list);
    json_decref(dirs);
    return h2_sb_take(&b);
}
#endif /* OC_BLOOD */
