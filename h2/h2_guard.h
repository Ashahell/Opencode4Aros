/* h2_guard.h - what keeps a Harness² install from breaking the directory it lands in. The
 * reference never writes into a user's directory: every run gets a fresh workspace, deleted
 * afterwards (jb_opencode_runner.py). h2run can be pointed at any server directory, so it
 * checks first and cleans up after:
 *   - a rendered file that would replace different existing content is a collision, and a
 *     collision stops the install before anything is written;
 *   - a path that leaves the workspace (absolute, "..", empty segment) is refused;
 *   - opencode.json fences the session to the workspace (external_directory: deny the rest);
 *   - the files the install created, and only those, are removed after the run, with any
 *     directory they leave empty (git keeps no empty directories, so a repo is unchanged).
 * The fence binds OpenCode's file tools, not shell commands; tools/h2/h2dispatch.sh adds the
 * sandbox that does. */
#ifndef H2_GUARD_H
#define H2_GUARD_H

#include <jansson.h>

/* 1 when rel stays inside the workspace: relative, no "." / ".." / empty segments. */
int     h2_rel_safe(const char *rel);
/* files: rel -> text to write; existing: rel -> current text, for the rels that exist.
 * The rels (array, in files' order) that are unsafe or would change existing content. */
json_t *h2_collisions(const json_t *files, const json_t *existing);
/* The rels in files that do not exist yet: what the install creates, so what cleanup removes. */
json_t *h2_created(const json_t *files, const json_t *existing);
/* opencode.json for ws: the reference permission fence, this workspace only (malloc'd). */
char   *h2_fence_config(const char *ws);
/* A POSIX sh command, run in ws, that removes the created files and then each directory they
 * made that is left empty, deepest first; never fails (malloc'd). Empty list: "true". */
char   *h2_cleanup_command(const json_t *created);

#endif
