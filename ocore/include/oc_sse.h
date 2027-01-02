/* oc_sse.h - the event stream without I/O: an incremental text/event-stream parser, a
 * bounded batch queue that merges adjacent deltas, and the connection policy (idle timeout,
 * reconnect delay, resync). Ported from upstream cli-rs crates/api/src/events.rs and
 * transport.rs. The network task (oc_net) feeds bytes and the clock in; nothing here blocks. */
#ifndef OC_SSE_H
#define OC_SSE_H

#include <jansson.h>
#include <stddef.h>
#include <stdint.h>

/* ---- parser ---- */
#define OC_SSE_MAX_EVENT (4u << 20)   /* one event's data; larger events fail the stream */

typedef struct oc_sse_parser {
    char *line; size_t line_len, line_cap;
    char *data; size_t data_len, data_cap;
    char event[64], id[128];
    int has_data, cr, failed;
    long retry_ms;                    /* last "retry:" field, -1 when none */
    void (*on_event)(void *ctx, const char *event, const char *id, const char *data, size_t len);
    void (*on_comment)(void *ctx);   /* keepalive (": heartbeat") */
    void *ctx;
} oc_sse_parser;

void oc_sse_init(oc_sse_parser *p, void (*on_event)(void *, const char *, const char *, const char *, size_t),
                 void (*on_comment)(void *), void *ctx);
/* Returns 0, or -1 once the stream broke a limit (then every later call fails too). */
int  oc_sse_feed(oc_sse_parser *p, const char *buf, size_t n);
void oc_sse_reset(oc_sse_parser *p);  /* new connection: drop partial input */
void oc_sse_free(oc_sse_parser *p);

/* ---- batches ---- */
typedef struct oc_batch { json_t *events; struct oc_batch *next; } oc_batch;   /* events: array */

typedef struct oc_evq {
    json_t *cur;                      /* the batch being collected (C build only) */
    oc_batch *head, *tail;
    int n, limit;                     /* batches queued, and the most the consumer may hold */
    int overflow;                     /* set when a flush found the queue full */
    uint64_t merged, events;
    /* Under OC_BLOOD the queue is serialized state (blood/be.blood);
     * the fields above stay as a cache, and these hold the state. */
    unsigned char *blood_state;
    size_t blood_state_len;
    int blood_has_cur;                /* cur is non-empty, per the last stats */
} oc_evq;

/* Whether a batch is being collected (the cur check in the C build). */
int oc_evq_has_cur(const oc_evq *q);

void oc_evq_init(oc_evq *q, int limit);
/* Adds one event (reference taken); merges it into the previous one when both continue
 * the same delta stream. */
void oc_evq_push(oc_evq *q, json_t *event);
/* Ends the current batch. Returns -1 (and sets overflow) when the queue is full: the
 * stream must be dropped so the next server.connected resynchronizes. */
int  oc_evq_flush(oc_evq *q);
oc_batch *oc_evq_pop(oc_evq *q);      /* caller frees with oc_batch_free */
void oc_batch_free(oc_batch *b);
void oc_evq_clear(oc_evq *q);         /* a dropped stream: what it held is stale */
void oc_evq_free(oc_evq *q);
/* Folds `next` into `prev` when both are deltas of the same part; 1 when merged. */
int  oc_event_merge(json_t *prev, json_t *next);

/* ---- connection policy ---- */
enum oc_conn_status { OC_CONN_CONNECTING, OC_CONN_CONNECTED, OC_CONN_RECONNECTING };
enum oc_conn_action { OC_ACT_NONE, OC_ACT_OPEN, OC_ACT_DROP };

typedef struct oc_conn_opts {
    long flush_ms, idle_ms, connect_ms, reconnect_ms, stall_grace_ms;
} oc_conn_opts;
extern const oc_conn_opts oc_conn_defaults;   /* 10, 45000, 2000, 1000, 1000 (upstream Options) */

typedef struct oc_conn {
    oc_conn_opts o;
    int status, attempt, open;
    int64_t opened_at, last_activity, next_open;
    int skip_delay;                   /* a fresh server resolution: reconnect at once */
    char error[128];
} oc_conn;

void oc_conn_init(oc_conn *c, const oc_conn_opts *o, int64_t now);
int  oc_conn_poll(oc_conn *c, int64_t now);            /* what to do now: OPEN, DROP or NONE */
void oc_conn_opened(oc_conn *c, int64_t now);          /* the stream is open */
void oc_conn_activity(oc_conn *c, int64_t now);        /* any bytes, comments included */
void oc_conn_connected(oc_conn *c);                    /* server.connected arrived */
void oc_conn_closed(oc_conn *c, int64_t now, const char *why, int resolved);
int64_t oc_conn_deadline(const oc_conn *c);            /* next time oc_conn_poll may act */

#endif
