/* h2_select.c - see h2_select.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0. The shuffle reproduces CPython's random.Random (MT19937, init_by_array,
 * _randbelow by getrandbits). */
#include "h2_select.h"
#include "h2_context.h"
#include "h2_lib.h"
#include "h2_oc.h"
#include "h2_stage.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <openssl/evp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- random.Random */

typedef struct { uint32_t mt[624]; int i; } mt19937;

static void mt_init(mt19937 *r, uint32_t s)
{
    r->mt[0] = s;
    for (int i = 1; i < 624; i++) r->mt[i] = 1812433253U * (r->mt[i - 1] ^ (r->mt[i - 1] >> 30)) + (uint32_t)i;
    r->i = 624;
}

static void mt_init_array(mt19937 *r, const uint32_t *key, int n)
{
    mt_init(r, 19650218U);
    int i = 1, j = 0;
    for (int k = 624 > n ? 624 : n; k; k--) {
        r->mt[i] = (r->mt[i] ^ ((r->mt[i - 1] ^ (r->mt[i - 1] >> 30)) * 1664525U)) + key[j] + (uint32_t)j;
        i++;
        j++;
        if (i >= 624) { r->mt[0] = r->mt[623]; i = 1; }
        if (j >= n) j = 0;
    }
    for (int k = 623; k; k--) {
        r->mt[i] = (r->mt[i] ^ ((r->mt[i - 1] ^ (r->mt[i - 1] >> 30)) * 1566083941U)) - (uint32_t)i;
        i++;
        if (i >= 624) { r->mt[0] = r->mt[623]; i = 1; }
    }
    r->mt[0] = 0x80000000U;
}

