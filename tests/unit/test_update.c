/* test_update.c - self-update: feed signature (against ocrelease.py's), versions, LHA unpack,
 * apply and rollback.
 *   test_update FIXDIR SCRATCH   FIXDIR: tests/fixtures/update; SCRATCH: an empty folder
 *                                (host: a temp dir; AROS: e.g. RAM:upd), left behind. */
#include "oc_update.h"
#include "oc_noise.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>

static char fix[512], scr[512];

static void path(char *out, size_t cap, const char *dir, const char *rel)
{
    size_t n = strlen(dir);
    snprintf(out, cap, "%s%s%s", dir, (n && (dir[n - 1] == ':' || dir[n - 1] == '/')) ? "" : "/", rel);
}

static char *rd(const char *dir, const char *rel)
{
    char p[1024];
    path(p, sizeof p, dir, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    static char b[4][256];
    static int k;
    char *o = b[k++ & 3];
    size_t n = fread(o, 1, 255, f);
    o[n] = 0;
    fclose(f);
    return o;
}

static void wr(const char *dir, const char *rel, const char *text)
{
    char p[1024];
    path(p, sizeof p, dir, rel);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static int is(const char *dir, const char *rel, const char *want)
{
    const char *got = rd(dir, rel);
    return want ? (got && !strcmp(got, want)) : got == NULL;
}

static void versions(void)
{
    CHECK(oc_version_cmp("0.9.0", "0.8.0") > 0, "0.9.0 > 0.8.0");
    CHECK(oc_version_cmp("0.10.0", "0.9.9") > 0, "0.10.0 > 0.9.9");
    CHECK(oc_version_cmp("1.0", "1.0.0") == 0, "1.0 == 1.0.0");
    CHECK(oc_version_cmp("1.0.0-beta", "1.0.0") < 0, "beta < release");
    CHECK(oc_version_cmp("1.0.0", "1.0.1") < 0, "1.0.0 < 1.0.1");
    CHECK(oc_update_host_check("2.4.0", "2.5.0", "2.4.4") == 0, "2.4.4 in [2.4.0, 2.5.0)");
    CHECK(oc_update_host_check("2.4.0", "2.5.0", "v2.4.0") == 0, "v2.4.0 in range (v skipped)");
    CHECK(oc_update_host_check("2.4.0", "2.5.0", "2.3.9") < 0, "2.3.9 too old");
    CHECK(oc_update_host_check("2.4.0", "2.5.0", "2.5.0") > 0, "2.5.0 too new (max excluded)");
    CHECK(oc_update_host_check("", "", "9.9") == 0 && oc_update_host_check("2.4.0", "2.5.0", "") == 0
          && oc_update_host_check("2.4.0", "2.5.0", NULL) == 0, "no bounds or unknown server: ok");
}

static void feed(const uint8_t pub[32])
{
    char p[1024], err[256] = "";
    path(p, sizeof p, fix, "feed-dev.json");
    FILE *f = fopen(p, "rb");
    CHECK(f != NULL, "open %s", p);
    if (!f) return;
    char b[8192];
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    oc_update u;
    CHECK(oc_update_parse(b, n, &u, err, sizeof err) == 0, "parse: %s", err);
    CHECK(!strcmp(u.version, "0.9.0") && !strcmp(u.target, "aros-x86_64") && !strcmp(u.channel, "dev"), "fields");
    CHECK(strstr(u.notes, "Second line.") != NULL, "notes");
    CHECK(oc_update_verify(&u, pub), "ocrelease.py's signature verifies");
    u.version[0] = '9';
    CHECK(!oc_update_verify(&u, pub), "changed version fails");
    u.version[0] = '0';
    free(u.notes); u.notes = strdup("other notes");
    CHECK(!oc_update_verify(&u, pub), "changed notes fail");
    oc_update_clear(&u);
    CHECK(oc_update_parse("{\"version\":1}", 13, &u, err, sizeof err) == -1, "bad feed refused");

    /* C signs, C verifies */
    oc_ident id;
    uint8_t seed[32];
    memset(seed, 7, 32);
    oc_ident_from_seed(&id, seed);
    oc_update v = { .size = 5 };
    strcpy(v.channel, "beta"); strcpy(v.target, "x"); strcpy(v.version, "1.2.3");
    strcpy(v.url, "http://h/a.lha"); memset(v.sha512, 'a', 128); v.notes = strdup("");
    char m[2048];
    size_t mn = oc_update_message(&v, m, sizeof m);
    CHECK(mn > 0 && mn < sizeof m && !strncmp(m, "opencode-aros-update/1\nchannel=beta\n", 36), "message");
    oc_ident_sign(&id, (uint8_t *)m, mn, v.sig);
    CHECK(oc_update_verify(&v, id.pub), "own signature");
    CHECK(!oc_update_verify(&v, pub), "other key fails");
    strcpy(v.url, "http://h/a\nb");
    CHECK(oc_update_message(&v, m, sizeof m) == 0, "newline refused");
    oc_update_clear(&v);
}

static void unpack_apply(void)
{
    char a[1024], inst[1024], err[256] = "", ver[64];
    path(a, sizeof a, fix, "app-v2.lha");
    path(inst, sizeof inst, scr, "inst");
    char hex[129];
    CHECK(oc_sha512_file(a, hex) == 0 && strlen(hex) == 128, "sha512");

    CHECK(oc_lha_unpack(a, "Other", scr, err, sizeof err) == -1 && strstr(err, "outside"), "root mismatch: %s", err);

    /* installed v1: OpenCode, ocworker, a catalog; a user file that is not in the update */
    char upd[1024];
    path(upd, sizeof upd, inst, "Update");
    {
        char p[1024];
        snprintf(p, sizeof p, "%s", inst);
        oc_lha_unpack(a, "OpenCode", p, err, sizeof err);   /* makes inst/ with the v2 files ... */
    }
    wr(inst, "OpenCode", "binary v1\n");         /* ... then turn it back into v1 */
    wr(inst, "ocworker", "worker v1\n");
    wr(inst, "Catalogs/deutsch/OpenCode.catalog", "catalog v1\n");
    {
        char p[1024];
        path(p, sizeof p, inst, "README.new");
        remove(p);
        path(p, sizeof p, inst, ".files");
        remove(p);
    }
    wr(inst, "user.prefs", "mine\n");

    CHECK(!oc_update_ready(inst, ver, sizeof ver), "nothing ready yet");
    CHECK(oc_update_apply(inst, err, sizeof err) == -1, "apply without update fails");
    CHECK(oc_lha_unpack(a, "OpenCode", upd, err, sizeof err) == 0, "unpack: %s", err);
    CHECK(is(upd, "Catalogs/deutsch/OpenCode.catalog", "catalog v2\n"), "nested file unpacked");
    CHECK(is(upd, ".files", "OpenCode\nREADME.new\nocworker\nCatalogs/deutsch/OpenCode.catalog\n"), ".files: %s", rd(upd, ".files"));
    wr(upd, ".ready", "0.9.0");
    CHECK(oc_update_ready(inst, ver, sizeof ver) && !strcmp(ver, "0.9.0"), "ready 0.9.0");

    CHECK(oc_update_apply(inst, err, sizeof err) == 0, "apply: %s", err);
    CHECK(is(inst, "OpenCode", "binary v2\n") && is(inst, "ocworker", "worker v2\n"), "v2 in place");
    CHECK(is(inst, "Catalogs/deutsch/OpenCode.catalog", "catalog v2\n"), "v2 catalog");
    CHECK(is(inst, "README.new", "new in v2\n"), "new file");
    CHECK(is(inst, "user.prefs", "mine\n"), "user file kept");
    CHECK(is(inst, "Previous/OpenCode", "binary v1\n"), "v1 kept in Previous");
    CHECK(is(inst, "Update/.ready", NULL), "Update gone");
    CHECK(!oc_update_ready(inst, ver, sizeof ver), "nothing ready after apply");

    CHECK(oc_update_rollback(inst, err, sizeof err) == 0, "rollback: %s", err);
    CHECK(is(inst, "OpenCode", "binary v1\n") && is(inst, "ocworker", "worker v1\n"), "v1 back");
    CHECK(is(inst, "Catalogs/deutsch/OpenCode.catalog", "catalog v1\n"), "v1 catalog back");
    CHECK(is(inst, "README.new", NULL), "file the update added is gone");
    CHECK(is(inst, "user.prefs", "mine\n"), "user file still kept");
    CHECK(oc_update_rollback(inst, err, sizeof err) == -1, "second rollback refused");

    /* an interrupted apply carries on: half the files moved, .applying left behind */
    CHECK(oc_lha_unpack(a, "OpenCode", upd, err, sizeof err) == 0, "unpack again: %s", err);
    wr(upd, ".ready", "0.9.0");
    CHECK(oc_update_apply(inst, err, sizeof err) == 0, "apply again: %s", err);
    CHECK(is(inst, "OpenCode", "binary v2\n"), "v2 again");
    CHECK(oc_lha_unpack(a, "OpenCode", upd, err, sizeof err) == 0, "unpack 3: %s", err);
    wr(upd, ".ready", "0.9.1");
    wr(inst, "OpenCode", "binary v2 local\n");
    wr(upd, ".applying", "0.9.1");               /* as if a run stopped after moving one file */
    {
        char p[1024], q[1024];
        path(p, sizeof p, upd, "OpenCode");
        path(q, sizeof q, inst, "OpenCode");
        remove(q);
        rename(p, q);
    }
    CHECK(oc_update_apply(inst, err, sizeof err) == 0, "resumed apply: %s", err);
    CHECK(is(inst, "ocworker", "worker v2\n") && is(inst, "Update/.applying", NULL), "resumed apply finished");
}

/* the bytes of tests/tools/mk_lh5_fixture.py's file NAME into a malloc'd buffer; its length in *n */
static unsigned char *lh5_gen(const char *name, size_t *n)
{
    static const char *const words[] = { "aros ", "open ", "code ", "update ", "feed ", "signed ", "the ", "a ",
                                         "of ", "\n", "library ", "task ", "port ", "window ", "zune ", "curl " };
    unsigned char *o = malloc(300000 + 16);
    unsigned long x = 1;
    size_t k = 0;
    if (!o) return NULL;
#define LCG(x) ((x) = ((x) * 1103515245UL + 12345UL) & 0x7fffffffUL)
    if (!strcmp(name, "words")) {
        while (k < 300000) { LCG(x); const char *w = words[(x >> 16) & 15]; size_t l = strlen(w); memcpy(o + k, w, l); k += l; }
        k = 300000;
    } else if (!strcmp(name, "same")) { memset(o, 'a', 100000); k = 100000; }
    else if (!strcmp(name, "noise")) {
        for (; k < 5000; k++) { LCG(x); o[k] = (unsigned char)((x >> 16) & 0xff); }
        for (int c = 0; c < 3; c++, k += 5000) {
            memcpy(o + k, o, 5000);
            for (size_t i = (size_t)c; i < 5000; i += 97) o[k + i] ^= 0x55;
        }
    } else if (!strcmp(name, "tiny")) { memcpy(o, "hello\n", 6); k = 6; }
#undef LCG
    *n = k;
    return o;
}

static void lh5(void)
{
    char a[1024], out[1024], err[256] = "";
    path(a, sizeof a, fix, "lh5.lha");
    path(out, sizeof out, scr, "lh5");
    CHECK(oc_lha_unpack(a, "Pkg", out, err, sizeof err) == 0, "lh5 unpack: %s", err);
    static const char *const names[] = { "words", "same", "noise", "tiny", "empty" };
    for (int i = 0; i < 5; i++) {
        size_t n = 0, got = 0;
        unsigned char *want = lh5_gen(names[i], &n), *buf = malloc(n + 1);
        char p[1024];
        path(p, sizeof p, out, names[i]);
        FILE *f = fopen(p, "rb");
        if (f && buf) { got = fread(buf, 1, n + 1, f); fclose(f); }
        CHECK(f && want && buf && got == n && !memcmp(buf, want, n), "lh5 %s: %lu of %lu bytes, same %d", names[i],
              (unsigned long)got, (unsigned long)n, f && want && buf && got == n && !memcmp(buf, want, n));
        free(want); free(buf);
    }
    /* a changed byte inside the compressed "words" data: a decode error or a CRC error, not a crash */
    FILE *f = fopen(a, "rb");
    unsigned char *arc = malloc(65536);
    size_t n = f && arc ? fread(arc, 1, 65536, f) : 0;
    if (f) fclose(f);
    char bad[1024];
    path(bad, sizeof bad, scr, "lh5-bad.lha");
    int flips = 0, refused = 0;
    for (size_t at = n - 40000; n > 50000 && at < n - 100; at += 4999) {
        arc[at] ^= 0x5a;
        FILE *o = fopen(bad, "wb");
        if (o) { fwrite(arc, 1, n, o); fclose(o); }
        arc[at] ^= 0x5a;
        char e[256] = "", d[1024];
        path(d, sizeof d, scr, "lh5bad");
        flips++;
        if (oc_lha_unpack(bad, "Pkg", d, e, sizeof e) == -1 && (strstr(e, "CRC") || strstr(e, "bad compressed"))) refused++;
    }
    CHECK(flips >= 5 && refused == flips, "changed compressed data refused %d of %d", refused, flips);
    free(arc);
}

int main(int argc, char **argv)
{
    if (argc < 3) { printf("usage: test_update FIXDIR SCRATCH\n"); return 2; }
    snprintf(fix, sizeof fix, "%s", argv[1]);
    snprintf(scr, sizeof scr, "%s", argv[2]);
    /* the fixture key: tests/fixtures/update/test-release.key, seed 01 01 ... (test only) */
    oc_ident id;
    uint8_t seed[32];
    memset(seed, 1, 32);
    oc_ident_from_seed(&id, seed);
    versions();
    feed(id.pub);
    unpack_apply();
    lh5();
    return t_done("update");
}
