/* h2_lib.c - see h2_lib.h. Derived from Harness² (Copyright 2026 Google LLC), Apache License
 * 2.0. */
#include "h2_lib.h"
#include "h2_context.h"
#include "h2_oc.h"
#include "h2_util.h"
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct h2_lib {
    char *root;            /* library root */
    char *domain;          /* the domain */
    char *domain_dir;      /* one directory name for it */
    char *dir;             /* root/domain_dir */
    const h2_surface *s;
} h2_lib;

static char *join2(const char *a, const char *b)
{
    h2_sb p = { 0 };
    h2_sb_printf(&p, "%s/%s", a, b);
    return h2_sb_take(&p);
}

static char *slurp_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    h2_sb b = { 0 };
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) h2_sb_putn(&b, buf, n);
    fclose(f);
    return h2_sb_take(&b);
}

static int write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int rc = fputs(text, f) == EOF ? -1 : 0;
    fclose(f);
    return rc;
}

/* Recursively remove a directory tree. */
static int remove_dir(const char *path)
{
    DIR *d = opendir(path);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *p = join2(path, e->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (remove_dir(p)) rc = -1;
        } else if (unlink(p)) rc = -1;
        free(p);
    }
    closedir(d);
    if (!rc && rmdir(path)) rc = -1;
    return rc;
}

/* task_id with "/" -> "__" (malloc'd, never NULL) */
char *h2_lib_slug(const char *task_id)
{
    h2_sb b = { 0 };
    for (const char *p = task_id; *p; p++)
        h2_sb_printf(&b, *p == '/' ? "__" : "%c", *p);
    return h2_sb_take(&b);
}

/* one directory name for a domain: runs of whitespace and [/\] collapse to "__",
 * or "unknown" when empty (malloc'd, never NULL) */
char *h2_lib_domain_dir(const char *domain)
{
    h2_sb b = { 0 };
    int in_sep = 1;  /* leading separators are dropped */
    for (const char *p = domain; *p; p++) {
        unsigned char c = (unsigned char)*p;
        int sep = c == ' ' || c == '/' || c == '\\' || (c >= '\t' && c <= '\r');
        if (sep) { in_sep = 1; continue; }
        if (in_sep && b.len) h2_sb_put(&b, "__");
        in_sep = 0;
        h2_sb_putn(&b, (const char *)p, 1);
    }
    char *t = h2_sb_take(&b);
    if (!*t) { free(t); return strdup("unknown"); }
    return t;
}

/* cue/lesson/evidence all present and non-empty strings */
int h2_lib_has_experience(const json_t *experience)
{
    if (!json_is_object(experience)) return 0;
    const char *keys[3] = { "cue", "lesson", "evidence" };
    for (int i = 0; i < 3; i++) {
        const char *v = json_string_value(json_object_get(experience, keys[i]));
        if (!v || !*v) return 0;
        char *s = h2_strip(v);
        int empty = !*s;
        free(s);
        if (empty) return 0;
    }
    return 1;
}

/* one-line census of the components in a tree, as library.py's _inventory */
static char *inventory(const h2_lib *l, const json_t *tree)
{
    json_t *skills_j = h2_skill_names(l->s, tree);
    long skills = json_array_size(skills_j);
    json_decref(skills_j);
    json_t *suba_j = h2_subagent_names(l->s, tree);
    long suba = json_array_size(suba_j);
    json_decref(suba_j);
    size_t pl = l->s->plugin_dir ? strlen(l->s->plugin_dir) : 0;
    long scripts = 0, plugins = 0;
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)tree, rel, v) {
        if (!strncmp(rel, "scripts/", 8)) scripts++;
        else if (pl && !strncmp(rel, l->s->plugin_dir, pl) && rel[pl] == '/') plugins++;
    }
    char *on = h2_always_on_text(l->s, tree);
    long chars = h2_chars(on);
    free(on);
    h2_sb b = { 0 };
    int any = 0;
#define ADD_BIT(cnt, name)                                                  \
    do {                                                                    \
        if (cnt) {                                                          \
            if (any) h2_sb_put(&b, ", ");                                   \
            h2_sb_printf(&b, "%ld %s", (long)(cnt), (name));                \
            any = 1;                                                        \
        }                                                                   \
    } while (0)
    ADD_BIT(skills, "skills");
    ADD_BIT(suba, "sub_agents");
    ADD_BIT(scripts, "scripts");
    ADD_BIT(plugins, "plugins");