static uint32_t mt_next(mt19937 *r)
{
    static const uint32_t mag[2] = { 0, 0x9908b0dfU };
    if (r->i >= 624) {
        int k;
        uint32_t y;
        for (k = 0; k < 624 - 397; k++) {
            y = (r->mt[k] & 0x80000000U) | (r->mt[k + 1] & 0x7fffffffU);
            r->mt[k] = r->mt[k + 397] ^ (y >> 1) ^ mag[y & 1];
        }
        for (; k < 623; k++) {
            y = (r->mt[k] & 0x80000000U) | (r->mt[k + 1] & 0x7fffffffU);
            r->mt[k] = r->mt[k + (397 - 624)] ^ (y >> 1) ^ mag[y & 1];
        }
        y = (r->mt[623] & 0x80000000U) | (r->mt[0] & 0x7fffffffU);
        r->mt[623] = r->mt[396] ^ (y >> 1) ^ mag[y & 1];
        r->i = 0;
    }
    uint32_t y = r->mt[r->i++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680U;
    y ^= (y << 15) & 0xefc60000U;
    y ^= y >> 18;
    return y;
}

/* _randbelow_with_getrandbits, n < 2**32 */
static uint32_t below(mt19937 *r, uint32_t n)
{
    int k = 0;
    while (k < 32 && (n >> k)) k++;
    uint32_t v;
    do v = mt_next(r) >> (32 - k); while (v >= n);
    return v;
}

/* ---------------------------------------------------------------- ids */

char *h2_anon_id(int index)
{
    char t[16];
    int p = 15;
    t[p] = 0;
    for (long n = (long)index + 1; n && p > 0;) {
        long rem = (n - 1) % 26;
        n = (n - 1) / 26;
        t[--p] = (char)('A' + rem);
    }
    return strdup(t + p);
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

json_t *h2_assign_ids(const json_t *labels, const char *task_id, int k, const char *mode)
{
    h2_sb s = { 0 };
    h2_sb_printf(&s, "%s|%d|%s", task_id, k, mode);
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int mdn = 0;
    EVP_Digest(s.p, s.len, md, &mdn, EVP_sha1(), NULL);
    free(s.p);
    /* the first 12 hex digits: the first 6 bytes, big-endian; key words little-endian */
    uint64_t seed = 0;
    for (int i = 0; i < 6; i++) seed = (seed << 8) | md[i];
    uint32_t key[2] = { (uint32_t)seed, (uint32_t)(seed >> 32) };
    mt19937 r;
    mt_init_array(&r, key, key[1] ? 2 : 1);

    size_t n = json_array_size(labels);
    const char **v = calloc(n + 1, sizeof *v);
    for (size_t i = 0; i < n; i++) v[i] = json_string_value(json_array_get(labels, i));
    qsort(v, n, sizeof *v, cmp_str);
    for (size_t i = n ? n - 1 : 0; i >= 1; i--) {
        size_t j = below(&r, (uint32_t)(i + 1));
        const char *t = v[i];
        v[i] = v[j];
        v[j] = t;
    }
    json_t *m = json_object();
    for (size_t i = 0; i < n; i++) {
        char *a = h2_anon_id((int)i);
        json_object_set_new(m, a, json_string(v[i]));
        free(a);
    }
    free(v);
    return m;
}

/* ---------------------------------------------------------------- the reply */

static int ws(unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f); }
static int idc(unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; }

/* <tag>(.*?)</tag> (DOTALL): the group (malloc'd) or NULL */
static char *between(const char *s, const char *open, const char *close)
{
    const char *a = strstr(s, open), *b = a ? strstr(a + strlen(open), close) : NULL;
    return b ? strndup(a + strlen(open), (size_t)(b - a - strlen(open))) : NULL;
}

char *h2_parse_choice(const char *reply, char **why)
{
    char *id = NULL;
    for (const char *p = strstr(reply, "```choice"); p && !id; p = strstr(p + 1, "```choice")) {
        const char *q = p + 9;
        while (ws((unsigned char)*q)) q++;
        const char *s = q;
        while (idc((unsigned char)*q)) q++;
        if (q == s) continue;
        const char *e = q;
        while (ws((unsigned char)*q)) q++;
        if (!strncmp(q, "```", 3)) id = strndup(s, (size_t)(e - s));
    }
    if (why) {
        char *w = between(reply, "<why>", "</why>"), *st = h2_strip(w ? w : "");
        size_t i = 0;
        long c = 0;
        for (; st[i]; i++) if (((unsigned char)st[i] & 0xC0) != 0x80 && c++ == 2000) break;
        st[i] = 0;
        free(w);
        *why = st;
    }
    return id;
}

/* ---------------------------------------------------------------- mission and files */

char *h2_selection_mission(const h2_bench *bp, int n, const char *pool_kind, const char *ids, char **err)
{
    char *head = h2_prompt_select(bp, n, pool_kind, "", err);
    if (!head) return NULL;
    h2_sb b = { 0 };
    h2_sb_put(&b, head);
    h2_sb_printf(&b, "\n\n# YOUR EVIDENCE\n\nIt is on disk. Read it -- do not answer from this message alone.\n\n"
                     "context/task.md                 the instructions\n"
                     "context/source/                 task source materials, when supplied\n"
                     "context/candidates/<id>.md      one file per candidate: %s\n"
                     "\nOpen every candidate before choosing. Choose exactly one of: %s.", ids, ids);
    free(head);
    return h2_sb_take(&b);
}

char *h2_candidate_file(const char *anon, const char *text)
{
    long lines = 1;
    for (const char *p = text; *p; p++) lines += *p == '\n';
    h2_sb b = { 0 };
    h2_sb_printf(&b, "<!-- candidate %s: ", anon);
    h2_sb_thousands(&b, h2_chars(text));
    h2_sb_put(&b, " chars, ");
    h2_sb_thousands(&b, lines);
    h2_sb_put(&b, " lines. COMPLETE -- nothing trimmed. Navigate with grep/offsets; evaluating a "
                  "candidate means opening the part that determines whether it works.\n-->\n");
    h2_sb_put(&b, text);
    return h2_sb_take(&b);
}

/* ---------------------------------------------------------------- selection */

static int is_base(const char *label) { return !strncmp(label, "base", 4); }

static void sel_init(h2_selection *sel, const char *task_id, int k, const char *mode)
{
    memset(sel, 0, sizeof *sel);
    sel->task_id = strdup(task_id);
    sel->mode = strdup(mode);
    sel->k = k;
    sel->id_map = json_object();
    sel->dropped = json_array();
    sel->evidence = "deliverable";
}

static void set(char **f, const char *v)
{
    free(*f);
    *f = v ? strdup(v) : NULL;
}

/* _render_pool: label -> candidate, for those with a non-blank deliverable */
static json_t *render_pool(const json_t *candidates, h2_selection *sel)
{
    json_t *pool = json_object(), *c;
    size_t i;
    json_array_foreach(candidates, i, c) {
        const char *label = json_string_value(json_object_get(c, "label"));
        if (!label) continue;
        const char *d = json_string_value(json_object_get(c, "deliverable"));
        int good = json_is_true(json_object_get(c, "ok")) && json_is_true(json_object_get(c, "delivered"));
        char *st = good ? h2_strip(d ? d : "") : NULL;
        if (!good || !*st) json_array_append_new(sel->dropped, json_string(label));
        else json_object_set(pool, label, c);
        free(st);
    }
    return pool;
}

static void chosen(h2_selection *sel, const json_t *pool)
{
    const json_t *c = json_object_get(pool, sel->chosen_label);
    set(&sel->chosen_run_id, json_string_value(json_object_get(c, "run_id")));
    if (!sel->chosen_run_id) set(&sel->chosen_run_id, "");
    sel->chosen_is_base = is_base(sel->chosen_label);
}

/* str(exc)[:n] in code points */
static char *cut(const char *s, long n)
{
    size_t i = 0;
    long c = 0;
    for (; s[i]; i++) if (((unsigned char)s[i] & 0xC0) != 0x80 && c++ == n) break;
    return strndup(s, i);
}

/* _fallback: 1 when a stand-in was chosen */
static int fallback(h2_selection *sel, const json_t *pool, const char *pool_kind, const char *exc)
{
    size_t n;
    const char *k;
    json_t *v;
    const char *pick = NULL;
    json_object_foreach((json_t *)pool, k, v)
        if (is_base(k) && (!pick || strcmp(k, pick) < 0)) pick = k;
    if (!pick && !strcmp(pool_kind, "finals"))
        json_object_foreach((json_t *)pool, k, v) if (!pick || strcmp(k, pick) < 0) pick = k;
    if (!pick) {
        char *c = cut(exc, 350);
        h2_sb e = { 0 };
        h2_sb_printf(&e, "%s; no delivered base artifact was available for a neutral fallback", c);
        free(c);
        free(sel->error);
        sel->error = h2_sb_take(&e);
        return 0;
    }
    (void)n;
    set(&sel->chosen_label, pick);
    set(&sel->chosen_id, "");
    json_object_foreach(sel->id_map, k, v)
        if (!strcmp(json_string_value(v), pick)) { set(&sel->chosen_id, k); break; }
    sel->fallback = 1;
    free(sel->error);
    sel->error = cut(exc, 400);
    return 1;
}

void h2_sel_job_free(h2_sel_job *j)
{
    json_decref(j->pool);
    json_decref(j->files);
    free(j->mission);
    free(j->ids);
    memset(j, 0, sizeof *j);
}

int h2_selection_prepare(const h2_bench *bp, const char *task_id, const char *task_text, const json_t *source,
                         const json_t *leak_globs, int k, const char *mode, const json_t *candidates,
                         const char *pool_kind, h2_selection *sel, h2_sel_job *job)
{
    memset(job, 0, sizeof *job);
    sel_init(sel, task_id, k, mode);
    job->pool = render_pool(candidates, sel);
    sel->n_candidates = (int)json_object_size(job->pool);
    if (!json_object_size(job->pool)) {
        set(&sel->error, "no candidate produced an artifact");
        return -1;
    }
    json_t *labels = json_array();
    const char *key;
    json_t *v;
    json_object_foreach(job->pool, key, v) json_array_append_new(labels, json_string(key));
    json_decref(sel->id_map);
    sel->id_map = h2_assign_ids(labels, task_id, k, mode);
    json_decref(labels);

    /* task.md and source/ as the context has them, then the candidates */
    h2_ctx_in in = { .task = task_text, .source = source, .leak_globs = leak_globs };
    char *err = NULL;
    h2_ctx *c = h2_context_build(&in, &err);
    if (!c) {
        set(&sel->error, err ? err : "could not build the selection context");
        free(err);
        return -1;
    }
    job->files = json_incref(c->files);
    h2_context_free(c);
    size_t nid = json_object_size(sel->id_map), i = 0;
    const char **idv = calloc(nid + 1, sizeof *idv);
    json_object_foreach(sel->id_map, key, v) {
        idv[i++] = key;
        h2_sb rel = { 0 };
        h2_sb_printf(&rel, "candidates/%s.md", key);
        const json_t *cand = json_object_get(job->pool, json_string_value(v));
        char *body = h2_candidate_file(key, json_string_value(json_object_get(cand, "deliverable")));
        json_object_set_new(job->files, h2_sb_take(&rel), json_string(body));
        free(body);
        free(rel.p);
    }
    qsort(idv, nid, sizeof *idv, cmp_str);
    h2_sb ids = { 0 };
    h2_join(&ids, ", ", (int)nid, idv);
    free(idv);
    job->ids = h2_sb_take(&ids);
    job->mission = h2_selection_mission(bp, (int)nid, pool_kind, job->ids, &err);
    char *verdict = job->mission ? h2_verdict_problem(job->files) : NULL;
    if (!job->mission || verdict) {
        set(&sel->error, verdict ? verdict : err);
        free(verdict);
        free(err);
        return -1;
    }
    free(err);
    return 0;
}

int h2_selection_finish(h2_selection *sel, const h2_sel_job *job, const char *pool_kind, const char *reply,
                        const char *proposer_error, double usd)
{
    sel->usd += usd;
    char *exc = NULL;
    if (!reply) exc = strdup(proposer_error ? proposer_error : "proposer error");
    else {
        char *why = NULL, *anon = h2_parse_choice(reply, &why);
        if (!anon) exc = strdup("no ```choice block in the reply");
        else if (!json_object_get(sel->id_map, anon)) {
            char *rep = h2_py_repr_str(anon, strlen(anon));
            h2_sb e = { 0 };
            h2_sb_printf(&e, "chose %s, which is not one of %s", rep, job->ids);
            exc = h2_sb_take(&e);
            free(rep);
        } else {
            free(sel->why);
            sel->why = why;
            why = NULL;
            set(&sel->chosen_id, anon);
            set(&sel->chosen_label, json_string_value(json_object_get(sel->id_map, anon)));
            sel->ok = 1;
        }
        free(why);
        free(anon);
    }
    int out = 0;
    if (exc && !fallback(sel, job->pool, pool_kind, exc)) out = -1;
    else chosen(sel, job->pool);
    free(exc);
    return out;
}

int h2_run_selection(oc_net *n, const h2_channel *ch, const h2_bench *bp, const char *task_id,
                     const char *task_text, const json_t *source, const json_t *leak_globs, int k,
                     const char *mode, const json_t *candidates, const char *pool_kind, h2_selection *sel)
{
    h2_sel_job job;
    if (h2_selection_prepare(bp, task_id, task_text, source, leak_globs, k, mode, candidates, pool_kind, sel, &job)) {
        h2_sel_job_free(&job);
        return -1;
    }
    h2_sb label = { 0 };
    h2_sb_printf(&label, "select.%s%d", mode, k);
    h2_reply r;
    int rc = h2_propose(n, ch, job.mission, "", job.files, h2_sb_take(&label), NULL, 0, &r);
    int out = h2_selection_finish(sel, &job, pool_kind, rc ? NULL : (r.text ? r.text : ""), r.error, r.cost_usd);
    h2_reply_free(&r);
    free(label.p);
    h2_sel_job_free(&job);
    return out;
}

int h2_trivial_selection(const char *task_id, int k, const char *mode, const json_t *candidates,
                         h2_selection *sel)
{
    sel_init(sel, task_id, k, mode);
    sel->trivial = 1;
    if (json_array_size(candidates) > 1) {
        set(&sel->error, "trivial_selection expects at most one candidate (the k=1 final)");
        return -1;
    }
    json_t *pool = render_pool(candidates, sel);
    sel->n_candidates = (int)json_object_size(pool);
    if (!json_object_size(pool)) {
        set(&sel->error, "no candidate produced an artifact (finals-only pool has no base fallback)");
        json_decref(pool);
        return -1;
    }
    const char *label = json_object_iter_key(json_object_iter(pool));
    sel->ok = 1;
    set(&sel->chosen_id, "A");
    set(&sel->chosen_label, label);
    json_object_set_new(sel->id_map, "A", json_string(label));
    chosen(sel, pool);
    set(&sel->why, "trivial pool: single final at k=1; delivered without a selector session");
    json_decref(pool);
    return 0;
}

/* ctx[prefix + rel] = text for every file of a tree; the context is one flat object of texts,
 * a nested one arrives on the server as an empty file */
static void put_tree(json_t *ctx, const char *prefix, const json_t *tree)
{
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)tree, rel, v) {
        h2_sb p = { 0 };
        h2_sb_printf(&p, "%s%s", prefix, rel);
        json_object_set(ctx, h2_sb_take(&p), v);
        free(p.p);
    }
}

