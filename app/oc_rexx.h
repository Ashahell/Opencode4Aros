/* oc_rexx.h - the ARexx commands of the desktop, free of any UI toolkit. The Zune port
 * parses a command with its template and calls oc_rexx_run() with the name and the
 * argument (UTF-8); the result text goes back to the script as RESULT.
 *
 *   PROMPT TEXT/F/A     send a prompt to the selected session (a new one when none)
 *   NEWSESSION TITLE/F  make a session; it is selected when the server answers
 *   ABORT               interrupt the selected session's run
 *   OPEN SESSION/A      select a session by id
 *   GETSTATUS           "<connection> <running|idle> <session id|none>"
 *   LASTREPLY           the selected session's text after its newest prompt
 *
 * Return codes follow ARexx: 0 done, 5 nothing to do (no session), 10 failed, 20 unknown. */
#ifndef OC_REXX_H
#define OC_REXX_H

#include "oc_app.h"

enum { OC_REXX_OK = 0, OC_REXX_WARN = 5, OC_REXX_ERROR = 10, OC_REXX_UNKNOWN = 20 };

/* Commands as the Zune port lists them: name and ReadArgs template ("" for none). */
typedef struct oc_rexx_cmd { const char *name, *template_; } oc_rexx_cmd;
extern const oc_rexx_cmd oc_rexx_cmds[];   /* ends with { NULL, NULL } */

/* res gets the result ("" when there is none); always 0-terminated when n > 0. */
int oc_rexx_run(oc_app *a, const char *name, const char *arg, char *res, size_t n);

#endif
