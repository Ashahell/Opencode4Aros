/* h2_oc.h - Harness² on AROS: the OpenCode substrate without the network (a port of
 * harness2/substrate/opencode.py and the JobBench OpenCode rendering in
 * harness2/benchmarks/jobbench.py, google-research/harness2 1cfe254, Copyright 2026 Google
 * LLC, Apache License 2.0).
 *
 * A harness tree (h2_tree.h) becomes the files an OpenCode workspace loads:
 *   AGENTS.md, .opencode/skills/<n>/..., .opencode/agent/<n>.md, scripts/<n>.py, .opencode/plugin/<n>.ts
 * and a run becomes the shared trajectory grammar ([ASSISTANT], [THINKING], [ACTION],
 * [OBSERVATION], [OBSERVATION ERROR], [ERROR]) that the proposer reads. */
#ifndef H2_OC_H
#define H2_OC_H

#include <jansson.h>

/* The workspace files (relative path -> content) for a tree, the "workspace_agents_md" install
 * (render_opencode_tree). slots: {{ name }} values for the always-on text (may be NULL). */
json_t *h2_render_workspace(const json_t *tree, const json_t *slots);
/* AGENTS.md alone (compose_agent_body); malloc'd, "\n" when every part is empty. */
char   *h2_agent_body(const json_t *tree, const json_t *slots);

/* The "home_dir_jinja" prompt template (compose_prompt); malloc'd. */
char   *h2_compose_prompt(const json_t *tree);
/* NULL when the template is safe to render, else the reason (malloc'd) (assert_jinja_safe). */
char   *h2_jinja_problem(const char *composed);

/* OpenCode's `--format json` event stream (JSONL text) in the shared grammar (render_events). */
char   *h2_render_events(const char *jsonl, long obs_trunc, long max_chars, long args_trunc);
/* The same grammar from a session's messages (GET /api/session/{id}/message, oldest first):
 * what a run through the server leaves instead of an event stream. An idle message whose
 * outcome is not "succeeded" adds an [ERROR] line. */
char   *h2_render_messages(const json_t *messages, long obs_trunc, long max_chars, long args_trunc);

/* json.dumps(v, ensure_ascii=False): ", " and ": " separators, keys in their order. */
char   *h2_py_dumps(const json_t *v);
/* repr(s) of text s[0..n) (malloc'd) */
char   *h2_py_repr_str(const char *s, size_t n);

#endif
