/* oc_store.h - client data store, a C port of upstream cli-rs `opencode-store`
 * (packages/cli-rs/crates/store), checked against upstream's fold oracle
 * (packages/cli-rs/parity/fixtures/F.7/folds.json).
 *
 * The store is a plain state machine. Nothing here blocks, locks or does I/O:
 *   - oc_store_apply() folds one server event (a decoded V2Event as JSON);
 *   - the store asks for reads it needs (oc_store_take_request());
 *   - whoever owns the network runs them and hands the answer back (oc_store_complete()).
 * Items are kept as the server's JSON (jansson), in the shapes of the protocol schemas
 * (SessionInfo, SessionMessageInfo, ...). Readers get borrowed references that stay valid
 * until the next call that changes the store.
 *
 * Every change bumps the revision and is recorded in a change log of OC_STORE_LOG entries;
 * oc_store_changes_since() tells a view what to redraw. */
#ifndef OC_STORE_H
#define OC_STORE_H

#include <jansson.h>
#include <stdint.h>

typedef struct oc_store oc_store;

/* ---- reads the store asks for ---- */
enum oc_store_read {
    OC_READ_SESSION = 1,   /* GET /api/session/{id} */
    OC_READ_MESSAGES,      /* GET /api/session/{id}/message?limit=&order=desc (newest page) */
    OC_READ_MESSAGE,       /* GET /api/session/{id}/message/{message} */
    OC_READ_PENDING,       /* GET /api/session/{id}/inbox */
    OC_READ_PERMISSIONS,   /* GET /api/session/{id}/permission */
    OC_READ_FORMS,         /* GET /api/session/{id}/form */
    OC_READ_GLOBAL_FORMS,  /* GET /api/form?location */
    OC_READ_ACTIVE,        /* GET /api/session/active */
    OC_READ_PROJECTS,      /* GET /api/project */
    OC_READ_CATALOG,       /* GET a location catalog, see enum oc_catalog */
};

enum oc_catalog {
    OC_CAT_INFO, OC_CAT_VCS, OC_CAT_USAGE, OC_CAT_AGENT, OC_CAT_COMMAND, OC_CAT_CONFIG,
    OC_CAT_INTEGRATION, OC_CAT_MCP, OC_CAT_MCP_RESOURCE, OC_CAT_MODEL, OC_CAT_PROVIDER,
    OC_CAT_REFERENCE, OC_CAT_SKILL, OC_CAT_SHELL, OC_CAT_WEBSEARCH,
    OC_CAT_COUNT
};

#define OC_STORE_QUERY 4
typedef struct oc_store_req {
    int kind;                       /* enum oc_store_read */
    int catalog;                    /* OC_READ_CATALOG */
    uint64_t token;                 /* matches the completion to the read */
    char session[96];
    char message[96];
    const char *method;             /* "GET" */
    char path[256];                 /* not escaped; oc_store_req_url() escapes */
    const char *qk[OC_STORE_QUERY]; /* query pairs, sorted by key */
    char qv[OC_STORE_QUERY][256];
    int nq;
} oc_store_req;

/* ---- what changed ---- */
enum oc_store_touch {
    OC_TOUCH_SESSION  = 1 << 0,     /* a session's info, or the session list */
    OC_TOUCH_MESSAGES = 1 << 1,     /* a transcript */
    OC_TOUCH_PENDING  = 1 << 2,     /* the inbox */
    OC_TOUCH_PERMS    = 1 << 3,
    OC_TOUCH_FORMS    = 1 << 4,
    OC_TOUCH_STATUS   = 1 << 5,
    OC_TOUCH_PROJECTS = 1 << 6,
    OC_TOUCH_LOCATION = 1 << 7,     /* location info, catalogs, shells */
    OC_TOUCH_ALL      = 0xff
};
#define OC_STORE_LOG 256

typedef struct oc_store_change {
    uint64_t rev;
    unsigned what;                  /* enum oc_store_touch bits */
    char session[96];               /* "" when not about one session */
} oc_store_change;

oc_store *oc_store_new(const char *directory);
void      oc_store_free(oc_store *s);

/* Folds one event (a V2Event object). Unknown event types are ignored. */
void oc_store_apply(oc_store *s, json_t *event);

/* Pops the oldest read the store wants; 0 when there is none. */
int  oc_store_take_request(oc_store *s, oc_store_req *out);
/* Hands back the answer to a read: HTTP status and the decoded JSON body (borrowed). A
 * transport failure is status 0 and body NULL. */
void oc_store_complete(oc_store *s, const oc_store_req *rq, long status, json_t *body);
/* "GET /api/x?k=v" (not escaped; for logs and tests). */
void oc_store_req_line(const oc_store_req *rq, char *buf, size_t n);
/* "/api/x?k=v" with path segments and query escaped, for the transport. */
void oc_store_req_url(const oc_store_req *rq, char *buf, size_t n);

/* Reads that views start (each queues requests). */
void oc_store_sync_session(oc_store *s, const char *session);
void oc_store_sync_messages(oc_store *s, const char *session);
void oc_store_sync_pending(oc_store *s, const char *session);
void oc_store_sync_permissions(oc_store *s, const char *session);
void oc_store_sync_forms(oc_store *s, const char *session);   /* NULL: global forms of the location */
void oc_store_sync_catalog(oc_store *s, int catalog);
void oc_store_sync_location(oc_store *s);                      /* info and every catalog */

/* ---- reading ---- */
json_t     *oc_store_sessions(oc_store *s);                    /* object id -> SessionInfo */
json_t     *oc_store_session(oc_store *s, const char *id);     /* NULL when not loaded */
int         oc_store_missing(oc_store *s, const char *id);     /* deleted or not found */
json_t     *oc_store_family(oc_store *s, const char *id);      /* new reference: ids with the same root */
int         oc_store_running(oc_store *s, const char *id);
json_t     *oc_store_messages(oc_store *s, const char *id);    /* array, NULL when no transcript */
int         oc_store_more(oc_store *s, const char *id);        /* older messages exist */
int         oc_store_stale(oc_store *s, const char *id);       /* a reconnect since its last head read: read it again */
json_t     *oc_store_pending(oc_store *s, const char *id);     /* array, NULL when none */
json_t     *oc_store_permissions(oc_store *s, const char *id); /* array, NULL when not read */
json_t     *oc_store_forms(oc_store *s, const char *owner);    /* owner = session id or "global" */
json_t     *oc_store_projects(oc_store *s);                    /* object id -> Project */
json_t     *oc_store_catalog(oc_store *s, int catalog);        /* NULL when not read */
json_t     *oc_store_shells(oc_store *s);                      /* array of ShellInfo + location */

uint64_t    oc_store_revision(oc_store *s);
/* Calls fn for every change after `rev`, oldest first. Returns 0, or -1 when `rev` is older
 * than the log (the caller must redraw everything). */
int oc_store_changes_since(oc_store *s, uint64_t rev,
                           void (*fn)(void *ctx, const oc_store_change *c), void *ctx);

extern const char *const oc_catalog_names[OC_CAT_COUNT];

#endif