#undef ADD_BIT
    if (!any) h2_sb_put(&b, "always-on edits only");
    h2_sb_put(&b, "; ");
    h2_sb_thousands(&b, chars);
    h2_sb_put(&b, " always-on chars");
    return h2_sb_take(&b);
}

h2_lib *h2_lib_new(const char *root, const char *domain, const h2_surface *surface)
{
    h2_lib *l = calloc(1, sizeof *l);
    if (!l) return NULL;
    l->root = strdup(root);
    l->domain = strdup(domain ? domain : "unknown");
    l->domain_dir = h2_lib_domain_dir(l->domain);
    l->dir = join2(root, l->domain_dir);
    l->s = surface;
    if (!l->root || !l->domain || !l->domain_dir || !l->dir) {
        h2_lib_free(l);
        return NULL;
    }
    return l;
}

void h2_lib_free(h2_lib *l)
{
    if (!l) return;
    free(l->root);
    free(l->domain);
    free(l->domain_dir);
    free(l->dir);
    free(l);
}

int h2_lib_exists(const h2_lib *l)
{
    char *p = join2(l->dir, "INDEX.md");
    int ok = stat(p, &(struct stat){ 0 }) == 0;
    free(p);
    return ok;
}

char *h2_lib_context_dir(const h2_lib *l)
{
    if (!h2_lib_exists(l)) return NULL;
    char *hd = join2(l->dir, "harnesses");
    DIR *d = opendir(hd);
    free(hd);
    if (!d) return NULL;
    struct dirent *e;
    char *found = NULL;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        h2_sb p = { 0 };
        h2_sb_printf(&p, "%s/harnesses/%s/EXPERIENCE.md", l->dir, e->d_name);
        char *pp = h2_sb_take(&p);
        if (stat(pp, &(struct stat){ 0 }) == 0) { found = strdup(l->dir); free(pp); break; }
        free(pp);
    }
    closedir(d);
    return found;
}

json_t *h2_lib_entries(const h2_lib *l)
{
    json_t *out = json_array();
    char *hd = join2(l->dir, "harnesses");
    DIR *d = opendir(hd);
    free(hd);
    if (!d) return out;
    size_t n = 0, cap = 0;
    char **v = NULL;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        h2_sb p = { 0 };
        h2_sb_printf(&p, "%s/harnesses/%s", l->dir, e->d_name);
        char *pp = h2_sb_take(&p);
        struct stat st;
        if (stat(pp, &st) || !S_ISDIR(st.st_mode)) { free(pp); continue; }
        free(pp);
        if (n == cap) { cap = cap ? cap * 2 : 8; v = realloc(v, cap * sizeof *v); }
        v[n++] = strdup(e->d_name);
    }
    closedir(d);
    for (size_t i = 0; i + 1 < n; i++)
        for (size_t j = i + 1; j < n; j++)
            if (strcmp(v[i], v[j]) > 0) { char *t = v[i]; v[i] = v[j]; v[j] = t; }
    for (size_t i = 0; i < n; i++) { json_array_append_new(out, json_string(v[i])); free(v[i]); }
    free(v);
    return out;
}

json_t *h2_lib_tree_of(const h2_lib *l, const char *task_id)
{
    char *slug = h2_lib_slug(task_id);
    h2_sb p = { 0 };
    h2_sb_printf(&p, "%s/harnesses/%s/harness", l->dir, slug);
    free(slug);
    char *pp = h2_sb_take(&p);
    json_t *tree = h2_read_tree(l->s, pp, NULL);
    free(pp);
    return tree ? tree : json_object();
}

static void cue_from_experience(const char *path, char **out)
{
    char *text = slurp_file(path);
    if (!text) return;
    char *line = strtok(text, "\n");
    while (line) {
        if (!strncmp(line, "- **cue**: ", 11)) {
            *out = strdup(line + 11);
            break;
        }
        line = strtok(NULL, "\n");
    }
    free(text);
}

