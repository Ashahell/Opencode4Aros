/* test_h2_guard.c - the install guard (h2/h2_guard.c): collisions, created files, the fence,
 * the cleanup command, which is also run in a scratch directory to prove it removes exactly
 * what it should. */
#include "h2_guard.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int has(const json_t *a, const char *s)
{
    size_t i;
    json_t *v;
    json_array_foreach(a, i, v) if (!strcmp(json_string_value(v), s)) return 1;
    return 0;
}

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
}

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

int main(int argc, char **argv)
{
    /* paths */
    CHECK(h2_rel_safe("AGENTS.md"), "a plain name is safe");
    CHECK(h2_rel_safe(".opencode/skills/a/SKILL.md"), "a dot-directory is safe");
    CHECK(!h2_rel_safe("/etc/passwd"), "an absolute path is refused");
    CHECK(!h2_rel_safe("../AGENTS.md"), "a parent step is refused");
    CHECK(!h2_rel_safe("scripts/../../x"), "a parent step inside is refused");
    CHECK(!h2_rel_safe("a//b"), "an empty segment is refused");
    CHECK(!h2_rel_safe("./a"), "a dot segment is refused");
    CHECK(!h2_rel_safe(""), "an empty path is refused");
    CHECK(!h2_rel_safe("a/"), "a trailing slash is refused");

    /* collisions: AGENTS.md differs, scripts/x.py is identical, the skill is new */
    json_t *files = json_pack("{s:s,s:s,s:s}", "AGENTS.md", "harness", "scripts/x.py", "same",
                              ".opencode/skills/a/SKILL.md", "skill");
    json_t *existing = json_pack("{s:s,s:s}", "AGENTS.md", "the repo's own", "scripts/x.py", "same");
    json_t *c = h2_collisions(files, existing);
    CHECK(json_array_size(c) == 1 && has(c, "AGENTS.md"), "only a changed existing file collides (%zu)", json_array_size(c));
    json_decref(c);
    json_t *cr = h2_created(files, existing);
    CHECK(json_array_size(cr) == 1 && has(cr, ".opencode/skills/a/SKILL.md"),
          "created lists only the new file, never an existing identical one (%zu)", json_array_size(cr));
    json_decref(cr);
    json_t *bad = json_pack("{s:s}", "../escape", "x");
    c = h2_collisions(bad, existing);
    CHECK(json_array_size(c) == 1 && has(c, "../escape"), "an unsafe path counts as a collision");
    json_decref(c);
    json_decref(bad);
    json_t *none = json_object();
    c = h2_collisions(files, none);
    CHECK(json_array_size(c) == 0, "an empty workspace has no collisions");
    json_decref(c);
    cr = h2_created(files, none);
    CHECK(json_array_size(cr) == 3, "an empty workspace: every file is created");
    json_decref(cr);

    /* the fence */
    char *fc = h2_fence_config("/tmp/ws one");
    json_t *fj = fc ? json_loads(fc, 0, NULL) : NULL;
    json_t *ed = json_object_get(json_object_get(fj, "permission"), "external_directory");
    CHECK(fj && !strcmp(json_string_value(json_object_get(ed, "*")) ? json_string_value(json_object_get(ed, "*")) : "", "deny"),
          "the fence denies every other directory");
    CHECK(ed && !strcmp(json_string_value(json_object_get(ed, "/tmp/ws one/**")) ? json_string_value(json_object_get(ed, "/tmp/ws one/**")) : "", "allow"),
          "the fence allows the workspace");
    json_decref(fj);
    free(fc);

    /* cleanup, for real in a scratch dir: a pre-existing file and dir survive */
    char tmpl[] = "/tmp/h2guardXXXXXX";
    char *d = mkdtemp(tmpl);
    CHECK(d != NULL, "scratch dir");
    if (d) {
        char p[512];
        snprintf(p, sizeof p, "%s/scripts", d); mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/scripts/keep.py", d); put(p, "theirs");
        snprintf(p, sizeof p, "%s/.opencode", d); mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/.opencode/skills", d); mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/.opencode/skills/a", d); mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/.opencode/skills/a/SKILL.md", d); put(p, "skill");
        snprintf(p, sizeof p, "%s/scripts/new it's.py", d); put(p, "ours");
        snprintf(p, sizeof p, "%s/AGENTS.md", d); put(p, "ours");
        json_t *made = json_pack("[s,s,s]", ".opencode/skills/a/SKILL.md", "scripts/new it's.py", "AGENTS.md");
        char *cmd = h2_cleanup_command(made);
        char sh[2048];
        snprintf(sh, sizeof sh, "cd '%s' && { %s; }", d, cmd ? cmd : "false");
        int rc = system(sh);
        CHECK(rc == 0, "the cleanup command succeeds (%d): %s", rc, cmd ? cmd : "(null)");
        snprintf(p, sizeof p, "%s/AGENTS.md", d);
        CHECK(!exists(p), "a created file is removed");
        snprintf(p, sizeof p, "%s/scripts/new it's.py", d);
        CHECK(!exists(p), "a created file with a quote in its name is removed");
        snprintf(p, sizeof p, "%s/.opencode", d);
        CHECK(!exists(p), "directories left empty are removed");
        snprintf(p, sizeof p, "%s/scripts/keep.py", d);
        CHECK(exists(p), "a file the install did not create survives");
        free(cmd);
        json_decref(made);
        json_t *empty = json_array();
        cmd = h2_cleanup_command(empty);
        CHECK(cmd && !strcmp(cmd, "true"), "nothing created: the command is true");
        free(cmd);
        json_decref(empty);
        snprintf(sh, sizeof sh, "rm -rf '%s'", d);
        if (system(sh)) {}
    }
    json_decref(files);
    json_decref(existing);
    json_decref(none);
    (void)argc; (void)argv;
    return t_done("h2_guard");
}
