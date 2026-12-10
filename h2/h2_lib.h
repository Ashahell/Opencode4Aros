/* h2_lib.h - the improvement-harness library (a port of harness2/core/library.py,
 * google-research/harness2 1cfe254, Copyright 2026 Google LLC, Apache License 2.0). One
 * (run, domain) library holds the full adopted tree of every earlier task in this domain,
 * with why it was picked and the transferable lesson distilled from it:
 *
 *   root/<domain>/INDEX.md
 *   root/<domain>/harnesses/<task-slug>/harness/<rel>   the full adopted tree
 *   root/<domain>/harnesses/<task-slug>/EXPERIENCE.md   why picked + lesson
 *
 * Slug: task_id with "/" -> "__". Domain dir: whitespace and [/\] runs collapse to "__",
 * or "unknown" when empty. Nothing here talks to the network or a server. */
#ifndef H2_LIB_H
#define H2_LIB_H

#include <jansson.h>
#include "h2_tree.h"

/* One (run, domain) library: read before each task in the domain, appended after. */
typedef struct h2_lib h2_lib;

h2_lib *h2_lib_new(const char *root, const char *domain, const h2_surface *surface);
void    h2_lib_free(h2_lib *l);

/* INDEX.md present. */
int     h2_lib_exists(const h2_lib *l);
/* root/<domain> when the domain holds at least one EXPERIENCE.md, else NULL (malloc'd). */
char   *h2_lib_context_dir(const h2_lib *l);
/* The stored task slugs, sorted. */
json_t *h2_lib_entries(const h2_lib *l);
/* The adopted tree for task_id, or NULL. */
json_t *h2_lib_tree_of(const h2_lib *l, const char *task_id);
/* Drop the entries for these task ids and rebuild INDEX.md; unknown ids are ignored. */
void    h2_lib_forget(h2_lib *l, const json_t *task_ids);
/* Keep only the entries whose task id is listed (others forgotten), then rebuild INDEX.md. */
void    h2_lib_retain(h2_lib *l, const json_t *task_ids);
/* NULL when stored, else the error text (malloc'd). Writes harness/ + EXPERIENCE.md and
 * rebuilds INDEX.md. Refuses a tree or an experience carrying grader-verdict markers. */
char   *h2_lib_add(h2_lib *l, const char *task_id, const json_t *harness,
                   const char *why, const char *label, const char *run_id,
                   const json_t *experience);
/* Regenerate INDEX.md from what is on disk. NULL when written, else the error (malloc'd). */
char   *h2_lib_rebuild_index(h2_lib *l);
/* the whole domain dir as rel -> text (INDEX.md, harnesses/...), or NULL when empty */
json_t *h2_lib_read_domain(const h2_lib *l);

/* task_id with "/" -> "__" (malloc'd) */
char   *h2_lib_slug(const char *task_id);
/* one directory name for a domain: [/\s] runs collapse to "__", or "unknown" (malloc'd) */
char   *h2_lib_domain_dir(const char *domain);
/* cue/lesson/evidence all present and non-empty strings */
int     h2_lib_has_experience(const json_t *experience);
#endif
