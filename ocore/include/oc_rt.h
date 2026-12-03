/* oc_rt.h - runtime support for generated OpenCode protocol code (ocore-c).
 * Everything decoded from one response lives in one oc_arena and is freed
 * with a single oc_arena_free(): no per-field frees, bounded fragmentation. */
#ifndef OC_RT_H
#define OC_RT_H

#include <stddef.h>
#include <stdint.h>
#include <jansson.h>

typedef struct oc_arena_block oc_arena_block;
typedef struct oc_arena {
    oc_arena_block *head;
    size_t block_size;
    size_t used_total;
} oc_arena;

void  oc_arena_init(oc_arena *a, size_t block_size);
void *oc_arena_alloc(oc_arena *a, size_t n);          /* zeroed, 16-byte aligned */
char *oc_arena_strdup(oc_arena *a, const char *s);
void  oc_arena_free(oc_arena *a);

/* Optional / nullable: absent and null stay distinct (cli-rs rule). */
enum { OC_ABSENT = 0, OC_NULL = 1, OC_PRESENT = 2 };

typedef struct oc_array {
    size_t n;
    void *items;          /* n elements of the generated element type */
} oc_array;

/* Decoder result codes. Unknown fields are ignored; unknown enum strings and
 * unknown union variants decode to OC_UNKNOWN with the raw JSON kept. */
enum { OC_OK = 0, OC_EDECODE = 1, OC_ENOMEM = 2 };
#define OC_UNKNOWN (-1)

typedef struct oc_err {
    int kind;             /* OC_ERR_* */
    long http_status;
    const char *tag;      /* declared error _tag, if any */
    const char *message;
} oc_err;
enum { OC_ERR_NONE = 0, OC_ERR_TRANSPORT, OC_ERR_STATUS, OC_ERR_DECODE, OC_ERR_DECLARED };

/* One request as the generated code hands it to the transport. */
typedef struct oc_req {
    const char *method;          /* "GET", "POST", ... */
    const char *path;            /* path params and query already encoded */
    const char *const *headers;  /* name, value pairs ending in a NULL name; NULL values are skipped */
    json_t *json;                /* JSON body (borrowed), or NULL */
    const void *raw;             /* non-JSON body, or NULL */
    size_t raw_len;
    const char *raw_type;        /* content type of raw */
} oc_req;

/* Raw response bytes (octet-stream endpoints). Free with oc_bytes_free. */
typedef struct oc_bytes { unsigned char *p; size_t n; } oc_bytes;
void oc_bytes_free(oc_bytes *b);

/* What the transport returns: the status, and the body as parsed JSON when it is JSON,
 * otherwise as bytes (malloc'd). The caller owns both. */
typedef struct oc_resp {
    long status;
    json_t *json;
    oc_bytes bytes;
} oc_resp;

/* Transport hook implemented by oc_net (curl) or by the replay transport in tests.
 * Returns 0 when a response arrived (any status), nonzero on transport failure. */
typedef int (*oc_transport_fn)(void *ctx, const oc_req *req, oc_resp *resp);

typedef struct oc_client {
    oc_transport_fn send;
    void *ctx;
} oc_client;

/* Helpers used by generated code. */
int oc_dec_string(oc_arena *a, json_t *j, const char **out);
int oc_dec_number(json_t *j, double *out);
int oc_dec_int(json_t *j, int64_t *out);
int oc_dec_bool(json_t *j, int *out);
int oc_enum_lookup(const char *const *names, int count, const char *s);
json_t *oc_enc_string(const char *s);       /* NULL -> NULL (field left out) */
json_t *oc_enc_number(double d);            /* integral values stay JSON integers (JS numbers) */

/* Path building with percent-encoding of parameter values. */
typedef struct oc_buf { char *p; size_t len, cap; } oc_buf;
void oc_buf_put(oc_buf *b, const char *s);
void oc_buf_putn(oc_buf *b, const char *s, size_t n);
void oc_buf_put_escaped(oc_buf *b, const char *s);
void oc_buf_query(oc_buf *b, int *first, const char *name, const char *value);
void oc_buf_free(oc_buf *b);

/* Sends rq. 2xx: *out = JSON body (or bytes into *bytes when given), returns 0.
 * Otherwise returns -1 with err filled; *out may hold a declared error body. */
int oc_call(oc_client *c, const oc_req *rq, json_t **out, oc_bytes *bytes, oc_err *err);

#endif
