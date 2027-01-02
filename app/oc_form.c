/* oc_form.c - see oc_form.h. */
#include "oc_form.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *jstr(const json_t *o, const char *k)
{
    const char *v = json_string_value(json_object_get(o, k));
    return v ? v : "";
}

static const char *label(const json_t *f)
{
    return *jstr(f, "title") ? jstr(f, "title") : jstr(f, "key");
}

#ifndef OC_BLOOD
json_t *oc_form_defaults(const json_t *form)
{
    json_t *a = json_object();
    size_t i;
    json_t *f;
    json_array_foreach(json_object_get(form, "fields"), i, f) {
        json_t *d = json_object_get(f, "default");
        if (d && strcmp(jstr(f, "type"), "external")) json_object_set(a, jstr(f, "key"), d);
    }
    return a;
}

/* Form values compare as the server would: strings, numbers, booleans by value. */
#endif /* OC_BLOOD */
static int same(const json_t *a, const json_t *b)
{
    if (!a || !b) return 0;
    if (json_is_number(a) && json_is_number(b)) return json_number_value(a) == json_number_value(b);
    return json_equal((json_t *)a, (json_t *)b);
}

#ifndef OC_BLOOD
int oc_form_shown(const json_t *form, const json_t *answer, size_t i)
{
    json_t *f = json_array_get(json_object_get(form, "fields"), i);
    if (!f || json_is_true(json_object_get(f, "hidden"))) return 0;
    size_t k;
    json_t *w;
    json_array_foreach(json_object_get(f, "when"), k, w) {
        int eq = same(json_object_get(answer, jstr(w, "key")), json_object_get(w, "value"));
        if (!strcmp(jstr(w, "op"), "neq") ? eq : !eq) return 0;
    }
    return 1;
}

#endif /* OC_BLOOD */
static double num(const json_t *v, int *ok)
{
    *ok = 1;
    if (json_is_number(v)) return json_number_value(v);
    *ok = 0;
    return 0;
}

#ifndef OC_BLOOD
int oc_form_check(const json_t *form, const json_t *answer, char *err, size_t n)
{
    size_t i;
    json_t *f;
    json_array_foreach(json_object_get(form, "fields"), i, f) {
        const char *type = jstr(f, "type");
        if (!strcmp(type, "external") || !oc_form_shown(form, answer, i)) continue;
        json_t *v = json_object_get(answer, jstr(f, "key"));
        int missing = !v || json_is_null(v) || (json_is_string(v) && !*json_string_value(v)) ||
                      (json_is_array(v) && !json_array_size(v));
        if (missing) {
            json_int_t least = json_integer_value(json_object_get(f, "minItems"));
            if (!strcmp(type, "multiselect") && least > 0) {
                snprintf(err, n, "%s: pick at least %lld", label(f), (long long)least);
                return -1;
            }
            if (json_is_true(json_object_get(f, "required"))) { snprintf(err, n, "%s is required", label(f)); return -1; }
            continue;
        }
        if (!strcmp(type, "number") || !strcmp(type, "integer")) {
            int ok, lo, hi;
            double x = num(v, &ok);
            if (!ok) { snprintf(err, n, "%s must be a number", label(f)); return -1; }
            if (!strcmp(type, "integer") && x != floor(x)) { snprintf(err, n, "%s must be a whole number", label(f)); return -1; }
            double mn = num(json_object_get(f, "minimum"), &lo), mx = num(json_object_get(f, "maximum"), &hi);
            if (lo && x < mn) { snprintf(err, n, "%s must be at least %g", label(f), mn); return -1; }
            if (hi && x > mx) { snprintf(err, n, "%s must be at most %g", label(f), mx); return -1; }
        } else if (!strcmp(type, "string")) {
            if (!json_is_string(v)) { snprintf(err, n, "%s must be text", label(f)); return -1; }
            size_t len = strlen(json_string_value(v));
            json_t *mn = json_object_get(f, "minLength"), *mx = json_object_get(f, "maxLength");
            if (mn && len < (size_t)json_integer_value(mn)) { snprintf(err, n, "%s is too short", label(f)); return -1; }
            if (mx && len > (size_t)json_integer_value(mx)) { snprintf(err, n, "%s is too long", label(f)); return -1; }
        } else if (!strcmp(type, "boolean")) {
            if (!json_is_boolean(v)) { snprintf(err, n, "%s must be yes or no", label(f)); return -1; }
        } else if (!strcmp(type, "multiselect")) {
            if (!json_is_array(v)) { snprintf(err, n, "%s must be a list", label(f)); return -1; }
            size_t cnt = json_array_size(v);
            json_t *mn = json_object_get(f, "minItems"), *mx = json_object_get(f, "maxItems");
            if (mn && cnt < (size_t)json_integer_value(mn)) { snprintf(err, n, "%s: pick at least %lld", label(f), (long long)json_integer_value(mn)); return -1; }
            if (mx && cnt > (size_t)json_integer_value(mx)) { snprintf(err, n, "%s: pick at most %lld", label(f), (long long)json_integer_value(mx)); return -1; }
            if (!json_is_true(json_object_get(f, "custom"))) {
                size_t k, o;
                json_t *x, *opt;
                json_array_foreach(v, k, x) {
                    int known = 0;
                    json_array_foreach(json_object_get(f, "options"), o, opt)
                        if (json_is_string(x) && !strcmp(jstr(opt, "value"), json_string_value(x))) known = 1;
                    if (!known) { snprintf(err, n, "%s: unknown choice", label(f)); return -1; }
                }
            }
        }
    }
    if (n) *err = 0;
    return 0;
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
json_t *oc_form_reply(const json_t *form, const json_t *answer)
{
    json_t *out = json_object();
    size_t i;
    json_t *f;
    json_array_foreach(json_object_get(form, "fields"), i, f) {
        if (!strcmp(jstr(f, "type"), "external") || !oc_form_shown(form, answer, i)) continue;
        json_t *v = json_object_get(answer, jstr(f, "key"));
        if (v && !json_is_null(v)) json_object_set(out, jstr(f, "key"), v);
    }
    return json_pack("{s:o}", "answer", out);
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
json_t *oc_form_parse(const json_t *field, const char *text, int *empty)
{
    const char *type = jstr(field, "type");
    *empty = !text || !*text;
    if (*empty) return NULL;
    if (!strcmp(type, "string")) return json_string(text);
    if (!strcmp(type, "number") || !strcmp(type, "integer")) {
        char *end;
        errno = 0;
        double x = strtod(text, &end);
        while (*end == ' ') end++;
        if (errno || *end || end == text || !isfinite(x)) return NULL;
        if (!strcmp(type, "integer")) {
            if (x != floor(x)) return NULL;
            return json_integer((json_int_t)x);
        }
        return json_real(x);
    }
    return NULL;
}
#endif /* OC_BLOOD */
