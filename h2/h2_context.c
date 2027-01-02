/* h2_context.c - see h2_context.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0. */
#include "h2_context.h"
#include "h2_diff.h"
#include "h2_oc.h"
#include "h2_prompts.h"
#include "h2_tree.h"
#include "h2_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- fnmatch */

/* fnmatch.translate: '*' any run (also '/'), '?' one character, [seq] / [!seq] a class whose
 * leading ']' is literal; a '[' with no closing ']' is literal. Characters are code points. */
static size_t cp_len(const char *s)
{
    unsigned char c = (unsigned char)*s;
    return c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
}

static unsigned long cp_at(const char *s)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t l = cp_len(s);
    if (l == 1) return u[0];
    if (l == 2) return ((u[0] & 0x1fUL) << 6) | (u[1] & 0x3f);
    if (l == 3) return ((u[0] & 0x0fUL) << 12) | ((u[1] & 0x3fUL) << 6) | (u[2] & 0x3f);
    return ((u[0] & 0x07UL) << 18) | ((u[1] & 0x3fUL) << 12) | ((u[2] & 0x3fUL) << 6) | (u[3] & 0x3f);
}

/* the end of a class starting at p ('['), or NULL when it does not close */
static const char *class_end(const char *p)
{
    const char *q = p + 1;
    if (*q == '!') q++;
    if (*q == ']') q++;
    while (*q && *q != ']') q++;
    return *q ? q : NULL;
}

static int in_class(const char *p, const char *e, unsigned long c)
{
    const char *q = p + 1;
    int neg = *q == '!', hit = 0;
    if (neg) q++;
    while (q < e) {
        unsigned long lo = cp_at(q);
        const char *n = q + cp_len(q);
        if (*n == '-' && n + 1 < e) {
            unsigned long hi = cp_at(n + 1);
            if (lo <= c && c <= hi) hit = 1;
            q = n + 1 + cp_len(n + 1);
        } else {
            if (lo == c) hit = 1;
            q = n;
        }
    }
    return hit != neg;
}

#ifndef OC_BLOOD
int h2_fnmatch(const char *s, const char *p)
{
    while (*p) {
        if (*p == '*') {
            while (*p == '*') p++;
            if (!*p) return 1;
            for (const char *t = s;; t += cp_len(t)) {
                if (h2_fnmatch(t, p)) return 1;
                if (!*t) return 0;
            }
        }
        if (!*s) return 0;
        if (*p == '?') { s += cp_len(s); p++; continue; }
        if (*p == '[') {
            const char *e = class_end(p);
            if (e) {
                if (!in_class(p, e, cp_at(s))) return 0;
                s += cp_len(s);
                p = e + 1;
                continue;
            }
        }
        size_t l = cp_len(p);
        if (strncmp(s, p, l)) return 0;
        s += l;
        p += l;
    }
    return !*s;
}

#endif /* OC_BLOOD */

/* str(pattern).replace("\\", "/").lstrip("./") */
static char *norm_glob(const char *g)
{
    char *o = strdup(g ? g : "");
    for (char *p = o; *p; p++) if (*p == '\\') *p = '/';
    char *a = o;
    while (*a == '.' || *a == '/') a++;
    memmove(o, a, strlen(a) + 1);
    return o;
}

