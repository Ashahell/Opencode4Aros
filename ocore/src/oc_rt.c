/* oc_rt.c - runtime support for generated protocol code. Portable C99:
 * builds for Linux (tests, sanitizers, fuzzing) and AROS. */
#include "oc_rt.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct oc_arena_block {
    oc_arena_block *next;
    size_t size, used;
    /* data follows, 16-byte aligned */
    union { long double ld; void *p; long long ll; } data[];   /* max alignment (C99) */
};

void oc_arena_init(oc_arena *a, size_t block_size)
{
    a->head = NULL;
    a->block_size = block_size ? block_size : 16384;
    a->used_total = 0;
}

void *oc_arena_alloc(oc_arena *a, size_t n)
{
    n = (n + 15u) & ~(size_t)15u;
    if (!a->head || a->head->size - a->head->used < n) {
        size_t sz = n > a->block_size ? n : a->block_size;
        oc_arena_block *b = malloc(sizeof *b + sz);
        if (!b) return NULL;
        b->next = a->head; b->size = sz; b->used = 0;
        a->head = b;
    }
    void *p = (char *)a->head->data + a->head->used;
    a->head->used += n;
    a->used_total += n;
    memset(p, 0, n);
    return p;
}

char *oc_arena_strdup(oc_arena *a, const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = oc_arena_alloc(a, n);
    if (d) memcpy(d, s, n);
    return d;
}

void oc_arena_free(oc_arena *a)
{
    oc_arena_block *b = a->head;
    while (b) { oc_arena_block *n = b->next; free(b); b = n; }
    a->head = NULL; a->used_total = 0;
}

int oc_dec_string(oc_arena *a, json_t *j, const char **out)
{
    if (!json_is_string(j)) return OC_EDECODE;
    *out = oc_arena_strdup(a, json_string_value(j));
    return *out ? OC_OK : OC_ENOMEM;
}

int oc_dec_number(json_t *j, double *out)
{
    if (!json_is_number(j)) return OC_EDECODE;
    *out = json_number_value(j);
    return OC_OK;
}

int oc_dec_int(json_t *j, int64_t *out)
{
    if (json_is_integer(j)) { *out = (int64_t)json_integer_value(j); return OC_OK; }
    if (json_is_real(j)) {              /* JS has one number type: 3.0 is an integer, 3.5 is not */
        double d = json_real_value(j);
        if (!(d >= -9007199254740992.0 && d <= 9007199254740992.0) || d != (double)(int64_t)d) return OC_EDECODE;
        *out = (int64_t)d;
        return OC_OK;
    }
    return OC_EDECODE;
}

int oc_dec_bool(json_t *j, int *out)
{
    if (!json_is_boolean(j)) return OC_EDECODE;
    *out = json_is_true(j);
    return OC_OK;
}

int oc_enum_lookup(const char *const *names, int count, const char *s)
{
    for (int i = 0; i < count; i++)
        if (strcmp(names[i], s) == 0) return i;
    return OC_UNKNOWN;
}

static void buf_grow(oc_buf *b, size_t need)
{
    if (b->len + need + 1 <= b->cap) return;
    size_t cap = b->cap ? b->cap * 2 : 128;
    while (cap < b->len + need + 1) cap *= 2;
    char *p = realloc(b->p, cap);
    if (!p) abort();
    b->p = p; b->cap = cap;
}

void oc_buf_put(oc_buf *b, const char *s)
{
    size_t n = strlen(s);
    buf_grow(b, n);
    memcpy(b->p + b->len, s, n);
    b->len += n; b->p[b->len] = 0;
}

void oc_buf_putn(oc_buf *b, const char *s, size_t n)
{
    buf_grow(b, n);
    memcpy(b->p + b->len, s, n);
    b->len += n; b->p[b->len] = 0;
}

void oc_buf_put_escaped(oc_buf *b, const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            buf_grow(b, 1); b->p[b->len++] = (char)c;
        } else {
            buf_grow(b, 3);
            b->p[b->len++] = '%'; b->p[b->len++] = hex[c >> 4]; b->p[b->len++] = hex[c & 15];
        }
    }
    if (b->p) b->p[b->len] = 0;
}

void oc_buf_query(oc_buf *b, int *first, const char *name, const char *value)
{
    if (!value) return;
    oc_buf_put(b, *first ? "?" : "&");
    *first = 0;
    oc_buf_put_escaped(b, name);
    oc_buf_put(b, "=");
    oc_buf_put_escaped(b, value);
}

void oc_buf_free(oc_buf *b) { free(b->p); b->p = NULL; b->len = b->cap = 0; }

void oc_bytes_free(oc_bytes *b) { if (b) { free(b->p); b->p = NULL; b->n = 0; } }

json_t *oc_enc_string(const char *s) { return s ? json_string(s) : NULL; }

json_t *oc_enc_number(double d)
{
    if (d > -9007199254740992.0 && d < 9007199254740992.0 && d == (double)(json_int_t)d)
        return json_integer((json_int_t)d);
    return json_real(d);
}

int oc_call(oc_client *c, const oc_req *rq, json_t **out, oc_bytes *bytes, oc_err *err)
{
    oc_resp r;
    memset(err, 0, sizeof *err);
    memset(&r, 0, sizeof r);
    *out = NULL;
    if (bytes) { bytes->p = NULL; bytes->n = 0; }
    if (c->send(c->ctx, rq, &r) != 0) {
        err->kind = OC_ERR_TRANSPORT;
        json_decref(r.json); oc_bytes_free(&r.bytes);
        return -1;
    }
    if (r.status < 200 || r.status > 299) {
        err->http_status = r.status;
#ifdef OC_BLOOD
        /* The decision is in Blood under OC_BLOOD (blood/br.blood +
         * glue_rt.c); the string pointers stay in this json_t. */
        void oc_call_error_decision(json_t *j, long status, int *kind, int *has_tag, int *has_msg);
        int kind, has_tag, has_msg;
        oc_call_error_decision(r.json, r.status, &kind, &has_tag, &has_msg);
        err->kind = kind;
        if (has_tag) {
            json_t *tag = json_object_get(r.json, "_tag");
            if (json_is_string(tag)) err->tag = json_string_value(tag);
        }
        if (has_msg) {
            json_t *msg = json_object_get(r.json, "message");
            if (json_is_string(msg)) err->message = json_string_value(msg);
        }
#else
        err->kind = OC_ERR_STATUS;
        json_t *tag = r.json ? json_object_get(r.json, "_tag") : NULL;
        if (json_is_string(tag)) { err->kind = OC_ERR_DECLARED; err->tag = json_string_value(tag); }
        json_t *msg = r.json ? json_object_get(r.json, "message") : NULL;
        if (json_is_string(msg)) err->message = json_string_value(msg);
#endif
        *out = r.json;                  /* caller may inspect the declared error body */
        oc_bytes_free(&r.bytes);
        return -1;
    }
    *out = r.json;
    if (bytes) *bytes = r.bytes; else oc_bytes_free(&r.bytes);
    return 0;
}
