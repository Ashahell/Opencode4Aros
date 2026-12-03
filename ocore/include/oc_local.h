/* oc_local.h - the client's own settings: the servers it knows (name, address, user and
 * password or pairing token) and small preferences, as one JSON document.
 *   AROS:  ENVARC:OpenCode/client.json (kept), copied to ENV:OpenCode/client.json (live)
 *   POSIX: $OC_LOCAL_DIR or $XDG_CONFIG_HOME/opencode-aros or ~/.config/opencode-aros
 * Saving writes a temporary file and renames it over the old one, so a crash never leaves
 * a half-written file. Secrets are stored as given: protect the file like ENVARC itself. */
#ifndef OC_LOCAL_H
#define OC_LOCAL_H
#include <jansson.h>

/* The whole document; a fresh {"servers": []} when there is none or it is unreadable. */
json_t *oc_local_load(void);
int     oc_local_save(json_t *doc);          /* 0, or -1 */

/* servers: [{"name","base","user","password"}]; the first is the default */
json_t *oc_local_server(json_t *doc, const char *name);          /* borrowed; NULL: not there */
void    oc_local_set_server(json_t *doc, const char *name, const char *base,
                            const char *user, const char *password);   /* add or replace */
int     oc_local_remove_server(json_t *doc, const char *name);   /* 1 when removed */

/* picks: {base: {"model": "providerID/modelID", "agent": name}}, the last pick per server */
const char *oc_local_pick(json_t *doc, const char *base, const char *kind);   /* borrowed; "" when none */
void    oc_local_set_pick(json_t *doc, const char *base, const char *kind, const char *value);

const char *oc_local_path(void);              /* where load/save go (for messages) */
#endif
