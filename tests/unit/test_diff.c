/* test_diff.c - app/oc_diff: unified patches as rows, side-by-side pairing, plain text. */
#include "oc_diff.h"
#include "t.h"
#include <string.h>

static int is(const oc_diff_line *l, char kind, int o, int n, const char *text)
{
    return l->kind == kind && l->old_no == o && l->new_no == n && l->len == (int)strlen(text) && !strncmp(l->text, text, l->len);
}

int main(void)
{
    /* the shape the server sends (jsdiff createPatch) */
    const char *p =
        "Index: src/a.c\n"
        "===================================================================\n"
        "--- src/a.c\t\n"
        "+++ src/a.c\t\n"
        "@@ -1,4 +1,5 @@\n"
        " #include <stdio.h>\n"
        "-int main()\n"
        "-{\n"
        "+int main(void)\n"
        "+{\n"
        "+    puts(\"hi\");\n"
        " }\n"
        "@@ -10,2 +11,1 @@\n"
        " x\n"
        "-y\n"
        "\\ No newline at end of file\n";
    oc_diff *d = oc_diff_parse(p);
    CHECK(d != NULL && !d->plain, "parsed");
    CHECK(d->n == 12, "rows: 2 hunks, 9 changes and context, a note (%d)", d->n);
    CHECK(d->adds == 3 && d->dels == 3, "+%d -%d", d->adds, d->dels);
    CHECK(is(&d->lines[0], '@', 0, 0, "@@ -1,4 +1,5 @@"), "hunk header kept");
    CHECK(is(&d->lines[1], ' ', 1, 1, "#include <stdio.h>"), "context numbered on both sides");
    CHECK(is(&d->lines[2], '-', 2, 0, "int main()") && is(&d->lines[3], '-', 3, 0, "{"), "deletions: old numbers");
    CHECK(is(&d->lines[4], '+', 0, 2, "int main(void)") && is(&d->lines[6], '+', 0, 4, "    puts(\"hi\");"), "additions: new numbers");
    CHECK(is(&d->lines[7], ' ', 4, 5, "}"), "context after the change");
    CHECK(is(&d->lines[8], '@', 0, 0, "@@ -10,2 +11,1 @@") && is(&d->lines[9], ' ', 10, 11, "x"), "second hunk restarts numbers");
    CHECK(is(&d->lines[10], '-', 11, 0, "y") && d->lines[11].kind == '\\', "deletion then note");
    /* side by side: 2 deletions beside 3 additions take 3 rows */
    CHECK(d->np == 10, "pairs (%d)", d->np);
    CHECK(d->pairs[0].left == 0 && d->pairs[0].right == 0, "hunk spans both");
    CHECK(d->pairs[2].left == 2 && d->pairs[2].right == 4, "first changed row");
    CHECK(d->pairs[3].left == 3 && d->pairs[3].right == 5, "second changed row");
    CHECK(d->pairs[4].left == -1 && d->pairs[4].right == 6, "extra addition has an empty left cell");
    CHECK(d->pairs[5].left == 7 && d->pairs[5].right == 7, "context on both sides");
    CHECK(d->pairs[8].left == 10 && d->pairs[8].right == -1, "lone deletion has an empty right cell");
    oc_diff_free(d);

    /* git style, two files, CRLF, a header-only file */
    d = oc_diff_parse("diff --git a/x b/x\nindex 1..2 100644\n--- a/x\n+++ b/x\n@@ -1 +1 @@\n-a\r\n+b\r\n"
                      "diff --git a/y b/y\n--- a/y\n+++ b/y\n@@ -0,0 +1 @@\n+new\n");
    CHECK(d && d->n == 5 && d->adds == 2 && d->dels == 1, "two files (%d rows)", d ? d->n : -1);
    CHECK(d && is(&d->lines[1], '-', 1, 0, "a") && is(&d->lines[2], '+', 0, 1, "b"), "CR dropped; single-line hunk");
    CHECK(d && is(&d->lines[4], '+', 0, 1, "new"), "second file's header skipped");
    oc_diff_free(d);

    d = oc_diff_parse("");
    CHECK(d && d->n == 0 && d->np == 0, "empty patch");
    oc_diff_free(d);
    d = oc_diff_parse(NULL);
    CHECK(d && d->n == 0, "NULL patch");
    oc_diff_free(d);

    d = oc_diff_text("one\ntwo\n\nfour", 13);
    CHECK(d && d->n == 4 && is(&d->lines[0], ' ', 1, 1, "one") && is(&d->lines[2], ' ', 3, 3, "") &&
          is(&d->lines[3], ' ', 4, 4, "four") && d->np == 4 && d->plain, "plain text rows");
    oc_diff_free(d);
    d = oc_diff_text("a\n", 2);
    CHECK(d && d->n == 1, "final newline adds no row");
    oc_diff_free(d);
    return t_done("diff");
}
