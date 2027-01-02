/* glue_local.c - the document operations of ocore/src/oc_local.c,
 * unchanged, on top of the Blood library (blood/bo.blood). The
 * glue dumps the settings doc, calls the Blood export (size-first,
 * trap-checked under ocb_lock), and replaces the doc's contents
 * with the result in place. File load/save and oc_local_server
 * (a borrowed pointer into the doc) stay in C. */
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "oc_local.h"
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

/* Call a (json in -> json out) export twice; on success the new
 * doc text goes into `out` (malloc'd, caller frees). */
static int doc_call(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t,
                                  const uint8_t *, size_t, const uint8_t *, size_t,
                                  const uint8_t *, size_t, uint8_t *, size_t),
                    const char *d, size_t dl,
                    const char *a1, size_t a1l, const char *a2, size_t a2l,
                    const char *a3, size_t a3l, const char *a4, size_t a4l,
                    char **out)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(d ? d : ""), dl, (const uint8_t *)(a1 ? a1 : ""), a1l,
           (const uint8_t *)(a2 ? a2 : ""), a2l, (const uint8_t *)(a3 ? a3 : ""), a3l,
           (const uint8_t *)(a4 ? a4 : ""), a4l, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    char *buf = malloc((size_t)r + 1);
    if (!buf) return -1;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(d ? d : ""), dl, (const uint8_t *)(a1 ? a1 : ""), a1l,
                    (const uint8_t *)(a2 ? a2 : ""), a2l, (const uint8_t *)(a3 ? a3 : ""), a3l,
                    (const uint8_t *)(a4 ? a4 : ""), a4l, (uint8_t *)buf, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(buf); return -1; }
    buf[r] = 0;
    *out = buf;
    return 0;
}

static void replace_doc(json_t *doc, char *text)
{
    json_t *fresh = json_loadb(text, strlen(text), 0, NULL);
    free(text);
    if (!fresh || !json_is_object(fresh)) { json_decref(fresh); return; }
    json_object_clear(doc);
    const char *key; json_t *v;
    json_object_foreach(fresh, key, v) json_object_set_new(doc, key, json_incref(v));
    json_decref(fresh);
}

void oc_local_set_server(json_t *doc, const char *name, const char *base,
                         const char *user, const char *password)
{
    char *d = dump_json(doc);
    char *out = NULL;
    if (doc_call(bo_set_server, d, d ? strlen(d) : 0,
                 name, strlen(name), base, strlen(base),
                 user ? user : "", user ? strlen(user) : 0,
                 password ? password : "", password ? strlen(password) : 0, &out) == 0)
        replace_doc(doc, out);
    free(d);
}

void oc_local_set_pick(json_t *doc, const char *base, const char *kind, const char *value)
{
    if (!doc || !base || !kind || !value) return;
    char *d = dump_json(doc);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bo_set_pick((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                    (const uint8_t *)base, strlen(base), (const uint8_t *)kind, strlen(kind),
                    (const uint8_t *)value, strlen(value), (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(d); return; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(d); return; }
    ocb_enter();
    int64_t r2 = bo_set_pick((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                             (const uint8_t *)base, strlen(base), (const uint8_t *)kind, strlen(kind),
                             (const uint8_t *)value, strlen(value), (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(out); return; }
    out[r] = 0;
    replace_doc(doc, out);
}

int oc_local_remove_server(json_t *doc, const char *name)
{
    char *d = dump_json(doc);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bo_remove_server((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                         (const uint8_t *)name, strlen(name), (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(d); return 0; }
    char *buf = malloc((size_t)r + 1);
    if (!buf) { free(d); return 0; }
    ocb_enter();
    int64_t r2 = bo_remove_server((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                                  (const uint8_t *)name, strlen(name), (uint8_t *)buf, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(buf); return 0; }
    int removed = buf[0] != 0;
    buf[r] = 0;
    replace_doc(doc, buf + 1);
    return removed;
}

const char *oc_local_pick(json_t *doc, const char *base, const char *kind)
{
    static char buf[512];
    char *d = dump_json(doc);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bo_pick((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                (const uint8_t *)(base ? base : ""), base ? strlen(base) : 0,
                (const uint8_t *)(kind ? kind : ""), kind ? strlen(kind) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r < 0) return "";
    char *s = malloc((size_t)r + 1);
    if (!s) return "";
    d = dump_json(doc);
    ocb_enter();
    int64_t r2 = bo_pick((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                         (const uint8_t *)(base ? base : ""), base ? strlen(base) : 0,
                         (const uint8_t *)(kind ? kind : ""), kind ? strlen(kind) : 0, (uint8_t *)s, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(s); return ""; }
    s[r] = 0;
    snprintf(buf, sizeof buf, "%s", s);
    free(s);
    return buf;
}