json_t *h2_reflect_context(const char *task_id, const char *task_text, const char *mode, int k,
                           const char *chosen_label, const char *why, const json_t *candidates,
                           const json_t *runs, const json_t *trees, const json_t *base_tree,
                           const json_t *decisions)
{
    json_t *ctx = json_object(), *labels = json_array(), *v;
    const char *key;
    json_object_set_new(ctx, "task.md", json_string(task_text ? task_text : ""));
    /* the ids the selector saw: over the same pool, so without the dropped candidates */
    h2_selection drop = { .dropped = json_array() };
    json_t *shown = render_pool(candidates, &drop);
    json_object_foreach(shown, key, v) json_array_append_new(labels, json_string(key));
    json_t *ad = json_pack("{s:s,s:o,s:s}", "chosen_label", chosen_label ? chosen_label : "",
                           "id_map", h2_assign_ids(labels, task_id, k, mode), "reason", why ? why : "");
    char *text = json_dumps(ad, JSON_INDENT(2) | JSON_PRESERVE_ORDER);
    json_object_set_new(ctx, "adoption.json", json_string(text ? text : ""));
    free(text);
    json_decref(ad);
    json_decref(labels);
    json_decref(shown);
    json_decref(drop.dropped);
    put_tree(ctx, "base_harness/", base_tree);
    /* every stage's harness, not only the finals': the edit that worked may be in no final */
    json_object_foreach((json_t *)trees, key, v) {
        if (is_base(key)) continue;
        h2_sb p = { 0 };
        if (chosen_label && !strcmp(key, chosen_label)) h2_sb_put(&p, "harness/");
        else h2_sb_printf(&p, "pool/%s/harness/", key);
        put_tree(ctx, h2_sb_take(&p), v);
        free(p.p);
    }
    json_object_foreach((json_t *)runs, key, v) {
        const char *d = json_string_value(json_object_get(v, "deliverable"));
        h2_sb p = { 0 };
        h2_sb_printf(&p, "deliverables/%s.md", key);
        json_object_set_new(ctx, h2_sb_take(&p), json_string(d && *d ? d : "(this run delivered nothing)\n"));
        free(p.p);
    }
    json_object_foreach((json_t *)decisions, key, v) {
        h2_sb p = { 0 };
        h2_sb_printf(&p, "decisions/%s.md", key);
        json_object_set_new(ctx, h2_sb_take(&p), json_string(json_is_string(v) ? json_string_value(v) : ""));
        free(p.p);
    }
    return ctx;
}

