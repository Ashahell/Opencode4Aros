/* test_mproc.c - processes for the machine worker (oc_mproc).
 *   test_mproc DIR [-v]   DIR: an existing folder, as a POSIX path (on AROS e.g. /RAM); -v prints each step. */
#include "oc_mproc.h"
#include "t.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef __AROS__
#include <signal.h>
#include <sys/resource.h>
#endif
#ifdef __AROS__
#include <dos/dosextens.h>
#include <proto/exec.h>
#endif

#ifdef __AROS__
#define SHELL "AmigaShell"
#else
#define SHELL "sh"
#endif

static oc_mfs_cfg C;
static int verbose;
#define STEP(s) do { if (verbose) printf("step: %s\n", s); } while (0)

/* polls until it is done (or `secs` pass); the whole output and stream of byte 0 */
static int wait_done(oc_mproc *p, int secs)
{
    time_t end = time(NULL) + secs;
    while (oc_mproc_running(p) && time(NULL) < end) {
        oc_mproc_poll(p);
        if (!oc_mproc_running(p)) break;
        struct timespec ts = { 0, 50 * 1000000 };
        nanosleep(&ts, NULL);
    }
    return !oc_mproc_running(p);
}

static void text_of(oc_mproc *p, const char *want_stream, char *buf, size_t n)
{
    size_t off = 0, w = 0;
    const char *st;
    const unsigned char *d;
    size_t k;
    buf[0] = 0;
    while ((k = oc_mproc_output(p, off, 1 << 20, &st, &d)) > 0) {
        if (!want_stream || !strcmp(st, want_stream))
            for (size_t i = 0; i < k && w + 1 < n; i++) buf[w++] = (char)d[i];
        off += k;
    }
    buf[w] = 0;
}

static const char *outfile;   /* the next run's output file */
static char start_err[300];