char *h2_lib_rebuild_index(h2_lib *l)
{
    h2_sb b = { 0 };
    h2_sb_printf(&b, "# Library — %s\n\n", l->domain);
    h2_sb_put(&b,
        "Each entry is an earlier task in THIS domain whose harness was chosen, stored "
        "with its FULL component tree and why it was picked. Browse this index, then "
        "open the entries that look relevant to the matter in front of you.\n\n");
    json_t *entries = h2_lib_entries(l);
    if (!json_array_size(entries)) h2_sb_put(&b, "_(empty — this is the first task in this domain)_\n");
    size_t i;
    json_t *v;
    int first = 1;
    json_array_foreach(entries, i, v) {
        const char *name = json_string_value(v);
        if (!first) h2_sb_put(&b, "\n");
        first = 0;
        h2_sb_printf(&b, "## `harnesses/%s/`\n", name);
        char *hd2 = join2(l->dir, "harnesses");
        char *p = join2(hd2, name);
        free(hd2);
        char *hp = join2(p, "harness");
        char *ep = join2(p, "EXPERIENCE.md");
        json_t *tree = h2_read_tree(l->s, hp, NULL);
        if (!tree) tree = json_object();
        char *inv = inventory(l, tree);
        json_decref(tree);
        h2_sb_printf(&b, "- harness: `harnesses/%s/harness/` — %s\n", name, inv);
        free(inv);
        h2_sb_put(&b, "- why:     `harnesses/");
        h2_sb_put(&b, name);
        h2_sb_put(&b, "/EXPERIENCE.md`\n");
        char *cue = NULL;
        cue_from_experience(ep, &cue);
        if (cue && *cue) { h2_sb_put(&b, "- cue:     "); h2_sb_put(&b, cue); h2_sb_put(&b, "\n"); }
        free(cue);
        free(ep);
        free(hp);
        free(p);
    }
    json_decref(entries);
    char *target = join2(l->dir, "INDEX.md");
    char *idx = h2_sb_take(&b);
    int rc = write_file(target, idx) ? -1 : 0;
    free(idx);
    free(target);
    if (rc) {
        char *e = strdup("could not write INDEX.md");
        return e;
    }
    return NULL;
}

char *h2_lib_add(h2_lib *l, const char *task_id, const json_t *harness,
                 const char *why, const char *label, const char *run_id,
                 const json_t *experience)
{
    if (!h2_lib_has_experience(experience)) return NULL;
    char *err = h2_tree_verdict_problem(harness);
    if (err) return err;

    /* the experience text as it will be stored, screened for grader-verdict markers */
    char *exp_text = h2_py_dumps(experience);
    h2_sb body = { 0 };
    h2_sb_put(&body, exp_text);
    free(exp_text);
    if (why && *why) { h2_sb_put(&body, "\n"); h2_sb_put(&body, why); }
    char *body_text = h2_sb_take(&body);
    json_t *files = json_pack("{s:s}", "EXPERIENCE.md", body_text);
    free(body_text);
    err = h2_verdict_problem(files);
    json_decref(files);
    if (err) return err;

    char *slug = h2_lib_slug(task_id);
    char *pd = join2(l->dir, "harnesses");
    char *dd = join2(pd, slug);
    char *hd = join2(dd, "harness");
    remove_dir(hd);
    if (h2_mkdirs(hd)) { char *e = strdup("could not create harness directory"); free(slug); free(pd); free(dd); free(hd); return e; }
    if (h2_write_tree(l->s, harness, hd, 0)) { char *e = strdup("could not write the adopted tree"); free(slug); free(pd); free(dd); free(hd); return e; }

    const char *cue = json_string_value(json_object_get(experience, "cue"));
    const char *lesson = json_string_value(json_object_get(experience, "lesson"));
    const char *evidence = json_string_value(json_object_get(experience, "evidence"));
    const char *confidence = json_string_value(json_object_get(experience, "confidence"));
    const char *edits = json_string_value(json_object_get(experience, "edits"));

    h2_sb m = { 0 };
    h2_sb_printf(&m, "# %s\n\n", task_id);
    h2_sb_printf(&m, "- adopted: `%s`", label ? label : "");
    if (run_id && *run_id) h2_sb_printf(&m, "  (run `%s`)", run_id);
    h2_sb_put(&m, "\n- components: ");
    json_t *tree_for_inv = h2_read_tree(l->s, hd, NULL);
    char *inv = inventory(l, tree_for_inv ? tree_for_inv : json_object());
    json_decref(tree_for_inv);
    h2_sb_put(&m, inv);
    free(inv);
    h2_sb_put(&m, "\n\n");
    if (why && *why) { h2_sb_put(&m, "## Why this was chosen\n"); h2_sb_put(&m, why); h2_sb_put(&m, "\n\n"); }
    if (edits && *edits) {
        h2_sb_put(&m, "## What each edit did\n");
        char *e_stripped = h2_strip(edits);
        h2_sb_put(&m, e_stripped);
        free(e_stripped);
        h2_sb_put(&m, "\n\n");
    }
    if (lesson && *lesson) {
        h2_sb_put(&m, "## Transferable lesson\n");
        if (cue && *cue) { h2_sb_put(&m, "- **cue**: "); h2_sb_put(&m, cue); h2_sb_put(&m, "\n"); }
        h2_sb_put(&m, "- **lesson**: "); h2_sb_put(&m, lesson); h2_sb_put(&m, "\n");
        if (evidence && *evidence) { h2_sb_put(&m, "- **evidence**: "); h2_sb_put(&m, evidence); h2_sb_put(&m, "\n"); }
        if (confidence && *confidence) { h2_sb_put(&m, "- **confidence**: "); h2_sb_put(&m, confidence); h2_sb_put(&m, "\n"); }
    }
    char *ep = join2(dd, "EXPERIENCE.md");
    char *md_text = h2_sb_take(&m);
    if (write_file(ep, md_text)) { free(md_text); char *e = strdup("could not write EXPERIENCE.md"); free(slug); free(pd); free(dd); free(hd); free(ep); return e; }
    free(md_text);
    free(ep);
    free(hd);
    free(dd);
    free(pd);
    free(slug);
    return h2_lib_rebuild_index(l);
}

