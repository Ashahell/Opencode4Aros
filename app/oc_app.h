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
    OC_APP_DIFF       = 1 << 9,   /* a new diff */
    OC_APP_DIR        = 1 << 10,  /* a new directory listing */
    OC_APP_FILE       = 1 << 11,  /* a file's content arrived */
    OC_APP_INFO       = 1 << 12,  /* a part of the status panel arrived */
    OC_APP_TABS       = 1 << 13,  /* the open tabs, or the state of a session in one */
    OC_APP_ALERT      = 1 << 14,  /* a session finished or asks for something: oc_app_take_alert() */
};

oc_app     *oc_app_new(const oc_core_cfg *cfg);
void        oc_app_free(oc_app *a);
int         oc_app_connect(oc_app *a);      /* 0, or -1 */
oc_core    *oc_app_core(oc_app *a);
unsigned    oc_app_pump(oc_app *a);

void        oc_app_select(oc_app *a, const char *session);   /* NULL: none */
const char *oc_app_selected(oc_app *a);                       /* "" when none */

/* Tabs: the sessions open side by side, in order (an array of ids). Selecting a session opens
 * its tab; past OC_APP_TABS_MAX the oldest other tab closes. Closing the selected tab selects
 * its neighbour (none when it was the last). oc_app_open_tabs() restores a saved row. */
#define OC_APP_TABS_MAX 8
const json_t *oc_app_tabs(oc_app *a);
void        oc_app_close_tab(oc_app *a, const char *session);
void        oc_app_open_tabs(oc_app *a, const json_t *ids);
/* The tab beside the selected one (dir -1 left, +1 right, wrapping), or NULL. */
const char *oc_app_tab_next(oc_app *a, int dir);

/* Alerts: a session's run ended, or it asks for a permission or an answer. Each arrives once,
 * for any session, with OC_APP_ALERT; the UI decides whether to show it (for instance only when
 * its window is not active). Returns {session, kind: finished|permission|question, title, text}
 * (the caller frees it), or NULL when there is none. */
json_t     *oc_app_take_alert(oc_app *a);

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

/* Only sessions whose title contains the text (NULL or "": all). */
void        oc_app_set_search(oc_app *a, const char *text);
const char *oc_app_search(oc_app *a);

/* Diffs arrive with OC_APP_DIFF as an array of FileDiff.Info {file, patch, additions,
 * deletions, status}; a newer request replaces an older one.
 *   turn:    the selected session's turn starting at user message `from` (NULL: the last)
 *   working: the git working copy of the work directory against HEAD */
int           oc_app_diff_turn(oc_app *a, const char *from);
int           oc_app_diff_working(oc_app *a);
const json_t *oc_app_diffs(oc_app *a);
/* The selected session's newest user message id, NULL when none. */
const char   *oc_app_last_turn(oc_app *a);
/* Revert: stage the session back to before user message `message`, files included; undo
 * the staged revert; or make it final. oc_app_reverted() names the staged message ("": none). */
int           oc_app_revert(oc_app *a, const char *message);
int           oc_app_unrevert(oc_app *a);
int           oc_app_revert_commit(oc_app *a);
const char   *oc_app_reverted(oc_app *a);

/* Files of the work directory. A listing ([FileSystem.Entry]) arrives with OC_APP_DIR, a
 * file's bytes with OC_APP_FILE. Paths are relative to the work directory (or absolute). */
int           oc_app_list_dir(oc_app *a, const char *path);   /* NULL or "": the top */
const char   *oc_app_dir_path(oc_app *a);
const json_t *oc_app_entries(oc_app *a);
int           oc_app_read_file(oc_app *a, const char *path);
/* The last file read: its bytes (NUL-terminated copy, may hold NULs), path and length. */
const char   *oc_app_file(oc_app *a, const char **path, size_t *len);

/* The status panel for the work directory, fetched by oc_app_info_refresh(). oc_app_info() is
 * an object; each part arrives on its own with OC_APP_INFO, as the route's data, or as a string
 * (the error) when that route failed:
 *   mcp [Mcp.Server]   provider [Provider.Info]   plugin [Plugin.Info]
 *   usage UsageLimits.Info or null   vcs Vcs.Info   vcs_status [Vcs.FileStatus]   branches [string] */
int           oc_app_info_refresh(oc_app *a);
const json_t *oc_app_info(oc_app *a);
/* Connects (1) or disconnects (0) an MCP server until the server restarts; "mcp" is fetched
 * again when it is done. */
int           oc_app_mcp(oc_app *a, const char *server, int connect);
/* The status panel also holds "integration" [Integration.Info] (providers that can take a key,
 * with their connections) and "worktree" [Worktree.Directory] of the work directory's project.
 * Keys: stored on the server for an integration (label may be NULL); removing deletes one
 * stored credential (a connection's id). "integration" and "provider" are fetched again after. */
int           oc_app_set_key(oc_app *a, const char *integration, const char *key, const char *label);
int           oc_app_remove_key(oc_app *a, const char *credential);
/* Plugins: check asks the registry for updates (the answer replaces "plugin", outdated ones
 * marked); update installs the given package targets, then "plugin" is fetched again. */
int           oc_app_plugin_check(oc_app *a);
int           oc_app_plugin_update(oc_app *a, const char *const *targets, int n);
/* Worktrees of the work directory's project: make one (name and branch may be NULL; the new
 * directory is in oc_app_worktree_made() afterwards) or remove one; "worktree" is fetched again. */
int           oc_app_worktree_create(oc_app *a, const char *name, const char *branch);
int           oc_app_worktree_remove(oc_app *a, const char *directory);
const char   *oc_app_worktree_made(oc_app *a);
/* The project of the work directory (the selected session's, the chosen one, or the one whose
 * directory holds the work directory), "" when unknown. */
const char   *oc_app_work_project(oc_app *a);

/* The server's OpenCode version (ServerInfo.version from GET /api/info), read on every connect;
 * "" until it answers. OC_APP_STATUS when it arrives. */
const char   *oc_app_server_version(oc_app *a);

/* The server's default model ("providerID/modelID", "" until known) and its display name;
 * fetched on every connect, OC_APP_CATALOG when it arrives. */
const char   *oc_app_default_model(oc_app *a, const char **name);

/* Agent and model ("providerID/modelID") for the selected session, if any, and for every new
 * session from now on: a pick stays until the next pick. */
int oc_app_set_agent(oc_app *a, const char *agent);
int oc_app_set_model(oc_app *a, const char *model);
/* The last pick ("" when none): what a new session gets. */
const char *oc_app_chosen_agent(oc_app *a);
const char *oc_app_chosen_model(oc_app *a);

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
/* A file from this machine (dropped on the window): sent inline as a data: URL with the next
 * prompt that still names "@name". 0, or -1 (empty, or over OC_APP_ATTACH_MAX bytes). */
#define OC_APP_ATTACH_MAX (4L * 1024 * 1024)
int           oc_app_attach(oc_app *a, const char *name, const char *mime, const void *data, size_t len);
/* A guess at a MIME type from a file name ("text/plain" for anything unknown that is text). */
const char   *oc_app_mime(const char *name, const void *data, size_t len);

/* The connection as one word: "connecting", "connected", "reconnecting", "password", ... */
const char *oc_app_connection(oc_app *a);
const char *oc_app_notice(oc_app *a);
/* Requests sent and not yet answered (the UI shows Busy while > 0). */
int         oc_app_busy(oc_app *a);

#endif