static int leaks(const char *rel, const json_t *globs)
{
    size_t i;
    json_t *g;
    json_array_foreach(globs, i, g) {
        char *pat = norm_glob(json_string_value(g));
        h2_sb any = { 0 };
        h2_sb_put(&any, "*/");
        h2_sb_put(&any, pat);
        int hit = h2_fnmatch(rel, pat) || h2_fnmatch(rel, h2_sb_take(&any));
        free(any.p);
        free(pat);
        if (hit) return 1;
    }
    return 0;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

/* PurePath ordering: component by component */
static int cmp_path(const void *a, const void *b)
{
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    for (;;) {
        size_t xl = strcspn(x, "/"), yl = strcspn(y, "/");
        size_t m = xl < yl ? xl : yl;
        int c = memcmp(x, y, m);
        if (c) return c;
        if (xl != yl) return xl < yl ? -1 : 1;
        if (!x[xl] || !y[yl]) return (x[xl] != 0) - (y[yl] != 0);
        x += xl + 1;
        y += yl + 1;
    }
}

static const char **keys(const json_t *o, size_t *n, int (*cmp)(const void *, const void *))
{
    const char **v = calloc(json_object_size(o) + 1, sizeof *v);
    const char *k;
    json_t *x;
    *n = 0;
    if (!v) return NULL;
    json_object_foreach((json_t *)o, k, x) v[(*n)++] = k;
    qsort(v, *n, sizeof *v, cmp);
    return v;
}

#ifndef OC_BLOOD
char *h2_leak_problem(const json_t *files, const json_t *globs)
{
    if (!json_array_size(globs)) return NULL;
    size_t n, hits = 0;
    const char **k = keys(files, &n, cmp_str);
    h2_sb b = { 0 };
    for (size_t i = 0; k && i < n; i++) {
        if (!leaks(k[i], globs)) continue;
        if (hits == 8) { hits++; continue; }
        h2_sb_put(&b, hits++ ? ", " : "answer-key path(s) would enter model context: ");
        h2_sb_put(&b, k[i]);
    }
    free(k);
    return hits ? h2_sb_take(&b) : NULL;
}

#endif /* OC_BLOOD */

/* ---------------------------------------------------------------- grader verdicts */

/* Path(rel).suffix */
static const char *suffix(const char *rel, char *buf, size_t n)
{
    const char *name = strrchr(rel, '/');
    name = name ? name + 1 : rel;
    const char *dot = strrchr(name, '.');
    buf[0] = 0;
    if (dot && dot > name && dot[1]) {
        snprintf(buf, n, "%s", dot);
        for (char *p = buf; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    }
    return buf;
}

static int scanned(const char *rel)
{
    char sfx[64];
    suffix(rel, sfx, sizeof sfx);
    for (int i = 0; h2_marker_suffixes[i]; i++) if (!strcmp(sfx, h2_marker_suffixes[i])) return 1;
    return 0;
}

static long cps(const char *s, size_t n)
{
    long c = 0;
    for (size_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80;
    return c;
}

static size_t off(const char *s, size_t n, long k)
{
    size_t i = 0;
    long c = 0;
    for (; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80 && c++ == k) break;
    return i;
}

/* "{rel!r} contains marker {m!r} at offset {where} ({excerpt!r})" */
static void found_in_body(h2_sb *b, const char *rel, const char *m, const char *body, const char *at, const char *what)
{
    size_t n = strlen(body);
    long where = cps(body, (size_t)(at - body));
    size_t from = off(body, n, where > 60 ? where - 60 : 0), to = off(body, n, where + 120);
    char *r = h2_py_repr_str(rel, strlen(rel)), *mr = h2_py_repr_str(m, strlen(m));
    char *ex = h2_py_repr_str(body + from, to - from);
    h2_sb_printf(b, "%s contains %s %s at offset %ld (%s)", r, what, mr, where, ex);
    free(r); free(mr); free(ex);
}

char *h2_verdict_problem(const json_t *files)
{
    size_t n;
    const char **k = keys(files, &n, cmp_path);
    char *err = NULL;
    for (size_t i = 0; k && i < n && !err; i++) {
        for (int j = 0; h2_grader_markers[j] && !err; j++)
            if (strstr(k[i], h2_grader_markers[j])) {
                h2_sb b = { 0 };
                char *r = h2_py_repr_str(k[i], strlen(k[i])), *mr = h2_py_repr_str(h2_grader_markers[j], strlen(h2_grader_markers[j]));
                h2_sb_printf(&b, "grader verdict would enter model context: %s matched marker %s in its NAME. "
                                 "The tripwire in core.context fired -- this is a leak, not a false positive "
                                 "to widen around. Find the read path that produced it.", r, mr);
                free(r); free(mr);
                err = h2_sb_take(&b);
            }
        if (err || !scanned(k[i])) continue;
        const char *body = json_string_value(json_object_get(files, k[i]));
        for (int j = 0; body && h2_grader_markers[j] && !err; j++) {
            const char *at = strstr(body, h2_grader_markers[j]);
            if (!at) continue;
            h2_sb b = { 0 };
            h2_sb_put(&b, "grader verdict would enter model context: ");
            found_in_body(&b, k[i], h2_grader_markers[j], body, at, "marker");
            h2_sb_put(&b, ". The tripwire in core.context fired -- this is a leak, not a false positive "
                          "to widen around. Find the read path that produced it.");
            err = h2_sb_take(&b);
        }
    }
    free(k);
    return err;
}

char *h2_tree_verdict_problem(const json_t *tree)
{
    size_t n;
    const char **k = keys(tree, &n, cmp_str);
    char *err = NULL;
    for (size_t i = 0; k && i < n && !err; i++) {
        for (int j = 0; h2_grader_markers[j] && !err; j++)
            if (strstr(k[i], h2_grader_markers[j])) {
                h2_sb b = { 0 };
                char *r = h2_py_repr_str(k[i], strlen(k[i])), *mr = h2_py_repr_str(h2_grader_markers[j], strlen(h2_grader_markers[j]));
                h2_sb_printf(&b, "harness file %s has grader-verdict marker %s in its NAME; rename it -- files "
                                 "carrying these strings cannot be served as evidence to later tasks", r, mr);
                free(r); free(mr);
                err = h2_sb_take(&b);
            }
        if (err || !scanned(k[i])) continue;
        const char *body = json_string_value(json_object_get(tree, k[i]));
        for (int j = 0; body && h2_grader_markers[j] && !err; j++) {
            const char *at = strstr(body, h2_grader_markers[j]);
            if (!at) continue;
            h2_sb b = { 0 };
            h2_sb_put(&b, "harness file ");
            found_in_body(&b, k[i], h2_grader_markers[j], body, at, "grader-verdict marker");
            h2_sb_put(&b, "; remove or rename that string -- files carrying it cannot be served as evidence "
                          "to later tasks");
            err = h2_sb_take(&b);
        }
    }
    free(k);
    return err;
}

/* ---------------------------------------------------------------- build */

static void put(json_t *files, const char *rel, const char *text)
{
    json_object_set_new(files, rel, json_string(text ? text : ""));
}

/* "__pycache__" in Path(rel).parts */
static int in_pycache(const char *rel)
{
    for (const char *p = rel; p; p = strchr(p, '/') ? strchr(p, '/') + 1 : NULL)
        if (!strncmp(p, "__pycache__", 11) && (p[11] == '/' || !p[11])) return 1;
    return 0;
}

/* _copy_tree leaves out __pycache__ and .pyc */
static int dropped(const char *rel)
{
    size_t n = strlen(rel);
    return in_pycache(rel) || (n >= 4 && !strcmp(rel + n - 4, ".pyc"));
}

static char *prefixed(const char *prefix, const char *rel)
{
    h2_sb b = { 0 };
    h2_sb_put(&b, prefix);
    h2_sb_put(&b, rel);
    return h2_sb_take(&b);
}

static void write_rollout(h2_ctx *c, const json_t *r)
{
    const char *label = json_string_value(json_object_get(r, "label"));
    if (!label) label = "";
    char *rel = prefixed("rollouts/", label);
    h2_sb p = { 0 };
    h2_sb_put(&p, rel);
    h2_sb_put(&p, ".md");
    free(rel);
    const char *traj = json_string_value(json_object_get(r, "trajectory"));
    if (traj) {
        put(c->files, h2_sb_take(&p), traj);
        json_array_append_new(c->rollouts, json_string(label));
    } else {
        const char *e = json_string_value(json_object_get(r, "trajectory_error"));
        h2_sb t = { 0 }, f = { 0 };
        h2_sb_printf(&t, "(trajectory unavailable: %s)", e ? e : "no trajectory");
        put(c->files, h2_sb_take(&p), h2_sb_take(&t));
        h2_sb_printf(&f, "%s: %s", label, e ? e : "no trajectory");
        json_array_append_new(c->failed, json_string(h2_sb_take(&f)));
        free(t.p);
        free(f.p);
    }
    free(p.p);
    json_array_append_new(c->deliverables, json_string(label));

    const json_t *files = json_object_get(r, "files");
    if (!json_object_size(files)) {
        const char *d = json_string_value(json_object_get(r, "deliverable"));
        const char *de = json_string_value(json_object_get(r, "deliverable_error"));
        h2_sb rel2 = { 0 }, t = { 0 };
        h2_sb_printf(&rel2, "deliverables/%s.md", label);
        if (de) h2_sb_printf(&t, "(deliverable unavailable: %s)", de);
        else h2_sb_put(&t, d && *d ? d : "(no deliverable produced)");
        put(c->files, h2_sb_take(&rel2), h2_sb_take(&t));
        free(rel2.p);
        free(t.p);
        return;
    }
    h2_sb index = { 0 };
    h2_sb_printf(&index, "# %s produced %zu file(s)\n\n", label, json_object_size(files));
    const char *name;
    json_t *body;
    int first = 1;
    json_object_foreach((json_t *)files, name, body) {
        h2_sb safe = { 0 }, rel2 = { 0 };
        for (const char *q = name; *q; q++) { if (*q == '/') h2_sb_put(&safe, "__"); else h2_sb_putn(&safe, q, 1); }
        const char *s = *h2_sb_take(&safe) ? safe.p : "unnamed";
        size_t sl = strlen(s);
        h2_sb_printf(&rel2, "deliverables/%s/%s%s", label, s, sl >= 4 && !strcmp(s + sl - 4, ".txt") ? "" : ".txt");
        const char *text = json_string_value(body) ? json_string_value(body) : "";
        put(c->files, h2_sb_take(&rel2), text);
        if (!first) h2_sb_put(&index, "\n");
        first = 0;
        h2_sb_printf(&index, "- `%s`  (", name);
        h2_sb_thousands(&index, cps(text, strlen(text)));
        h2_sb_put(&index, " chars extracted)");
        free(safe.p);
        free(rel2.p);
    }
    h2_sb_put(&index,
        "\n\nEach `.txt` is the artifact converted to text by the SAME reader the "
        "work\nis assessed through, so reason about correctness from these -- an "
        "artifact\nthat does not survive that conversion is treated as unreadable "
        "however good\nit looks. `images/` holds any images from the same set, which "
        "are also part\nof how the work is read.\n");
    h2_sb rel2 = { 0 };
    h2_sb_printf(&rel2, "deliverables/%s/INDEX.md", label);
    put(c->files, h2_sb_take(&rel2), h2_sb_take(&index));
    free(rel2.p);
    free(index.p);
}

/* the harness as read back from a written directory, __pycache__ and .pyc left out */
static json_t *read_back(const json_t *files)
{
    json_t *m = json_object(), *rej = json_array(), *v;
    const char *rel;
    json_object_foreach((json_t *)files, rel, v)
        if (!dropped(rel)) json_object_set(m, rel, v);
    json_t *t = h2_tree_from_files(&h2_opencode_surface, m, rej);
    json_decref(m);
    json_decref(rej);
    return t;
}

/* _write_pool; NULL or the leak problem */
static char *write_pool(h2_ctx *c, const h2_ctx_in *in)
{
    size_t i;
    json_t *p;
    json_t *reference = NULL;
    json_array_foreach(in->pool, i, p) {
        const char *label = json_string_value(json_object_get(p, "label"));
        const json_t *h = json_object_get(p, "harness");
        if (!label) label = "";
        if (h) {
            char *e = h2_leak_problem(h, in->leak_globs);
            if (e) { json_decref(reference); return e; }
            const char *rel;
            json_t *v;
            json_object_foreach((json_t *)h, rel, v) {
                if (dropped(rel)) continue;
                h2_sb r = { 0 };
                h2_sb_printf(&r, "pool/%s/harness/%s", label, rel);
                put(c->files, h2_sb_take(&r), json_string_value(v));
                free(r.p);
            }
            if (!reference) reference = in->harness ? read_back(in->harness) : json_object();
            json_t *cand = read_back(h);
            /* sorted(reference.keys() | candidate.keys()) */
            json_t *all = json_object();
            json_object_update(all, reference);
            json_object_update(all, cand);
            size_t n;
            const char **k = keys(all, &n, cmp_str);
            h2_sb d = { 0 };
            for (size_t j = 0; j < n; j++) {
                const char *a = json_string_value(json_object_get(reference, k[j]));
                const char *b = json_string_value(json_object_get(cand, k[j]));
                h2_sb from = { 0 }, to = { 0 };
                h2_sb_printf(&from, "current/%s", k[j]);
                h2_sb_printf(&to, "%s/%s", label, k[j]);
                h2_unified_diff(&d, a ? a : "", b ? b : "", h2_sb_take(&from), h2_sb_take(&to));
                free(from.p);
                free(to.p);
            }
            free(k);
            h2_sb r = { 0 };
            h2_sb_printf(&r, "pool/%s/harness.diff", label);
            put(c->files, h2_sb_take(&r), h2_sb_take(&d));
            free(r.p);
            free(d.p);
            json_decref(all);
            json_decref(cand);
        }
        const char *traj = json_string_value(json_object_get(p, "trajectory"));
        const char *perr = json_string_value(json_object_get(p, "error"));
        if (traj || perr) {
            h2_sb r = { 0 }, t = { 0 };
            h2_sb_printf(&r, "pool/%s/rollout.md", label);
            if (perr) h2_sb_printf(&t, "(unavailable: %s)", perr);
            else h2_sb_put(&t, traj);
            put(c->files, h2_sb_take(&r), h2_sb_take(&t));
            free(r.p);
            free(t.p);
            if (!perr) {
                const char *dv = json_string_value(json_object_get(p, "deliverable"));
                h2_sb r2 = { 0 };
                h2_sb_printf(&r2, "pool/%s/produced.md", label);
                put(c->files, h2_sb_take(&r2), dv && *dv ? dv : "(nothing produced)");
                free(r2.p);
            }
        }
        json_array_append_new(c->pool, json_string(label));
    }
    json_decref(reference);
    return NULL;
}

static h2_ctx *fail(h2_ctx *c, char **err, char *msg)
{
    if (err) { free(*err); *err = msg; } else free(msg);
    h2_context_free(c);
    return NULL;
}

h2_ctx *h2_context_build(const h2_ctx_in *in, char **err)
{
    h2_ctx *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->files = json_object();
    c->rollouts = json_array();
    c->deliverables = json_array();
    c->failed = json_array();
    c->pool = json_array();
    put(c->files, "task.md", in->task);

    /* source/, answer-key paths left out */
    size_t n;
    const char **k = in->source ? keys(in->source, &n, cmp_path) : NULL;
    for (size_t i = 0; k && i < n; i++) {
        if (in_pycache(k[i])) continue;
        if (leaks(k[i], in->leak_globs)) continue;
        char *rel = prefixed("source/", k[i]);
        put(c->files, rel, json_string_value(json_object_get(in->source, k[i])));
        free(rel);
        c->source_files++;
    }
    free(k);

    const char *label;
    json_t *v;
    json_object_foreach((json_t *)in->decisions, label, v) {
        h2_sb rel = { 0 };
        h2_sb_printf(&rel, "decisions/%s.md", label);
        const char *notes = json_string_value(v);
        put(c->files, h2_sb_take(&rel), notes && *notes ? notes : "No decision notes returned.");
        free(rel.p);
        c->decisions++;
    }

    size_t i;
    json_array_foreach(in->rollouts, i, v) write_rollout(c, v);

    if (in->harness) {
        char *e = h2_leak_problem(in->harness, in->leak_globs);
        if (e) return fail(c, err, e);
        const char *rel;
        json_object_foreach((json_t *)in->harness, rel, v) {
            if (dropped(rel)) continue;
            char *p = prefixed("harness/", rel);
            put(c->files, p, json_string_value(v));
            free(p);
            c->harness_files++;
        }
    }

    if (in->pool) {
        char *e = write_pool(c, in);
        if (e) return fail(c, err, e);
    }

    if (json_object_size(in->library)) {
        char *e = h2_leak_problem(in->library, in->leak_globs);
        if (e) return fail(c, err, e);
        const char *rel;
        json_object_foreach((json_t *)in->library, rel, v) {
            char *p = prefixed("library/", rel);
            put(c->files, p, json_string_value(v));
            free(p);
        }
        c->library = 1;
    }

    char *e = h2_leak_problem(c->files, in->leak_globs);
    if (!e) e = h2_verdict_problem(c->files);
    if (e) return fail(c, err, e);

    if (json_array_size(in->rollouts) && !json_array_size(c->rollouts)) {
        h2_sb b = { 0 };
        h2_sb_put(&b, "no trajectory could be rendered for ANY rollout -- the proposer would be adapting "
                      "on nothing: ");
        json_array_foreach(c->failed, i, v) {
            if (i == 4) break;
            if (i) h2_sb_put(&b, "; ");
            h2_sb_put(&b, json_string_value(v));
        }
        return fail(c, err, h2_sb_take(&b));
    }
    return c;
}

void h2_context_free(h2_ctx *c)
{
    if (!c) return;
    json_decref(c->files);
    json_decref(c->rollouts);
    json_decref(c->deliverables);
    json_decref(c->failed);
    json_decref(c->pool);
    free(c);
}

/* ---------------------------------------------------------------- layout and mission */

char *h2_context_layout(const h2_ctx *c)
{
    h2_sb b = { 0 };
    h2_sb_put(&b, "context/task.md                  the task as the agent received it");
    if (c->source_files) h2_sb_put(&b, "\ncontext/source/                 task source materials");
    if (c->decisions) h2_sb_put(&b, "\ncontext/decisions/              earlier edits and composition decisions");
    size_t nr = json_array_size(c->rollouts);
    if (nr) {
        h2_sb_put(&b, "\ncontext/rollouts/               FULL trajectories: ");
        for (size_t i = 0; i < nr && i < 6; i++)
            h2_sb_printf(&b, "%s%s.md", i ? ", " : "", json_string_value(json_array_get(c->rollouts, i)));
        if (nr > 6) h2_sb_printf(&b, " (+%zu more)", nr - 6);
    }
    if (json_array_size(c->deliverables))
        h2_sb_put(&b, "\ncontext/deliverables/<label>/    the files each rollout produced, "
                      "one per artifact (browse INDEX.md for the set)");
    if (c->harness_files)
        h2_sb_printf(&b, "\ncontext/harness/                the harness you are editing (%ld files)", c->harness_files);
    if (json_array_size(c->pool))
        h2_sb_printf(&b, "\ncontext/pool/                   %zu candidates, each with its harness and its rollout",
                     json_array_size(c->pool));
    if (c->library)
        h2_sb_put(&b, "\ncontext/library/                earlier tasks in this "
                      "area -- browse INDEX.md first, then open what looks relevant");
    return h2_sb_take(&b);
}

char *h2_context_mission(const h2_ctx *c, const char *job)
{
    char *j = h2_strip(job), *layout = h2_context_layout(c);
    h2_sb b = { 0 };
    h2_sb_put(&b, j);
    h2_sb_put(&b, "\n\n# YOUR EVIDENCE\n\n"
                  "It is on disk, in `context/`. Read it -- do not answer from this message alone.\n\n");
    h2_sb_put(&b, layout);
    h2_sb_put(&b,
        "\n\n"
        "Every trajectory EVENT is present: the trajectory was not clipped to fit this "
        "mission. An individual observation may contain an explicit renderer-truncation "
        "marker; that marker is ours, not behavior by the solver. Do not diagnose it as a "
        "solver failure.\n\n"
        "Read `task.md` and the current harness first. Inventory every available rollout "
        "or candidate and inspect each at least once before deciding. For a candidate, "
        "compare what changed from its editing baseline, what behavior changed in its "
        "rollout, what improved, and what regressed or remained unresolved. Then "
        "deep-read the evidence relevant to any edit. Cite the specific trajectory "
        "moment behind every change; one you cannot trace to a moment is speculation.");
    free(j);
    free(layout);
    return h2_sb_take(&b);
}