void h2_lib_forget(h2_lib *l, const json_t *task_ids)
{
    int removed = 0;
    size_t i;
    json_t *v;
    json_array_foreach(task_ids, i, v) {
        const char *tid = json_string_value(v);
        if (!tid) continue;
        char *slug = h2_lib_slug(tid);
        h2_sb p = { 0 };
        h2_sb_printf(&p, "%s/harnesses/%s", l->dir, slug);
        free(slug);
        char *pp = h2_sb_take(&p);
        if (remove_dir(pp) == 0) removed = 1;
        free(pp);
    }
    if (removed) (void)h2_lib_rebuild_index(l);
}

void h2_lib_retain(h2_lib *l, const json_t *task_ids)
{
    h2_sb keep = { 0 };
    size_t i;
    json_t *v;
    json_array_foreach(task_ids, i, v) {
        const char *tid = json_string_value(v);
        if (!tid) continue;
        if (i) h2_sb_put(&keep, "\n");
        char *slug = h2_lib_slug(tid);
        h2_sb_put(&keep, slug);
        free(slug);
    }
    char *hd = join2(l->dir, "harnesses");
    DIR *d = opendir(hd);
    free(hd);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            int keep_it = 0;
            json_array_foreach(task_ids, i, v) {
                const char *tid = json_string_value(v);
                if (!tid) continue;
                char *slug = h2_lib_slug(tid);
                if (!strcmp(slug, e->d_name)) keep_it = 1;
                free(slug);
                if (keep_it) break;
            }
            if (!keep_it) {
                h2_sb p = { 0 };
                h2_sb_printf(&p, "%s/harnesses/%s", l->dir, e->d_name);
                char *pp = h2_sb_take(&p);
                remove_dir(pp);
                free(pp);
            }
        }
        closedir(d);
    }
    (void)h2_lib_rebuild_index(l);
    free(keep.p);
}

/* read one directory tree into out, keys rel to `prefix` */
static void read_dir_into(json_t *out, const char *base, const char *prefix)
{
    DIR *d = opendir(base);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *p = join2(base, e->d_name);
        char *rel = join2(prefix, e->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) read_dir_into(out, p, rel);
        else {
            char *text = slurp_file(p);
            json_object_set_new(out, rel, json_string(text ? text : ""));
            free(text);
        }
        free(p);
        free(rel);
    }
    closedir(d);
}

/* the whole domain dir as rel -> text (INDEX.md, harnesses/...), or NULL when empty */
json_t *h2_lib_read_domain(const h2_lib *l)
{
    if (!h2_lib_exists(l)) return NULL;
    json_t *out = json_object();
    read_dir_into(out, l->dir, "");
    if (!json_object_size(out)) { json_decref(out); return NULL; }
    return out;
}
