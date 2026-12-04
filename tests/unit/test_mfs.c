/* test_mfs.c - the machine worker's file calls (oc_mfs) and its POSIX <-> AROS path mapping.
 *   test_mfs [DIR]   DIR: a scratch folder (POSIX path); made and removed by the test.
 * On AROS pass a POSIX form of a scratch folder, e.g. /RAM/mfs; the mapping runs as on the worker. */
#include "oc_mfs.h"
#include "t.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <dos/dosextens.h>
#include <proto/exec.h>
#endif

static oc_mfs_cfg C;
static int req;

static json_t *run(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    json_t *call = json_vpack_ex(NULL, 0, fmt, ap);
    va_end(ap);
    json_object_set_new(call, "type", json_string("fs"));
    json_object_set_new(call, "req", json_integer(++req));
    json_t *r = oc_mfs_call(&C, call);
    json_decref(call);
    return r;
}

static int is_ok(json_t *r) { return json_is_true(json_object_get(r, "ok")) && json_integer_value(json_object_get(r, "req")) == req; }
static const char *err_kind(json_t *r) { return json_string_value(json_object_get(json_object_get(r, "error"), "kind")); }

static int map_is(int aros, const char *in, const char *want)
{
    oc_mfs_cfg c = { aros, "/RAM/home", 0 };
    char out[256];
    int rc = oc_mfs_native(&c, in, out, sizeof out);
    if (!want) return rc != 0;
    if (rc || strcmp(out, want)) { printf("  map %s -> %s (want %s)\n", in, rc ? "error" : out, want); return 0; }
    return 1;
}

