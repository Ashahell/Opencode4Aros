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

/* Fills up to max rows; returns how many sessions there are (may be > max). */
int  oc_view_rows(oc_store *s, oc_view_row *rows, int max);

enum {
    OC_VIEW_TOOLS_FULL = 1 << 0,     /* whole tool output instead of the first lines */
    OC_VIEW_REASONING  = 1 << 1,     /* reasoning text instead of a one-line note */
};
#define OC_VIEW_TOOL_LINES 8

/* Appends the Markdown for a transcript (array of Session.Message.Info, oldest first). */
void oc_view_transcript(const json_t *messages, unsigned flags, oc_buf *out);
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
