/* h2_stage.c - see h2_stage.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0. */
#include "h2_stage.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const h2_surface *S = &h2_opencode_surface;

/* s[:400] in code points (malloc'd) */
static char *cut400(const char *s)
{
    size_t i = 0;
    long c = 0;
    for (; s[i]; i++) if (((unsigned char)s[i] & 0xC0) != 0x80 && c++ == 400) break;
    return strndup(s, i);
}

char *h2_accept_tree(json_t *tree, const json_t *fallback, int allow_subagents, const char *label, int *kept)
{
    json_t *trig = h2_autotrigger(S, tree, 0);
    if (json_array_size(trig)) {
        printf("  [%s] auto-triggered skill(s): ", label);
        size_t i;
        json_t *v;
        json_array_foreach(trig, i, v) printf("%s%s", i ? ", " : "", json_string_value(v));
        printf("\n");
        fflush(stdout);
    }
    json_decref(trig);
    json_t *d = h2_diff_summary(S, fallback, tree);
    *kept = !json_array_size(json_object_get(d, "added")) && !json_array_size(json_object_get(d, "removed")) &&
            !json_array_size(json_object_get(d, "modified"));
    json_decref(d);
    char *err = NULL;
    json_t *census = h2_validate(S, tree, allow_subagents, 0, &err);
    if (!census) return err ? err : strdup("invalid tree");
    json_decref(census);
    return h2_tree_verdict_problem(tree);
}

/* <notes>(.*?)</notes> (DOTALL), stripped; else the whole reply stripped */
static char *notes_of(const char *text)
{
    const char *a = strstr(text, "<notes>"), *b = a ? strstr(a + 7, "</notes>") : NULL;
    if (!b) return h2_strip(text);
    char *in = strndup(a + 7, (size_t)(b - a - 7)), *s = h2_strip(in);
    free(in);
    return s;
}

/* context harness/ = off-surface files kept + the tree as write_tree leaves it */
static void rewrite_harness(json_t *files, const json_t *tree)
{
    const char *rel;
    json_t *v;
    void *tmp;
    json_object_foreach_safe(files, tmp, rel, v) {
        if (strncmp(rel, "harness/", 8)) continue;
        const char *r = rel + 8;
        int stub = 0;
        for (int i = 0; S->stubs[i].rel; i++) stub |= !strcmp(S->stubs[i].rel, r);
        if (stub || h2_is_allowed(S, r)) json_object_del(files, rel);
    }
    json_t *w = h2_tree_files(S, tree, 1);
    json_object_foreach(w, rel, v) {
        h2_sb p = { 0 };
        h2_sb_put(&p, "harness/");
        h2_sb_put(&p, rel);
        json_object_set(files, h2_sb_take(&p), v);
        free(p.p);
    }
    json_decref(w);
}

static int fall_back(h2_stage *st, const json_t *fallback, const char *err)
{
    json_decref(st->tree);
    st->tree = json_deep_copy(fallback);
    st->fell_back = 1;
    free(st->error);
    st->error = cut400(err ? err : "");
    return -1;
}

int h2_run_stage(oc_net *n, const h2_channel *ch, const char *label, const char *dim, const char *job,
                 const h2_ctx_in *in, int allow_subagents, h2_stage *st)
{
    memset(st, 0, sizeof *st);
    st->label = strdup(label);
    st->dim = strdup(dim);
    const json_t *fallback = in->harness ? in->harness : json_object();
    json_t *own_empty = in->harness ? NULL : (json_t *)fallback;

    h2_ctx_in ci = *in;
    json_t *hf = h2_tree_files(S, fallback, 1);
    ci.harness = hf;
    char *err = NULL;
    h2_ctx *tree = h2_context_build(&ci, &err);
    json_decref(hf);
    if (!tree) {
        h2_sb e = { 0 };
        h2_sb_printf(&e, "could not build evidence: %s: %s",
                     err && !strncmp(err, "no trajectory", 13) ? "RuntimeError" : "ValueError", err ? err : "");
        fall_back(st, fallback, h2_sb_take(&e));
        free(e.p);
        free(err);
        json_decref(own_empty);
        return -1;
    }
    char *mission = h2_context_mission(tree, job);
    int all_cached = 1;
    for (int a = 1; a <= H2_STAGE_ATTEMPTS; a++) {
        h2_sb m = { 0 }, lab = { 0 };
        h2_sb_put(&m, mission);
        if (err) h2_sb_printf(&m, "\n\n# YOUR PREVIOUS ATTEMPT WAS REJECTED\n\n%s\n\n"
                                  "Fix it in `context/harness/` and reply again.", err);
        h2_sb_printf(&lab, "%s.a%d", label, a);
        h2_reply r;
        int rc = h2_propose(n, ch, h2_sb_take(&m), "", tree->files, h2_sb_take(&lab), "context/harness",
                            H2_TRANSPORT_ATTEMPTS, &r);
        free(m.p);
        free(lab.p);
        free(err);
        err = NULL;
        if (rc) {
            err = strdup(r.error ? r.error : "proposer error");
            st->execution_failed = 1;
            st->attempts += r.attempts ? r.attempts : H2_TRANSPORT_ATTEMPTS;
            st->usd += r.cost_usd;
            all_cached = 0;
            h2_reply_free(&r);
            break;
        }
        st->usd += r.cost_usd;
        st->attempts += r.cached ? 0 : (r.attempts > 1 ? r.attempts : 1);
        all_cached = all_cached && r.cached;
        if (!r.workspace) {
            err = strdup("the harness directory did not come back from the session; edit the files "
                         "in `context/harness/` in place");
            h2_reply_free(&r);
            continue;
        }
        json_t *rejected = json_array();
        json_t *nt = h2_tree_from_files(S, r.workspace, rejected);
        if (!json_object_size(nt)) {
            err = strdup("`context/harness/` came back empty -- edit the files, do not delete them all");
        } else if (json_array_size(rejected)) {
            h2_sb e = { 0 };
            h2_sb_put(&e, "these files are off the editable surface and were not applied: ");
            for (size_t i = 0; i < json_array_size(rejected) && i < 6; i++)
                h2_sb_printf(&e, "%s%s", i ? ", " : "", json_string_value(json_array_get(rejected, i)));
            h2_sb_printf(&e, ". Component names must be lowercase letters, digits, `_` or `-` "
                             "(e.g. `%s/doc_review/SKILL.md`, `scripts/check_totals.py`).", S->skill_dir);
            err = h2_sb_take(&e);
            rewrite_harness(tree->files, nt);   /* the retry continues from the edits that are allowed */
        } else {
            int kept = 0;
            err = h2_accept_tree(nt, fallback, allow_subagents, label, &kept);
            if (err) rewrite_harness(tree->files, nt);
            else {
                st->tree = nt;
                st->kept_base = kept;
                st->cached = all_cached;
                st->notes = notes_of(r.text);
                json_decref(rejected);
                h2_reply_free(&r);
                free(mission);
                h2_context_free(tree);
                json_decref(own_empty);
                return 0;
            }
        }
        json_decref(nt);
        json_decref(rejected);
        h2_reply_free(&r);
    }
    st->cached = all_cached;
    fall_back(st, fallback, err);
    free(err);
    free(mission);
    h2_context_free(tree);
    json_decref(own_empty);
    return -1;
}

void h2_stage_free(h2_stage *st)
{
    free(st->label);
    free(st->dim);
    free(st->error);
    free(st->notes);
    json_decref(st->tree);
    memset(st, 0, sizeof *st);
}
