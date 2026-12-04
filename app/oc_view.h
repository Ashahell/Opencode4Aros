/* oc_view.h - what the desktop shows, computed from the store, with no UI toolkit in sight.
 * The Zune front end (app/aros) and the host tests both use it.
 *
 *   rows       the session list: top-level sessions, newest first, with a running flag
 *   transcript a session's messages as the Markdown subset the transcript class draws
 *              (# / ## headings, paragraphs, **bold**, `code`, "- " bullets, ``` blocks)
 *   status     one line: tokens, cost, running
 *   permission one line per pending permission request
 *
 * Strings in rows are borrowed from the store and stay valid until the store changes. */
#ifndef OC_VIEW_H
#define OC_VIEW_H

#include "oc_rt.h"
#include "oc_store.h"
#include <jansson.h>
#include <stddef.h>

typedef struct oc_view_row {
    const char *id, *title;
    double updated;             /* ms since the epoch */
    int running;
    int children;               /* sub-sessions (agents) under this one */
} oc_view_row;

/* Fills up to max rows; returns how many sessions there are (may be > max). `listed` is the
 * server's session list (object id -> Session.Info, may be NULL); the store's copy of a
 * session wins, and sessions the store knows that the list does not are added. A non-NULL
 * `project` keeps only that project's sessions. */
int  oc_view_rows(oc_store *s, const json_t *listed, const char *project, oc_view_row *rows, int max);

/* As oc_view_rows, but with a non-empty `dir` only the sessions whose location directory is
 * exactly `dir` (the project is then not checked). */
int  oc_view_rows_at(oc_store *s, const json_t *listed, const char *project, const char *dir,
                     oc_view_row *rows, int max);

/* Picker entries: id (what the server wants) and label (what the user sees). */
typedef struct oc_view_item { char id[400]; char label[200]; } oc_view_item;
int  oc_view_agents(oc_store *s, oc_view_item *items, int max);     /* primary, not hidden */
int  oc_view_models(oc_store *s, oc_view_item *items, int max);     /* id "providerID/modelID" */
int  oc_view_projects(oc_store *s, oc_view_item *items, int max);   /* label: name or last path part */
int  oc_view_commands(oc_store *s, oc_view_item *items, int max);   /* id: name; label "/name - description" */
/* A project's locations: its root (label "project root"), its sandboxes ("path (sandbox)"),
 * then each directory a top-level session of it (or below its root) runs in; id: the directory, label:
 * the path below the root. 0 when the project is unknown. */
int  oc_view_locations(oc_store *s, const json_t *listed, const char *project, oc_view_item *items, int max);
/* The project's root directory ("" when unknown). */
const char *oc_view_project_dir(oc_store *s, const char *project);
/* A typed location: absolute, or relative to root; "." and ".." folded. 0, or -1. */
int  oc_view_location_resolve(const char *root, const char *text, char *out, size_t n);

/* The status panel (oc_app_info() parts). Items: MCP servers (id: name, label
 * "name (title): connected" or "name: failed - error"), providers (id, "Name (id): activation"),
 * plugins (id, or the package target for packages, "id - source: active"; built-ins as one "N built-in, M active" row, id ""), changed files (id: file, "M file  +1 -0"). */
int  oc_view_mcp(const json_t *servers, oc_view_item *items, int max);
int  oc_view_providers(const json_t *providers, oc_view_item *items, int max);
int  oc_view_plugins(const json_t *plugins, oc_view_item *items, int max);
int  oc_view_vcs_files(const json_t *status, oc_view_item *items, int max);
/* Providers that take a key (Integration.Info): id, "Name (id): key 'label'" / "env NAME" / "not
 * connected"; connected ones first, then the popular ones, then the rest in the server's order. */
int  oc_view_integrations(const json_t *integrations, oc_view_item *items, int max);
/* The first stored credential of an integration (its id, for removing), or NULL; whether it
 * takes a key at all. */