static int posix_is(const char *in, const char *want)
{
    char out[256];
    return !oc_mfs_posix(in, out, sizeof out) && !strcmp(out, want);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/oc_test_mfs";
#ifdef __AROS__
    C.aros = 1;
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;   /* no "insert volume" requesters */
#endif
    C.home = dir;

    /* mapping */
    CHECK(map_is(1, "/RAM/a/b.txt", "RAM:a/b.txt"), "volume path");
    CHECK(map_is(1, "/RAM", "RAM:"), "volume alone");
    CHECK(map_is(1, "/Work/x/../y/./z", "Work:y/z"), "dots resolved");
    CHECK(map_is(1, "~/notes", "RAM:home/notes"), "home");
    CHECK(map_is(1, "~", "RAM:home"), "home alone");
    CHECK(map_is(1, "/", NULL), "root has no AROS name");
    CHECK(map_is(1, "relative/x", NULL), "relative refused");
    CHECK(map_is(1, "/A:B/x", NULL), "colon in a volume refused");
    CHECK(map_is(0, "/tmp//a/./b/", "/tmp/a/b"), "host path normalized");
    CHECK(map_is(0, "/..", "/"), "no escape above the root");
    CHECK(posix_is("RAM:oc", "/RAM/oc"), "native -> posix");
    CHECK(posix_is("Work:", "/Work"), "volume -> posix");
    CHECK(posix_is("/home/x", "/home/x"), "posix kept");

    /* base64 */
    char *b;
    unsigned char *d;
    CHECK(oc_b64_encode((const unsigned char *)"hi!?", 4, &b) == 8 && !strcmp(b, "aGkhPw=="), "b64 encode");
    free(b);
    CHECK(oc_b64_decode("aGkhPw==", &d) == 4 && !memcmp(d, "hi!?", 4), "b64 decode");
    free(d);
    CHECK(oc_b64_decode("", &d) == 0, "b64 empty");
    free(d);

    /* file calls in DIR */
    char p[512], q[512], r2[512];
    json_t *r;
    r = run("{s:s,s:s}", "call", "remove", "path", dir); json_decref(r);
    snprintf(p, sizeof p, "%s/a/b/c.txt", dir);
    r = run("{s:s,s:s,s:s}", "call", "write", "path", p, "bytes", "aGVsbG8=");       /* "hello" */
    CHECK(is_ok(r) && json_is_null(json_object_get(r, "result")), "write makes parents");
    json_decref(r);
    r = run("{s:s,s:s,s:s}", "call", "append", "path", p, "bytes", "IHdvcmxk");      /* " world" */
    CHECK(is_ok(r), "append");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "read", "path", p);
    CHECK(is_ok(r) && !strcmp(json_string_value(json_object_get(json_object_get(r, "result"), "bytes")), "aGVsbG8gd29ybGQ="),
          "read whole");
    CHECK(json_integer_value(json_object_get(json_object_get(json_object_get(r, "result"), "info"), "size")) == 11, "read info size");
    json_decref(r);
    r = run("{s:s,s:s,s:{s:i,s:i}}", "call", "read", "path", p, "range", "offset", 6, "length", 100);
    CHECK(is_ok(r) && !strcmp(json_string_value(json_object_get(json_object_get(r, "result"), "bytes")), "d29ybGQ="), "read range");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "stat", "path", p);
    CHECK(is_ok(r) && !strcmp(json_string_value(json_object_get(json_object_get(r, "result"), "type")), "file")
          && json_integer_value(json_object_get(json_object_get(r, "result"), "mtimeMs")) > 0, "stat file");
    json_decref(r);
    snprintf(q, sizeof q, "%s/a", dir);
    r = run("{s:s,s:s}", "call", "list", "path", q);
    json_t *ls = json_object_get(r, "result");
    CHECK(is_ok(r) && json_array_size(ls) == 1 && !strcmp(json_string_value(json_object_get(json_array_get(ls, 0), "name")), "b")
          && !strcmp(json_string_value(json_object_get(json_array_get(ls, 0), "type")), "directory"), "list");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "read", "path", q);
    CHECK(!json_is_true(json_object_get(r, "ok")) && !strcmp(err_kind(r), "wrong_kind")
          && !strcmp(json_string_value(json_object_get(json_object_get(r, "error"), "actual")), "directory"), "read a folder");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "list", "path", p);
    CHECK(!strcmp(err_kind(r), "wrong_kind"), "list a file");
    json_decref(r);
    snprintf(r2, sizeof r2, "%s/missing", dir);
    r = run("{s:s,s:s}", "call", "stat", "path", r2);
    CHECK(!strcmp(err_kind(r), "not_found"), "stat missing");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "read", "path", r2);
    CHECK(!strcmp(err_kind(r), "not_found"), "read missing");
    json_decref(r);
    snprintf(r2, sizeof r2, "%s/m/n", dir);
    r = run("{s:s,s:s}", "call", "mkdir", "path", r2);
    CHECK(is_ok(r), "mkdir with parents");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "mkdir", "path", r2);
    CHECK(is_ok(r), "mkdir again");
    json_decref(r);
    r = run("{s:s,s:s,s:s}", "call", "move", "from", p, "to", r2);       /* into a folder: keeps the name */
    CHECK(is_ok(r), "move into a folder");
    json_decref(r);
    snprintf(q, sizeof q, "%s/m/n/c.txt", dir);
    r = run("{s:s,s:s}", "call", "stat", "path", q);
    CHECK(is_ok(r), "moved file is there");
    json_decref(r);
    snprintf(r2, sizeof r2, "%s/renamed.txt", dir);
    r = run("{s:s,s:s,s:s}", "call", "move", "from", q, "to", r2);
    CHECK(is_ok(r), "move to a new name");
    json_decref(r);
    r = run("{s:s,s:s,s:s}", "call", "move", "from", q, "to", r2);
    CHECK(!strcmp(err_kind(r), "not_found"), "move missing");
    json_decref(r);
    snprintf(q, sizeof q, "%s/nothing", dir);
    r = run("{s:s,s:s}", "call", "remove", "path", q);
    CHECK(is_ok(r), "remove missing is quiet");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "frob", "path", q);
    CHECK(!strcmp(err_kind(r), "failed"), "unknown call");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "stat", "path", "relative");
    CHECK(!strcmp(err_kind(r), "failed"), "relative path refused");
    json_decref(r);
    C.read_max = 4;
    r = run("{s:s,s:s}", "call", "read", "path", r2);
    CHECK(!strcmp(err_kind(r), "failed"), "whole read over the limit");
    json_decref(r);
    C.read_max = 0;
    r = run("{s:s,s:s}", "call", "remove", "path", dir);
    CHECK(is_ok(r), "remove a tree");
    json_decref(r);
    r = run("{s:s,s:s}", "call", "stat", "path", dir);
    CHECK(!strcmp(err_kind(r), "not_found"), "tree gone");
    json_decref(r);
    return t_done("mfs");
}
