/* glue_form.c - the form rules of app/oc_form.c, unchanged, on top
 * of the Blood library (blood/bf.blood). The glue dumps each
 * json_t* with json_dumps, calls the Blood export (size-first,
 * trap-checked under ocb_lock), and copies the result back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "oc_form.h"
#include "ocb.h"
#include "ocb_lock.h"

static char *dump_json(const json_t *j)
{
    if (!j) return NULL;
    if (json_is_string(j)) {
        const char *v = json_string_value(j);
        size_t cap = strlen(v) * 6 + 3, len = 0;
        char *out = malloc(cap);
        if (!out) return NULL;
        out[len++] = '"';
        for (const unsigned char *p = (const unsigned char *)v; *p; p++) {
            if (*p == '"' || *p == '\\') { out[len++] = '\\'; out[len++] = *p; }
            else if (*p < 0x20) { len += snprintf(out + len, cap - len, "\\u%04x", *p); }
            else out[len++] = *p;
        }
        out[len++] = '"'; out[len] = 0;
        return out;
    }
    return json_dumps(j, 0);
}

/* (json, json) -> json export, size-first. */
static json_t *call_json2(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t),
                          const char *a, size_t al, const char *b, size_t bl)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(a ? a : ""), al, (const uint8_t *)(b ? b : ""), bl, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    char *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(a ? a : ""), al, (const uint8_t *)(b ? b : ""), bl, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    json_t *v = json_loadb(out, (size_t)r, 0, NULL);
    free(out);
    return v;
}

json_t *oc_form_defaults(const json_t *form)
{
    char *d = dump_json(form);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bf_defaults((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(d); return json_object(); }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(d); return json_object(); }
    ocb_enter();
    int64_t r2 = bf_defaults((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(out); return json_object(); }
    out[r] = 0;
    json_t *v = json_loadb(out, (size_t)r, 0, NULL);
    free(out);
    return v ? v : json_object();
}

int oc_form_shown(const json_t *form, const json_t *answer, size_t i)
{
    char *f = dump_json(form), *a = dump_json(answer);
    ocb_enter();
    int64_t v = bf_shown((const uint8_t *)(f ? f : ""), f ? strlen(f) : 0,
                         (const uint8_t *)(a ? a : ""), a ? strlen(a) : 0, (int64_t)i);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(f); free(a);
    return trap == 0 && v != 0;
}

int oc_form_check(const json_t *form, const json_t *answer, char *err, size_t n)
{
    char *f = dump_json(form), *a = dump_json(answer);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bf_check((const uint8_t *)(f ? f : ""), f ? strlen(f) : 0,
                 (const uint8_t *)(a ? a : ""), a ? strlen(a) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0) { free(f); free(a); if (n) *err = 0; return 0; }
    if (r == 0) { free(f); free(a); if (n) *err = 0; return 0; }
    if (r > 0) { free(f); free(a); if (n) *err = 0; return -1; }
    /* error: -len, err string in out */
    char *out = malloc((size_t)(-r) + 1);
    if (!out) { free(f); free(a); if (n) *err = 0; return -1; }
    ocb_enter();
    int64_t r2 = bf_check((const uint8_t *)(f ? f : ""), f ? strlen(f) : 0,
                          (const uint8_t *)(a ? a : ""), a ? strlen(a) : 0, (uint8_t *)out, (size_t)(-r));
    trap = blood_last_trap_code();
    ocb_leave();
    free(f); free(a);
    if (trap != 0 || r2 != r) { free(out); if (n) *err = 0; return -1; }
    out[-r] = 0;
    if (n) snprintf(err, n, "%s", out);
    free(out);
    return -1;
}

json_t *oc_form_reply(const json_t *form, const json_t *answer)
{
    char *f = dump_json(form), *a = dump_json(answer);
    json_t *v = call_json2(bf_reply, f, f ? strlen(f) : 0, a, a ? strlen(a) : 0);
    free(f); free(a);
    return v ? v : json_pack("{s:o}", "answer", json_object());
}

json_t *oc_form_parse(const json_t *field, const char *text, int *empty)
{
    char *f = dump_json(field);
    const uint8_t emptyb[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bf_parse((const uint8_t *)(f ? f : ""), f ? strlen(f) : 0,
                 (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0, (uint8_t *)emptyb, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(f); *empty = !text || !*text; return NULL; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(f); *empty = !text || !*text; return NULL; }
    ocb_enter();
    int64_t r2 = bf_parse((const uint8_t *)(f ? f : ""), f ? strlen(f) : 0,
                          (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(f);
    if (trap != 0 || r2 != r) { free(out); *empty = !text || !*text; return NULL; }
    *empty = out[0] != 0;
    if (r == 1) { free(out); return NULL; }
    /* json_loadb rejects a bare scalar on this jansson: wrap in an array */
    char *wrap = malloc((size_t)r + 3);
    if (!wrap) { free(out); return NULL; }
    wrap[0] = '[';
    memcpy(wrap + 1, out + 1, (size_t)r - 1);
    wrap[r] = ']'; wrap[r + 1] = 0;
    json_t *arr = json_loadb(wrap, (size_t)r + 1, 0, NULL);
    free(wrap); free(out);
    if (!arr || !json_is_array(arr) || !json_array_size(arr)) { json_decref(arr); return NULL; }
    json_t *v = json_array_get(arr, 0);
    json_incref(v);
    json_decref(arr);
    return v;
}