const char *oc_view_integration_credential(const json_t *integrations, const char *id);
int  oc_view_integration_takes_key(const json_t *integrations, const char *id);
/* Worktrees: id the directory, label "name  directory". */
int  oc_view_worktrees(const json_t *worktrees, oc_view_item *items, int max);
/* A tab's label: the session title (untitled when it has none), cut to max_chars characters,
 * after a mark: "* " while it runs, "! " while it waits for a permission or an answer. */
void oc_view_tab_label(oc_store *s, const json_t *listed, const char *id, const char *untitled, int max_chars,
                       char *buf, size_t n);
/* "git, on main, 3 branches; 2 changed files, +5 -1"; a string part is shown as the error. */
void oc_view_vcs(const json_t *vcs, const json_t *status, const json_t *branches, char *buf, size_t n);
/* "Workspace w. Go: rolling 12%, ...; budget $1.20 of $10.00 this month", or not signed in. */
void oc_view_usage(const json_t *usage, char *buf, size_t n);

/* The session's agent id and model id ("providerID/modelID"), "" when not set. */
void oc_view_session_choice(const json_t *session, char *agent, size_t an, char *model, size_t mn);

/* As oc_view_session_choice, falling back to the newest assistant message's agent and model
 * (what the session really ran with) when the session names none. */
void oc_view_used_choice(const json_t *session, const json_t *messages, char *agent, size_t an, char *model, size_t mn);

/* "/name args" where name is a known command: 1, with name and a pointer to the args. */
int  oc_view_parse_command(oc_store *s, const char *text, char *name, size_t n, const char **args);

/* Prompt history in the local settings document: doc.history, newest last, at most max,
 * no two equal neighbours. */
void oc_view_history_push(json_t *doc, const char *text, int max);

enum {
    OC_VIEW_TOOLS_FULL = 1 << 0,     /* whole tool output instead of the first lines */
    OC_VIEW_REASONING  = 1 << 1,     /* reasoning text instead of a one-line note */
};
#define OC_VIEW_TOOL_LINES 8

/* Appends the Markdown for a transcript (array of Session.Message.Info, oldest first). */
void oc_view_transcript(const json_t *messages, unsigned flags, oc_buf *out);

/* The text parts of the assistant messages after the newest user message, one per line. */
void oc_view_last_reply(const json_t *messages, oc_buf *out);

/* Per-tool cards: a tool whose id is a key of `toggled` shows the other way round from
 * OC_VIEW_TOOLS_FULL (whole output when short, first lines when full). When `anchors` is an
 * array, it gets one [first, end, "tool id"] per tool card: the 0-based lines of the card
 * (bullet up to, not including, end), counted in what this call appends, for click-to-toggle.
 * Either may be NULL. */
void oc_view_transcript_tools(const json_t *messages, unsigned flags, const json_t *toggled,
                              json_t *anchors, oc_buf *out);
/* The tool id whose card is on `line`, or its output block; NULL when none. */
const char *oc_view_anchor_at(const json_t *anchors, long line);
/* Prompts waiting in the session inbox (array of Session.Inbox entries): a "Queued" block. */
void oc_view_pending(const json_t *pending, oc_buf *out);
/* One assistant tool call as a bullet plus an output block. */
void oc_view_tool(const json_t *tool, unsigned flags, oc_buf *out);
/* "read src/main.c" from a tool's name and input. */
void oc_view_tool_summary(const json_t *tool, char *buf, size_t n);

/* "1.2K in, 340 out, $0.0123" plus ", running" (n >= 64). */
void oc_view_status(const json_t *session, int running, char *buf, size_t n);
/* "edit: src/a.c, src/b.c" for a Permission.Request. */
void oc_view_permission(const json_t *req, char *buf, size_t n);

/* 1234 -> "1.2K", 2500000 -> "2.5M". */
void oc_view_count(double v, char *buf, size_t n);

#endif
