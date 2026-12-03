/* oc_ws.h - one WebSocket on its own task (a thread on POSIX), seen as two bounded queues:
 * frames out (oc_ws_send) and messages in (oc_ws_take). Ported from upstream cli-rs
 * crates/api/src/ws.rs. Used for the PTY (binary), client MCP (text) and, in Phase 5, the
 * machine link.
 *   - The socket has its own task because on AROS a bsdsocket base, and so a curl socket,
 *     belongs to the task that opened it.
 *   - Incoming ends with exactly one OC_WS_CLOSED or OC_WS_FAILED. A stream that ends
 *     without a close frame counts as closed, as in cli-rs (Bun fires `close` alone).
 *   - When the owner holds `queue` unread messages the task stops reading the socket, so a
 *     slow owner slows the server instead of filling memory.
 *   - oc_ws_close() sends what is queued, then a close frame (code 1000 when cfg.close_normal,
 *     empty otherwise), and gives the peer OC_WS_CLOSE_GRACE_MS to answer. */
#ifndef OC_WS_H
#define OC_WS_H

#include <stddef.h>

#define OC_WS_QUEUE 256
#define OC_WS_CLOSE_GRACE_MS 1000
#define OC_WS_MAX_MESSAGE (4u << 20)

typedef struct oc_ws oc_ws;

typedef struct oc_ws_cfg {
    const char *url;                /* ws:// or wss:// (see oc_ws_url) */
    const char *const *headers;     /* name, value pairs ending in a NULL name; may be NULL */
    const char *user, *password;    /* Basic auth in the handshake; password NULL for none */
    const char *cafile;             /* PEM bundle for wss; NULL: curl's default */
    int queue;                      /* incoming messages the owner may hold unread; 0 = OC_WS_QUEUE */
    size_t max_message;             /* larger incoming messages fail the socket; 0 = OC_WS_MAX_MESSAGE */
    int close_normal;               /* close with code 1000 (text sockets) instead of an empty frame */
    long connect_timeout_ms;        /* 0 = 5000 */
    void (*notify)(void *ctx);      /* runs on the socket's task: a message is ready or the state changed */
    void *notify_ctx;
} oc_ws_cfg;

enum oc_ws_kind { OC_WS_TEXT = 1, OC_WS_BINARY, OC_WS_CLOSED, OC_WS_FAILED };
enum oc_ws_state { OC_WS_CONNECTING, OC_WS_OPEN, OC_WS_ENDED };

typedef struct oc_ws_msg {
    int kind;                       /* enum oc_ws_kind */
    size_t len;
    struct oc_ws_msg *next;
    char data[];                    /* len bytes and a NUL; for OC_WS_FAILED the error text */
} oc_ws_msg;

/* Starts the task, which connects; any failure arrives as OC_WS_FAILED. NULL only when
 * memory or the task could not be had. */
oc_ws *oc_ws_open(const oc_ws_cfg *cfg);
/* Queues one message (copied); any task. 0, -1 once the socket has ended or is closing,
 * -2 when OC_WS_QUEUE frames are already waiting (try again after a notify). */
int    oc_ws_send(oc_ws *w, int kind, const void *data, size_t len);
oc_ws_msg *oc_ws_take(oc_ws *w);    /* oldest incoming message, or NULL */
void   oc_ws_msg_free(oc_ws_msg *m);
int    oc_ws_state(oc_ws *w);       /* enum oc_ws_state */
/* HTTP status of a refused handshake (0 when none), for telling 401 from a dead server. */
long   oc_ws_http_status(oc_ws *w);
/* Closes as described above and waits for the task to end. Messages already received
 * stay takeable. Must not run on the socket's task (notify). */
void   oc_ws_close(oc_ws *w);
void   oc_ws_free(oc_ws *w);        /* oc_ws_close, then frees what is left */

/* The socket URL for `path` (relative, no leading slash) under `base`: a path prefix and
 * the query on `base` are kept, `query` (key, value pairs ending in a NULL key, values
 * percent-encoded here) set in order, replacing a key already there, and http/https
 * become ws/wss. malloc'd; NULL on a malformed base. */
char  *oc_ws_url(const char *base, const char *path, const char *const *query);

#endif
