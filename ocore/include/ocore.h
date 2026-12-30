/* ocore.h - the public face of the OpenCode client core. One oc_core holds the network task
 * (oc_net.h), the event-fed store (oc_store.h) and a client for the generated API calls.
 *
 *   oc_core_cfg cfg = { .base = "http://host:4096", .password = token };
 *   oc_core *c = oc_init(&cfg);
 *   oc_events_signal(c, FindTask(NULL), sigbit);     // AROS: Signal() on news
 *   oc_connect(c);
 *   for (;;) { Wait(1 << sigbit | ...); unsigned what = oc_pump(c); redraw(what); }
 *   ocapi_session_list(oc_api(c), &in, arena, &doc, &out, &err);   // generated, blocking
 *   oc_free(c);
 *
 * Everything except oc_api() calls runs on the owner's task; the API calls block that task
 * until the answer arrives, so a UI sends long ones from a worker or with oc_send(). */
#ifndef OCORE_H
#define OCORE_H

#include "oc_rt.h"
#include "oc_net.h"
#include "oc_store.h"
#include "oc_local.h"
#include "oc_api.h"

typedef struct oc_core oc_core;

typedef struct oc_core_cfg {
    const char *base, *user, *password, *cafile;
    const char *directory;      /* the store's location; NULL: ask the server (/api/location) */
} oc_core_cfg;

oc_core  *oc_init(const oc_core_cfg *cfg);
int       oc_connect(oc_core *c);          /* starts the task and the event stream; 0 or -1 */

/* Why the last oc_connect() failed; OC_WHY_OK after one that worked. */
enum oc_why {
    OC_WHY_OK = 0,
    OC_WHY_START,       /* the network task did not start, or no memory */
    OC_WHY_NO_STACK,    /* no TCP/IP stack is running */
    OC_WHY_ADDRESS,     /* the address is not a valid URL */
    OC_WHY_NO_HOST,     /* no such host name */
    OC_WHY_NO_SERVER,   /* nothing answers there */
    OC_WHY_PASSWORD,    /* 401 */
    OC_WHY_SERVER,      /* the server answered with an error (5xx) */
    OC_WHY_NOT_OPENCODE /* something else answered */
};
int       oc_connect_why(oc_core *c);
int       oc_why_of(const char *base, const oc_net_reply *r);  /* for a reply to GET /api/location */
/* AROS: task (struct Task *) gets 1 << sigbit when there is news; POSIX: fn(ctx) runs on the
 * network thread. Set before oc_connect(). */
void      oc_events_signal(oc_core *c, void *task, int sigbit);
void      oc_events_callback(oc_core *c, void (*fn)(void *), void *ctx);

/* Folds the events that arrived, answers the store's reads, delivers replies to oc_send()
 * callbacks. Returns the oc_store_touch bits that changed (0: nothing). */
unsigned  oc_pump(oc_core *c);

/* Non-blocking request; done(ctx, reply) runs inside oc_pump() and must not free reply. */
uint64_t  oc_send(oc_core *c, const char *method, const char *path, json_t *json,
                  void (*done)(void *ctx, const oc_net_reply *r), void *ctx);

oc_client *oc_api(oc_core *c);             /* for the generated ocapi_* calls */
oc_store  *oc_core_store(oc_core *c);
const char *oc_core_directory(oc_core *c);   /* the location's directory, NULL before oc_connect() */
oc_net    *oc_core_net(oc_core *c);
void       oc_free(oc_core *c);

#endif