static json_t *parse_experience(const char *text_in);

/* <tag>(.*?)</tag> (DOTALL), malloc'd or NULL */
static char *xp_between(const char *s, const char *open, const char *close)
{
    const char *a = strstr(s, open), *b = a ? strstr(a + strlen(open), close) : NULL;
    return b ? strndup(a + strlen(open), (size_t)(b - a - strlen(open))) : NULL;
}

json_t *h2_reflect_adoption(oc_net *n, const h2_channel *ch, const h2_bench *bp,
                            const char *task_id, const char *task_text,
                            const char *mode, int k,
                            const char *chosen_label, const char *why,
                            const json_t *candidates, const json_t *runs, const json_t *trees,
                            const json_t *base_tree, const json_t *decisions,
                            char **err)
{
    *err = NULL;
    json_t *ctx = h2_reflect_context(task_id, task_text, mode, k, chosen_label, why, candidates, runs, trees,
                                     base_tree, decisions);

    char *exp_prompt = h2_prompt_experience(bp, err);
    if (!exp_prompt) { json_decref(ctx); return NULL; }
    h2_sb m = { 0 };
    h2_sb_put(&m, exp_prompt);
    free(exp_prompt);
    h2_sb_printf(&m,
                 "\n\n# WHAT HAPPENED\n\n"
                 "Harness `%s` was adopted. The selection reasoning was:\n\n%s\n\n"
                 "context/adoption.json maps any anonymous IDs in that reasoning to rollout labels. "
                 "The selector compared only the final compositions. Compare context/harness/ with "
                 "context/base_harness/ and the harnesses in context/pool/, and what each run reached in "
                 "context/deliverables/: an earlier run, a base run included, may have done better than "
                 "the adopted one. Read the decisions and execution contrasts before writing.\n\n"
                 "context/task.md                  the instructions\n"
                 "context/harness/                 the adopted harness\n"
                 "context/base_harness/            the harness it was adopted from\n"
                 "context/pool/<label>/harness/    the other stages' harnesses\n"
                 "context/deliverables/<label>.md  what each run delivered (base<n>: the base harness)\n"
                 "context/decisions/<label>.md     the stage decisions\n",
                 chosen_label ? chosen_label : "", why ? why : "");

    h2_sb lab = { 0 };
    h2_sb_printf(&lab, "experience.%s%d", mode, k);
    char *msg = h2_sb_take(&m), *label = h2_sb_take(&lab);
    json_t *exp = NULL;
    char *tail = NULL;
    /* a reply without a usable <experience> block stores nothing; ask once more before giving up */
    for (int attempt = 0; attempt < 2; attempt++) {
        h2_sb am = { 0 };
        h2_sb_put(&am, msg);
        if (attempt)
            h2_sb_put(&am, "\n\nYOUR PREVIOUS REPLY HAD NO USABLE <experience> BLOCK. Reply again and end "
                           "with the <experience> block, with non-empty cue:, lesson: and evidence: lines.\n");
        char *amsg = h2_sb_take(&am);
        h2_reply r;
        int rc = h2_propose(n, ch, amsg, "", ctx, label, NULL,
                            ch->attempts ? ch->attempts : H2_TRANSPORT_ATTEMPTS, &r);
        free(amsg);
        if (rc) { *err = strdup(r.error ? r.error : "experience session failed"); h2_reply_free(&r); break; }
        json_decref(exp);
        exp = parse_experience(r.text ? r.text : "");
        free(tail);
        size_t len = r.text ? strlen(r.text) : 0;
        tail = strdup(r.text ? r.text + (len > 400 ? len - 400 : 0) : "");
        h2_reply_free(&r);
        if (h2_lib_has_experience(exp)) break;
    }
    free(msg);
    free(label);
    json_decref(ctx);
    if (exp && !h2_lib_has_experience(exp) && !*err) {
        h2_sb e = { 0 };
        h2_sb_printf(&e, "the experience reply had no usable <experience> block after 2 attempts; "
                         "nothing stored. Reply ended: ...%s", tail ? tail : "");
        *err = h2_sb_take(&e);
    }
    free(tail);
    return exp;
}

