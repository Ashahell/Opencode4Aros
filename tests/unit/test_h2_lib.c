/* test_h2_lib.c - the improvement-harness library (h2/h2_lib.c) against golden
 * snapshots (tests/fixtures-h2/h2_lib_golden.json). Each op is applied to a fresh
 * library and the entries, INDEX.md and stored trees compared afterwards. */
#include "h2_lib.h"
#include "h2_util.h"
#include "t.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

static char scratch[128];

static char *slurp(const char *path)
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

static void rm_tree(const char *path)
{
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[512];
        snprintf(p, sizeof p, "%s/%s", path, e->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) rm_tree(p);
        else unlink(p);
    }
    closedir(d);
    rmdir(path);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures-h2/h2_lib_golden.json";
    json_error_t je;
    json_t *g = json_load_file(path, 0, &je);
    CHECK(g != NULL, "golden file %s: %s", path, g ? "" : je.text);
    if (!g) return t_done("h2_lib");

    const char *domain = json_string_value(json_object_get(g, "domain"));
    const json_t *ops = json_object_get(g, "ops");
    const json_t *expect = json_object_get(g, "expect");
    CHECK(json_is_array(ops) && json_is_array(expect) && json_array_size(ops) == json_array_size(expect),
          "ops and expect arrays must match");

    /* AROS has no mkdtemp */
#ifdef __AROS__
    snprintf(scratch, sizeof scratch, "T:h2_lib_test.%ld", (long)time(NULL));
#else
    snprintf(scratch, sizeof scratch, "/tmp/h2_lib_test.%ld", (long)getpid());
#endif
    CHECK(!mkdir(scratch, 0700), "scratch folder %s: %s", scratch, strerror(errno));
    if (t_fails) { json_decref(g); return t_done("h2_lib"); }

    h2_lib *l = h2_lib_new(scratch, domain, &h2_opencode_surface);
    CHECK(l != NULL, "library allocated");
    if (!l) { json_decref(g); return t_done("h2_lib"); }
    char *ddir = h2_lib_domain_dir(domain);
    h2_sb root = { 0 };
    h2_sb_printf(&root, "%s/%s", scratch, ddir);
    free(ddir);

    size_t i;
    json_t *op, *e;
    json_array_foreach(ops, i, op) {
        const char *optype = json_string_value(json_object_get(op, "op"));
        char what[48];
        snprintf(what, sizeof what, "op %zu", i);
        if (!strcmp(optype, "add")) {
            const char *tid = json_string_value(json_object_get(op, "task_id"));
            const char *why = json_string_value(json_object_get(op, "why"));
            const char *label = json_string_value(json_object_get(op, "label"));
            const char *run_id = json_string_value(json_object_get(op, "run_id"));
            const json_t *tree = json_object_get(op, "tree");
            const json_t *experience = json_object_get(op, "experience");
            char *lerr = h2_lib_add(l, tid, tree, why, label, run_id, experience);
            CHECK(!lerr, "%s add %s: %s", what, tid ? tid : "(null)", lerr ? lerr : "");
            free(lerr);
        } else if (!strcmp(optype, "forget")) {
            h2_lib_forget(l, json_object_get(op, "task_ids"));
        } else if (!strcmp(optype, "retain")) {
            h2_lib_retain(l, json_object_get(op, "task_ids"));
        } else {
            CHECK(0, "%s unknown op %s", what, optype ? optype : "(null)");
        }

        e = json_array_get(expect, i);
        /* entries */
        {
            json_t *got = h2_lib_entries(l);
            const json_t *want = json_object_get(e, "entries");
            CHECK(json_equal(got, want), "%s entries", what);
            json_decref(got);
        }
        /* INDEX.md */
        {
            h2_sb p = { 0 };
            h2_sb_printf(&p, "%s/INDEX.md", root.p);
            char *pp = h2_sb_take(&p);
            char *got = slurp(pp);
            free(pp);
            const char *want = json_string_value(json_object_get(e, "index"));
            CHECK(got && want && !strcmp(got, want), "%s INDEX.md", what);
            free(got);
        }
        /* per-task experience and stored tree */
        const json_t *exp_task = json_object_get(e, "experience");
        if (exp_task && !json_is_null(exp_task)) {
            const char *tid = json_string_value(json_object_get(exp_task, "task_id"));
            const char *want_md = json_string_value(json_object_get(exp_task, "md"));
            char *slug = h2_lib_slug(tid);
            h2_sb p = { 0 };
            h2_sb_printf(&p, "%s/harnesses/%s/EXPERIENCE.md", root.p, slug);
            char *pp = h2_sb_take(&p);
            char *got = slurp(pp);
            free(pp);
            free(slug);
            if (want_md) CHECK(got && !strcmp(got, want_md), "%s EXPERIENCE.md for %s", what, tid ? tid : "(null)");
            else CHECK(!got, "%s EXPERIENCE.md must not exist for %s", what, tid ? tid : "(null)");
            free(got);
            const json_t *want_files = json_object_get(exp_task, "files");
            if (want_files) {
                json_t *got_tree = h2_lib_tree_of(l, tid ? tid : "");
                CHECK(json_equal(got_tree, want_files), "%s stored tree for %s", what, tid ? tid : "(null)");
                json_decref(got_tree);
            }
        }
        /* context_dir: present iff any entry exists */
        {
            char *cd = h2_lib_context_dir(l);
            json_t *eentries = json_object_get(e, "entries");
            int have = eentries ? (int)json_array_size(eentries) : -1;
            if ((cd != NULL) != (have > 0)) fprintf(stderr, "context_dir GOT=%s want present=%d\n", cd ? cd : "(null)", have > 0);
            CHECK((cd != NULL) == (have > 0), "%s context_dir", what);
            free(cd);
        }
    }

    h2_lib_free(l);
    free(root.p);
    rm_tree(scratch);
    json_decref(g);
    return t_done("h2_lib");
}
