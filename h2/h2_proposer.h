/* h2_proposer.h - an improver session with file access in an isolated context workspace (a
 * port of harness2/core/proposer.py, google-research/harness2 1cfe254, Copyright 2026 Google
 * LLC, Apache License 2.0), on the OpenCode channel only and through a server: the context
 * files, MISSION.md and opencode.json are written into a fresh workspace directory on the
 * server's machine, a session located there gets the fixed prompt, and the reply is
 * output/answer.md or else the session's final text. Calls are audited and cached locally.
 *
 *   h2_channel ch = { .model = "opencode/big-pickle", .workroot = "/srv/h2", .steps = 120, .timeout = 3600 };
 *   h2_reply r;
 *   if (h2_propose(net, &ch, mission, "", context_files, "inv1.a1", "context/harness", 0, &r) == 0)
 *       ... r.text, r.workspace (rel -> text below context/harness)
 *   h2_reply_free(&r); */
#ifndef H2_PROPOSER_H
#define H2_PROPOSER_H

#include <jansson.h>
#include "oc_net.h"

typedef struct h2_channel {
    const char *model;          /* "provider/model"; NULL: the server's default */
    const char *workroot;       /* absolute directory on the server's machine */
    const char *audit_dir;      /* local audit trail and cache; NULL: none */
    int steps;                  /* agent.build.steps, 0: 120 */
    long timeout;               /* seconds per session, 0: 3600 */
    int attempts;               /* transport attempts, 0: 2 */
    long retry_ms;              /* pause before attempt a: retry_ms * (a - 1); <0: 10000 */
} h2_channel;

typedef struct h2_reply {
    char *label, *text, *error, *session, *key;
    int ok, attempts, cached;
    double cost_usd, wall_s;
    json_t *workspace;          /* harvested files, or NULL */
} h2_reply;

/* The fixed prompt the session gets (proposer._opencode). */
extern const char h2_proposer_prompt[];

/* 0 with a usable reply; -1 when no attempt gave one (r->error: "[label] opencode/<model>: <last>"). */
int  h2_propose(oc_net *n, const h2_channel *ch, const char *mission, const char *system,
                const json_t *context, const char *label, const char *harvest, int max_attempts,
                h2_reply *r);
void h2_reply_free(h2_reply *r);

/* The call's cache key: sha256 over label, mission, system, the workroot and every context file
 * (rel, then bytes), first 16 hex digits (malloc'd). */
char *h2_call_key(const char *label, const char *mission, const char *system, const char *workroot,
                  const json_t *context);
/* re.sub(r"[^A-Za-z0-9_.-]+", "_", label) (malloc'd) */
char *h2_safe_label(const char *label);

#endif