/* edits and the <experience> fields of an experience reply */
static json_t *parse_experience(const char *text_in)
{
    json_t *exp = json_object();
    const char *r_text = text_in;
    char *edits = xp_between(r_text, "<edits>", "</edits>");
    if (edits) {
        char *s = h2_strip(edits);
        if (*s) json_object_set_new(exp, "edits", json_string(s));
        free(s);
        free(edits);
    }
    char *block = xp_between(r_text, "<experience>", "</experience>");
    if (block) {
        char *text = h2_strip(block);
        free(block);
        char *line = strtok(text, "\n");
        while (line) {
            char *colon = strchr(line, ':');
            if (colon) {
                *colon = '\0';
                char *key = h2_strip(line);
                char *val = h2_strip(colon + 1);
                if ((!strcmp(key, "cue") || !strcmp(key, "lesson") || !strcmp(key, "evidence") ||
                     !strcmp(key, "confidence")) && *val)
                    json_object_set_new(exp, key, json_string(val));
                free(key);
                free(val);
            }
            line = strtok(NULL, "\n");
        }
        free(text);
    }
    return exp;
}

json_t *h2_selection_dict(const h2_selection *s)
{
#define S(x) ((x) ? (x) : "")
    return json_pack("{s:s,s:s,s:i,s:s,s:s,s:s,s:b,s:s,s:O,s:O,s:i,s:b,s:b,s:s,s:f,s:{},s:b,s:s}",
                     "task_id", S(s->task_id), "mode", S(s->mode), "k", s->k, "chosen_id", S(s->chosen_id),
                     "chosen_label", S(s->chosen_label), "chosen_run_id", S(s->chosen_run_id),
                     "chosen_is_base", s->chosen_is_base, "why", S(s->why), "id_map", s->id_map,
                     "dropped", s->dropped, "n_candidates", s->n_candidates, "ok", s->ok,
                     "fallback", s->fallback, "error", S(s->error), "usd", s->usd, "experience",
                     "trivial", s->trivial, "evidence", s->evidence ? s->evidence : "deliverable");
#undef S
}

void h2_selection_free(h2_selection *s)
{
    free(s->task_id);
    free(s->mode);
    free(s->chosen_id);
    free(s->chosen_label);
    free(s->chosen_run_id);
    free(s->why);
    free(s->error);
    json_decref(s->id_map);
    json_decref(s->dropped);
    memset(s, 0, sizeof *s);
}
