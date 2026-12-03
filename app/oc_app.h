/* oc_app.h - the desktop's controller, free of any UI toolkit. It owns the oc_core, knows
 * the selected session and turns user actions into non-blocking requests. The Zune front
 * end calls oc_app_pump() when the core signals and redraws what the returned bits name.
 *
 *   oc_app *a = oc_app_new(&cfg);          // cfg as for oc_init()
 *   oc_app_connect(a);
 *   for (;;) { wait; unsigned w = oc_app_pump(a); if (w & OC_APP_ROWS) ...; }
 *
 * Every action runs on the owner's task and returns at once; failures arrive as a notice
 * (OC_APP_NOTICE, oc_app_notice()). */
#ifndef OC_APP_H
#define OC_APP_H

#include "ocore.h"

typedef struct oc_app oc_app;

enum oc_app_what {
    OC_APP_ROWS       = 1 << 0,   /* the session list */
    OC_APP_TRANSCRIPT = 1 << 1,   /* the selected session's messages */
    OC_APP_STATUS     = 1 << 2,   /* tokens, cost, running, connection */
    OC_APP_PERMS      = 1 << 3,   /* the selected session's permission requests */
    OC_APP_NOTICE     = 1 << 4,   /* a new notice (error or information) */
    OC_APP_SELECTED   = 1 << 5,   /* a different session is selected */
    OC_APP_CATALOG    = 1 << 6,   /* agents, models, commands or projects */
    OC_APP_FORMS      = 1 << 7,   /* the selected session's forms */
    OC_APP_FOUND      = 1 << 8,   /* new file search results */
    OC_APP_PAIRED     = 1 << 9,   /* a new pairing link */
};

oc_app     *oc_app_new(const oc_core_cfg *cfg);
void        oc_app_free(oc_app *a);
int         oc_app_connect(oc_app *a);      /* 0, or -1 */
oc_core    *oc_app_core(oc_app *a);
unsigned    oc_app_pump(oc_app *a);

void        oc_app_select(oc_app *a, const char *session);   /* NULL: none */
const char *oc_app_selected(oc_app *a);                       /* "" when none */

/* The server's session list (object id -> Session.Info), read on connect, on reconnect, on
 * a project change and by oc_app_relist(). */
const json_t *oc_app_listed(oc_app *a);
void        oc_app_relist(oc_app *a);
/* Shows only one project's sessions (NULL: all); new sessions go to the server's default. */
void        oc_app_set_project(oc_app *a, const char *project);
const char *oc_app_project(oc_app *a);                        /* "" for all */

/* Shows only sessions whose directory is exactly this one (NULL or "": all of the project);
 * new sessions are made there. Changing the project clears it. */
void        oc_app_set_location(oc_app *a, const char *directory);
const char *oc_app_location(oc_app *a);                       /* "" for none */
/* Where files are searched and attached: the selected session's directory, else the chosen
 * location, else the server's default. NULL before connecting. */
const char *oc_app_work_directory(oc_app *a);

/* Asks the server for a one-time pairing code (POST /api/pair); OC_APP_PAIRED brings the link
 * "<server>/auth/connect/<code>" for a phone to open. */
int         oc_app_pair(oc_app *a);
const char *oc_app_pair_link(oc_app *a, double *expires_in);   /* "" until then */

/* Agent and model ("providerID/modelID") for the selected session, or for the next new
 * session when none is selected. */
int oc_app_set_agent(oc_app *a, const char *agent);
int oc_app_set_model(oc_app *a, const char *model);

/* A prompt, or "/name args" for a known command. */
int oc_app_submit(oc_app *a, const char *text);
int oc_app_command(oc_app *a, const char *name, const char *args);

/* Creates a session; it is selected when the server answers. */
int oc_app_new_session(oc_app *a, const char *title);
/* Sends a prompt to the selected session; with none selected, makes one first. */
int oc_app_prompt(oc_app *a, const char *text);
/* Interrupts the selected session's run. */
int oc_app_abort(oc_app *a);
/* Answers a permission request of the selected session: "once", "always" or "reject". */
int oc_app_permit(oc_app *a, const char *request, const char *decision);

/* Forms of the selected session: reply with oc_form_reply()'s object, or cancel. */
int oc_app_form_reply(oc_app *a, const char *form, json_t *reply);
int oc_app_form_cancel(oc_app *a, const char *form);

/* File search in the location (for @mentions); results arrive with OC_APP_FOUND as an
 * array of FileSystem.Entry. A newer search replaces an older one. */
int           oc_app_find(oc_app *a, const char *query);
const json_t *oc_app_found(oc_app *a);
/* Marks a path as picked: a prompt that still names "@path" attaches the file. */
void          oc_app_pick_file(oc_app *a, const char *path);

/* The connection as one word: "connecting", "connected", "reconnecting", "password", ... */
const char *oc_app_connection(oc_app *a);
const char *oc_app_notice(oc_app *a);
/* Requests sent and not yet answered (the UI shows Busy while > 0). */
int         oc_app_busy(oc_app *a);

#endif
