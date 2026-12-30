/* oc_net.h - the network task. One exec task (a thread on POSIX) owns a curl multi handle
 * and every socket; nothing else in the program touches the network (on AROS a bsdsocket
 * base belongs to the task that opened it).
 *   - Requests are queued with oc_net_send() from any task; their replies come back through
 *     oc_net_take(), and the notify callback runs (on the network task) when one is ready.
 *     On AROS notify typically Signal()s the UI task.
 *   - With cfg.events set, the task keeps GET /api/event open: SSE parsing, batching with
 *     delta merging, idle timeout and reconnect (oc_sse.h). Batches come back through
 *     oc_net_take_batch(); every stream starts with server.connected, which tells the
 *     store to resynchronize.
 *   - A request that may have reached the server is never sent again: its failure is
 *     reported as OC_NET_EMAYBE. 401 is reported as OC_NET_EAUTH and also through
 *     oc_net_state(), so the owner can find the server or its password again
 *     (oc_net_set_auth()). */
#ifndef OC_NET_H
#define OC_NET_H

#include <jansson.h>
#include <stddef.h>
#include <stdint.h>
#include <curl/curl.h>
#include "oc_sse.h"

typedef struct oc_net oc_net;

typedef struct oc_net_cfg {
    const char *base;           /* "http://host:port" */
    const char *user;           /* Basic auth user, "opencode" */
    const char *password;       /* server password or pairing token; NULL for none */
    const char *cafile;         /* PEM bundle for https; NULL: curl's default */
    int events;                 /* keep /api/event open */
    long request_timeout_ms;    /* whole-request limit; 0 = 30000 */
    const oc_conn_opts *stream; /* NULL: oc_conn_defaults */
    int queue;                  /* event batches the owner may hold unread; 0 = 256 */
    void (*notify)(void *ctx);  /* runs on the network task: a reply or batch is ready */
    void *notify_ctx;
} oc_net_cfg;

enum oc_net_err {
    OC_NET_OK = 0,
    OC_NET_ECONNECT,            /* not sent: resolve/connect failed; safe to send again */
    OC_NET_EMAYBE,              /* may have reached the server: do not resend blindly */
    OC_NET_EAUTH,               /* 401 */
    OC_NET_ESTOPPED,            /* the task stopped before the request ran */
    OC_NET_ENOMEM,
};

typedef struct oc_net_reply {
    uint64_t id;                /* oc_net_send()'s return */
    void *tag;
    int err;                    /* enum oc_net_err */
    long status;                /* HTTP status, 0 when none */
    int curl;                   /* the CURLcode; 0 when the request did not run */
    char *body; size_t len;     /* response body, NUL-terminated */
    char ctype[64];
    char error[CURL_ERROR_SIZE];  /* curl's text for err != OK */
    struct oc_net_reply *next;
} oc_net_reply;

typedef struct oc_net_state {
    int stream;                 /* enum oc_conn_status */
    int attempt;
    int auth_failed;            /* a 401 since the last oc_net_set_auth() */
    uint64_t requests, replies, events, merged, batches, reconnects, overflows, bytes_in;
    char error[128];
} oc_net_state;

oc_net *oc_net_new(const oc_net_cfg *cfg);
int     oc_net_start(oc_net *n);            /* 0, or -1 when the task did not start */
void    oc_net_stop(oc_net *n);             /* ends the task; queued requests fail ESTOPPED */
void    oc_net_free(oc_net *n);

/* Queues a request; any task. `path` is the escaped path+query ("/api/x?y=1"). `body`
 * (copied) may be NULL. Returns the request id (never 0), or 0 on allocation failure. */
uint64_t oc_net_send(oc_net *n, const char *method, const char *path, const char *ctype,
                     const void *body, size_t len, void *tag);
/* JSON convenience: body = json_dumps(json), NULL for none. */
uint64_t oc_net_send_json(oc_net *n, const char *method, const char *path, json_t *json, void *tag);

/* Blocking: queues the request and waits for its reply (which does not go through
 * oc_net_take). `headers`: name, value pairs ending in a NULL name. NULL on allocation
 * failure. Must not run on the network task (notify). */
oc_net_reply *oc_net_call(oc_net *n, const char *method, const char *path, const char *const *headers,
                          const char *ctype, const void *body, size_t len);
/* oc_transport_fn (oc_rt.h) over oc_net_call, ctx = the oc_net: the generated ocapi_* calls. */
struct oc_req; struct oc_resp;
int oc_net_transport(void *ctx, const struct oc_req *rq, struct oc_resp *resp);

oc_net_reply *oc_net_take(oc_net *n);       /* oldest finished reply, or NULL */
void          oc_net_reply_free(oc_net_reply *r);
oc_batch     *oc_net_take_batch(oc_net *n); /* oldest event batch, or NULL; oc_batch_free() */

void oc_net_set_auth(oc_net *n, const char *user, const char *password);
void oc_net_state_get(oc_net *n, oc_net_state *out);

/* Pairing: redeems /auth/connect/{code} (as JSON) and returns the session token to use as
 * the password (malloc'd), or NULL. Blocking; call it before oc_net_start(). */
char *oc_pair(const char *base, const char *code, const char *cafile, char *err, size_t errlen);

#endif
