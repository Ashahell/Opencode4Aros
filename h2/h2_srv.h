/* h2_srv.h - the few OpenCode server calls Harness² needs, blocking, over an oc_net: files in
 * a workspace directory on the server's machine, a session located there, its messages. */
#ifndef H2_SRV_H
#define H2_SRV_H

#include <jansson.h>
#include "oc_net.h"

/* A 2xx JSON answer (json null for an empty body), or NULL with the reason on stderr; when
 * status is given it gets the HTTP status (0: no answer). */
json_t *h2_srv_call(oc_net *n, const char *method, const char *path, const char *ctype,
                    const void *body, size_t len, long *status);
/* POST /api/experimental/fs/write: ws/rel (parents made). 0 or -1. */
int     h2_srv_write(oc_net *n, const char *ws, const char *rel, const char *text, size_t len);
/* GET /api/fs/read/<rel>?location[directory]=ws: the bytes (malloc'd, NUL-terminated) or NULL. */
char   *h2_srv_read(oc_net *n, const char *ws, const char *rel, size_t *len);
/* The same, with the HTTP status in *status (404: no such file; 0: no answer). */
char   *h2_srv_read_status(oc_net *n, const char *ws, const char *rel, size_t *len, long *status);
/* Every file below ws/dir: rel (to dir) -> text, or NULL when dir cannot be listed. */
json_t *h2_srv_files(oc_net *n, const char *ws, const char *dir);
/* GET /api/location: the project directory OpenCode puts ws in (malloc'd), or NULL. */
char   *h2_srv_project_dir(oc_net *n, const char *ws);
/* POST /api/session located in ws; model "provider/model" or NULL. The id (malloc'd) or NULL. */
char   *h2_srv_session(oc_net *n, const char *ws, const char *title, const char *model);
int     h2_srv_prompt(oc_net *n, const char *sid, const char *text);
/* The newest 200 messages, oldest first. */
json_t *h2_srv_messages(oc_net *n, const char *sid);
/* Every message, oldest first, following cursor.next page by page. */
json_t *h2_srv_messages_all(oc_net *n, const char *sid);
/* The session's background jobs (and its subagents') still running or not yet delivered
 * (GET /api/experimental/job): their count, or -1 when the server cannot list them. */
int     h2_srv_jobs(oc_net *n, const char *sid);
/* An idle message after the last user message. */
int     h2_srv_finished(const json_t *messages);
/* Runs command in a shell located in ws (POST /api/session/{id}/shell on a fresh session) and
 * polls until it exits or secs pass. The exit status (>= 0), -1 when it did not finish or the
 * server failed; the output (malloc'd) in *output when given. */
int     h2_srv_shell(oc_net *n, const char *ws, const char *command, long secs, char **output);
/* Polls until finished or secs pass; every message (owned) in *out. Finished means idle after
 * the reply with no background job still open: a background job's result resumes the session,
 * so idle while one is open is not the end. 1 finished, 0 not. */
int     h2_srv_wait(oc_net *n, const char *sid, long secs, json_t **out);
void    h2_nap(long ms);

#endif
