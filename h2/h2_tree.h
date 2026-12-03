/* h2_tree.h - Harness² on AROS: the c1..c8 component tree of one agent framework (a port of
 * harness2/core/tree.py, google-research/harness2 1cfe254, Copyright 2026 Google LLC,
 * Apache License 2.0). No UI, no network.
 *
 * A tree is a json object: relative path -> file content (UTF-8 string). The editable
 * surface (paths, caps, frontmatter rules) is data in h2_surface; only the OpenCode surface
 * is defined (h2_opencode_surface). Lengths are counted in characters (code points), as in
 * the original.
 *
 *   json_t *t = h2_read_tree(&h2_opencode_surface, "harness", NULL);
 *   char *err = NULL;
 *   json_t *census = h2_validate(&h2_opencode_surface, t, 1, 0, &err);   // NULL + err on problems
 *   h2_write_tree(&h2_opencode_surface, t, "staged", 1);
 */
#ifndef H2_TREE_H
#define H2_TREE_H

#include <jansson.h>
#include <stddef.h>

typedef struct h2_stub { const char *rel, *body; } h2_stub;

typedef struct h2_surface {
    const char *name;
    const char *const *always_on;     /* NULL-terminated */
    long always_on_max;
    const char *always_on_cap_reason;
    const char *skill_dir;
    int skill_name_must_match;        /* "must_match"; else a differing name: overrides */
    const char *trigger_hint;         /* "{name}" is replaced */
    const char *autotrigger_file;
    const char *trigger_line;         /* "{desc}" and "{name}" are replaced */
    int subagent_requires_mode;
    const char *plugin_dir;           /* NULL: none */
    int reject_empty_always_on;
    const h2_stub *stubs;             /* ends with { NULL, NULL } */
} h2_surface;

extern const h2_surface h2_opencode_surface;

/* Path checks. normalize: 0 and the cleaned path in out, or -1 when it escapes (absolute or ".."). */
int    h2_normalize_rel(const char *rel, char *out, size_t n);
int    h2_is_allowed(const h2_surface *s, const char *rel);
/* Sorted names as a json array of strings. */
json_t *h2_skill_names(const h2_surface *s, const json_t *tree);
json_t *h2_subagent_names(const h2_surface *s, const json_t *tree);

/* The always-on files joined by blank lines (malloc'd), and its length in characters. */
char  *h2_always_on_text(const h2_surface *s, const json_t *tree);
long   h2_chars(const char *utf8);

/* Gives every skill a trigger line in the autotrigger file unless that would pass the cap
 * (cap 0: the surface's); returns the names repaired (json array). Changes tree. */
json_t *h2_autotrigger(const h2_surface *s, json_t *tree, long cap);

/* The census {always_on_chars, n_files, skills, sub_agents, scripts, plugins}, or NULL with
 * *err (malloc'd) listing every problem joined by " | ". Python scripts are not compiled
 * here (no Python on AROS). cap 0: the surface's. */
json_t *h2_validate(const h2_surface *s, const json_t *tree, int allow_subagents, long cap, char **err);

/* {added, removed, modified, always_on_char_delta} */
json_t *h2_diff_summary(const h2_surface *s, const json_t *before, const json_t *after);
/* {n, n_distinct, mean_line_jaccard} over an object name -> tree. */
json_t *h2_diversity(const json_t *trees);

/* re.search(r"^<key>\s*(.+)$", text[:600], re.M).group(1), unstripped (malloc'd), or NULL;
 * key includes the colon ("description:"). */
char   *h2_frontmatter(const char *text, const char *key);

/* Files on the surface below dir, README stubs and __pycache__ left out; paths that exist but
 * are off the surface are appended to rejected (a json array) when given. */
json_t *h2_read_tree(const h2_surface *s, const char *dir, json_t *rejected);
/* The same over files already read (rel -> text), e.g. a workspace harvested from a server. */
json_t *h2_tree_from_files(const h2_surface *s, const json_t *files, json_t *rejected);
/* The files write_tree leaves in an empty directory: always-on files (empty when missing),
 * the tree, and with stubs the README stubs. */
json_t *h2_tree_files(const h2_surface *s, const json_t *tree, int stubs);
/* Makes dir hold exactly this tree on the surface (other files stay), always-on files present
 * (empty when missing) and, with stubs, the README stubs. 0, or -1. */
/* mkdir -p (AROS volume names kept) */
int     h2_mkdirs(const char *path);
int     h2_write_tree(const h2_surface *s, const json_t *tree, const char *dir, int stubs);

#endif
