/* oc_rexx.h - the ARexx commands of the desktop, free of any UI toolkit. The Zune port
 * parses a command with its template and calls oc_rexx_run() with the name and the
 * argument (UTF-8); the result text goes back to the script as RESULT.
 *
 *   PROMPT TEXT/F/A     send a prompt to the selected session (a new one when none)
 *   NEWSESSION TITLE/F  make a session; it is selected when the server answers
 *   ABORT               interrupt the selected session's run
 *   OPEN SESSION/A      select a session by id
 *   GETSTATUS           "<connection> <running|idle> <session id|none>"
 *   LASTREPLY           the selected session's text after its newest prompt, whole: an
 *                       ARexx string holds at most OC_REXX_MAXRESULT bytes once the text
 *                       is converted to the system codeset, and a longer reply fails with
 *                       10 instead of being cut; the window's COPY REPLY command puts the
 *                       whole reply on the clipboard whatever its length
 *
 * Return codes follow ARexx: 0 done, 5 nothing to do (no session), 10 failed, 20 unknown. */
#ifndef OC_REXX_H
#define OC_REXX_H

#include "oc_app.h"

enum { OC_REXX_OK = 0, OC_REXX_WARN = 5, OC_REXX_ERROR = 10, OC_REXX_UNKNOWN = 20 };

/* The most bytes one ARexx string holds: CreateArgstring stores the length in a UWORD
 * (compiler/include/rexx/storage.h:97) and does not check a longer one, so a longer text
 * would reach the script with a wrong length. */
enum { OC_REXX_MAXRESULT = 65535 };

/* 1 when n bytes fit an ARexx string. The Zune port asks this of the converted result text,
 * in one place; a result that does not fit fails the command instead of being cut. */
int oc_rexx_fits(size_t n);

/* Commands as the Zune port lists them: name and ReadArgs template ("" for none). */
typedef struct oc_rexx_cmd { const char *name, *template_; } oc_rexx_cmd;
extern const oc_rexx_cmd oc_rexx_cmds[];   /* ends with { NULL, NULL } */

/* res gets the result (empty when there is none): the caller passes an empty buffer
 * (oc_buf b = { 0 }) and frees it with oc_buf_free(); a result overwrites what was there. */
int oc_rexx_run(oc_app *a, const char *name, const char *arg, oc_buf *res);

#endif