static oc_mproc *run(const char *line, const char *dir, json_t *env, int want_stdin)
{
    char err[300] = "";
    json_t *argv = json_pack("[s,s,s]", SHELL, "-c", line);
    oc_mproc *p = oc_mproc_start(&C, SHELL, argv, dir, env, want_stdin, outfile, err, sizeof err);
    snprintf(start_err, sizeof start_err, "%s", err);
    if (!p && !outfile) printf("  start failed: %s\n", err);
    json_decref(argv);
    return p;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    verbose = argc > 2 && !strcmp(argv[2], "-v");
    setvbuf(stdout, NULL, _IONBF, 0);
    char buf[4096], line[1024];
#ifdef __AROS__
    C.aros = 1;
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;   /* no "insert volume" requesters */
#endif
    C.home = dir;

    /* command lines (AROS quoting) */
    json_t *a = json_pack("[s,s,s]", SHELL, "-c", "echo hi");
    CHECK(!oc_mproc_cmdline(SHELL, a, line, sizeof line) && !strcmp(line, "echo hi"), "shell -c line as is");
    json_decref(a);
    a = json_pack("[s,s,s]", "Copy", "RAM:a b", "say \"x\"*");
    CHECK(!oc_mproc_cmdline(SHELL, a, line, sizeof line) && !strcmp(line, "Copy \"RAM:a b\" \"say *\"x*\"**\""), "argv quoted (%s)", line);
    json_decref(a);

    STEP("output");
    /* output, exit code, env, folder */
    json_t *env = json_pack("{s:s}", "OCTESTVAR", "fromenv");
#ifdef __AROS__
    oc_mproc *p = run("echo out", dir, env, 0);
#else
    oc_mproc *p = run("echo out; echo err >&2; exit 3", dir, env, 0);
#endif
    CHECK(p && oc_mproc_pid(p) > 0, "started");
    if (p) {
        CHECK(wait_done(p, 20), "ran to the end");
        text_of(p, NULL, buf, sizeof buf);
#ifdef __AROS__
        CHECK(!strcmp(buf, "out\n"), "output (%s)", buf);
        CHECK(oc_mproc_code(p, NULL) == 0, "code 0 (%d)", oc_mproc_code(p, NULL));
#else
        CHECK(strstr(buf, "out\n") && strstr(buf, "err\n"), "output (%s)", buf);
        text_of(p, "stderr", buf, sizeof buf);
        CHECK(!strcmp(buf, "err\n"), "stderr kept apart (%s)", buf);
        CHECK(oc_mproc_code(p, NULL) == 3, "code 3 (%d)", oc_mproc_code(p, NULL));
#endif
        const char *st;
        const unsigned char *d;
        CHECK(oc_mproc_output(p, 1, 2, &st, &d) == 2 && !memcmp(d, "ut", 2), "replay from an offset");
        CHECK(oc_mproc_output(p, oc_mproc_bytes(p), 10, &st, &d) == 0, "nothing past the end");
        oc_mproc_free(p);
    }
    STEP("environment");
    p = run("echo $OCTESTVAR", dir, env, 0);
    if (p) {
        wait_done(p, 20);
        text_of(p, NULL, buf, sizeof buf);
        CHECK(!strcmp(buf, "fromenv\n"), "environment (%s)", buf);
        oc_mproc_free(p);
    }
    STEP("folder");
#ifdef __AROS__
    p = run("cd", dir, NULL, 0);
#else
    p = run("pwd", dir, NULL, 0);
#endif
    if (p) {
        char nat[512];
        wait_done(p, 20);
        text_of(p, NULL, buf, sizeof buf);
        oc_mfs_native(&C, dir, nat, sizeof nat);
        /* AROS prints the volume name ("RAM Disk:mw" for RAM:mw): compare what follows the colon */
        const char *bc = strchr(buf, ':'), *nc = strchr(nat, ':');
        CHECK(bc && nc ? !strncasecmp(bc, nc, strlen(nc)) : !strncmp(buf, nat, strlen(nat)), "working folder (%s vs %s)", buf, nat);
        oc_mproc_free(p);
    }
    STEP("failing");
    /* a failing command */
#ifdef __AROS__
    p = run("Quit 10", dir, NULL, 0);
#else
    p = run("exit 10", dir, NULL, 0);
#endif
    if (p) {
        wait_done(p, 20);
        CHECK(oc_mproc_code(p, NULL) == 10, "failure code 10 (%d)", oc_mproc_code(p, NULL));
        oc_mproc_free(p);
    }
    STEP("kill");
    /* kill */
#ifdef __AROS__
    p = run("Wait 30", dir, NULL, 0);
#else
    p = run("sleep 30", dir, NULL, 0);
#endif
    if (p) {
        time_t t0 = time(NULL);
        oc_mproc_poll(p);
        struct timespec ts = { 0, 300 * 1000000 };
        nanosleep(&ts, NULL);
        CHECK(oc_mproc_kill(p, "SIGTERM") == 0, "kill sent");
        CHECK(wait_done(p, 15) && time(NULL) - t0 < 15, "killed before its end");
        const char *sig = NULL;
        int code = oc_mproc_code(p, &sig);
#ifdef __AROS__
        CHECK(code != 0, "a break code (%d)", code);
#else
        CHECK(code == -1 && sig && !strcmp(sig, "SIGTERM"), "signal SIGTERM (%d %s)", code, sig ? sig : "-");
#endif
        oc_mproc_free(p);
    }
#ifndef __AROS__
    /* stdin */
    p = run("cat", dir, NULL, 1);
    if (p) {
        CHECK(oc_mproc_stdin(p, (const unsigned char *)"abc", 3) == 0, "stdin written");
        CHECK(oc_mproc_stdin_close(p) == 0, "stdin closed");
        wait_done(p, 10);
        text_of(p, NULL, buf, sizeof buf);
        CHECK(!strcmp(buf, "abc") && oc_mproc_code(p, NULL) == 0, "cat echoed stdin (%s)", buf);
        oc_mproc_free(p);
    }
#endif
    STEP("output file");
    /* output to a file the home names: new parents, both streams, counted and not kept */
    char out[600], nat[600];
    FILE *f;
    snprintf(out, sizeof out, "%s/ocmproc dir %ld/a b.out", dir, (long)time(NULL));
    oc_mfs_native(&C, out, nat, sizeof nat);
    outfile = out;
#ifdef __AROS__
    p = run("echo \"one*ntwo\"", dir, NULL, 0);
    const char *want = "one\ntwo\n";
#else
    p = run("echo one; echo two >&2; exit 3", dir, NULL, 0);
    const char *want = "one\ntwo\n";
#endif
    CHECK(p != NULL, "started with an output file (%s)", start_err);
    if (p) {
        const char *st;
        const unsigned char *d;
        wait_done(p, 20);
        f = fopen(nat, "rb");
        size_t k = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        buf[k] = 0;
        if (f) fclose(f);
        CHECK(!strcmp(buf, want), "the file has the merged output (%s)", buf);
        CHECK(oc_mproc_bytes(p) == k && oc_mproc_lines(p) == 2, "%zu bytes, %ld lines", oc_mproc_bytes(p), oc_mproc_lines(p));
        CHECK(oc_mproc_output(p, 0, 100, &st, &d) == 0, "nothing for the link");
        CHECK(!oc_mproc_outerror(p), "no output error");
#ifndef __AROS__
        CHECK(oc_mproc_code(p, NULL) == 3, "code 3 (%d)", oc_mproc_code(p, NULL));
#endif
        oc_mproc_free(p);
        f = fopen(nat, "rb");
        CHECK(f != NULL, "the file outlives the process");
        if (f) fclose(f);
    }
    /* polled while the file is still empty: on a FAT disk a handle opened then never sees the output */
    char script[700], out2[620];
    snprintf(out2, sizeof out2, "%s2", out);
    snprintf(script, sizeof script, "%s.script", nat);
    f = fopen(script, "wb");
#ifdef __AROS__
    if (f) fputs("Wait 1\nEcho late\n", f);
    snprintf(line, sizeof line, "Execute \"%s\"", script);
#else
    if (f) fputs("sleep 1; echo late\n", f);
    snprintf(line, sizeof line, "sh '%s'", script);
#endif
    if (f) fclose(f);
    outfile = out2;
    p = run(line, dir, NULL, 0);
    if (p) wait_done(p, 20);
    CHECK(p && oc_mproc_bytes(p) == 5 && oc_mproc_lines(p) == 1, "late output counted (%zu bytes)", p ? oc_mproc_bytes(p) : 0);
    oc_mproc_free(p);
    remove(script);
    oc_mfs_native(&C, out2, script, sizeof script);
    remove(script);
    outfile = out;
    p = run("echo again", dir, NULL, 0);
    CHECK(!p && strstr(start_err, "File exists"), "an existing file is refused (%s)", start_err);
    oc_mproc_free(p);
    outfile = "relative.out";
    p = run("echo x", dir, NULL, 0);
    CHECK(!p && strstr(start_err, "absolute"), "a relative path is refused (%s)", start_err);
    oc_mproc_free(p);
    outfile = NULL;
    remove(nat);
    *strrchr(nat, '/') = 0;
    rmdir(nat);
#ifndef __AROS__
    /* a write that fails mid-run (a size limit): the error is told, the process still ends normally */
    struct rlimit was, lim;
    getrlimit(RLIMIT_FSIZE, &was);
    lim = was;
    lim.rlim_cur = 1000;
    signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &lim);
    snprintf(out, sizeof out, "%s/ocmproc-full-%ld", dir, (long)getpid());
    outfile = out;
    p = run("head -c 5000 /dev/zero; exit 4", dir, NULL, 0);
    outfile = NULL;
    if (p) wait_done(p, 10);
    setrlimit(RLIMIT_FSIZE, &was);
    CHECK(p && oc_mproc_outerror(p) && oc_mproc_bytes(p) == 1000 && oc_mproc_code(p, NULL) == 4,
          "a failed write is reported (%s)", p && oc_mproc_outerror(p) ? oc_mproc_outerror(p) : "-");
    oc_mproc_free(p);
    remove(out);
#endif
    STEP("missing folder");
    /* a missing folder */
    char err[300] = "";
    a = json_pack("[s,s,s]", SHELL, "-c", "echo x");
    p = oc_mproc_start(&C, SHELL, a, "/nonexistent_oc_dir/x", NULL, 0, NULL, err, sizeof err);
    CHECK(!p && strstr(err, "no such directory"), "missing folder refused (%s)", err);
    oc_mproc_free(p);
    json_decref(a);
    json_decref(env);
    return t_done("mproc");
}
