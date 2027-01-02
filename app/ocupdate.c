/* ocupdate.c - OCUpdate: check, fetch, apply and roll back OpenCode updates (oc_update.h).
 *
 *   OCUpdate STATUS | CHECK | FETCH | APPLY | ROLLBACK  [DIR=d] [FEED=url] [CHANNEL=c] [CA=file]
 *                   [HOST=version] [WAIT] [RUN]
 *
 * DIR is the install folder (PROGDIR: on AROS, "." on the host). Settings: oc_update_cfg_load()
 * (ENV:OpenCode/update, else ENVARC:); the command line wins. CA defaults to DIR/cacert.pem when it exists.
 * APPLY WAIT waits (up to 60 s) for the app's ARexx port OPENCODE.1 to go away first; RUN starts
 * DIR/OpenCode afterwards. HOST is the OpenCode server's version: CHECK and FETCH refuse an update
 * that needs a newer server (its host_min), and STATUS says whether this build works with it.
 * Exit codes: 0 done (CHECK: newer version found), 5 nothing to do, 10 failed (20 on AROS: errors are RETURN_FAIL). */
#include "oc_update.h"
#include "oc_version.h"
#include "oc_sys.h"
#ifdef OC_UPDATE_KEY_FILE
#include OC_UPDATE_KEY_FILE   /* host test builds: the fixture key */
#else
#include "update_key.h"
#endif
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef OC_BLOOD
int oc_update_parse_args(oc_update_cfg *cfg, int argc, char **argv, const char **cmd, char *dir, size_t dirn, char *host, size_t hostn, int *wait, int *run);
#endif
#ifdef __AROS__
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
static const char vers[] __attribute__((used)) = "$VER: OCUpdate " OC_APP_VERSION " (" OC_APP_DATE ")";
#define DEFDIR "PROGDIR:"
#define FAIL 20
void oc_aros_tls_task_exit(void);    /* ocore/src/oc_aros_tls.c: closes curl's bsdsocket base */
#else
#include <unistd.h>
#define DEFDIR "."
#define FAIL 10
#endif

#ifndef OC_UPDATE_TARGET
#define OC_UPDATE_TARGET "host"
#endif

static oc_update_cfg cfg;
static char dir[512] = DEFDIR, cabuf[600], host[32];

static const char *cafile(void) { return oc_update_cafile(&cfg, dir, cabuf, sizeof cabuf); }

static int check(oc_update *u, int quiet)
{
    char url[1024], err[512] = "";
    oc_update_feed_url(&cfg, OC_UPDATE_TARGET, url, sizeof url);
    int r = oc_update_check(url, cafile(), oc_update_pubkey, cfg.channel, OC_UPDATE_TARGET, OC_APP_VERSION, u, err, sizeof err);
    if (r < 0) { printf("OCUpdate: %s\n", err); return FAIL; }
    if (r == 0) { if (!quiet) printf("OpenCode %s is up to date (%s channel)\n", OC_APP_VERSION, cfg.channel); return 5; }
    printf("OpenCode %s is available (installed: %s, %s channel, %lu bytes, %s)\n",
           u->version, OC_APP_VERSION, cfg.channel, u->size, u->date);
    if (u->notes[0]) printf("%s%s", u->notes, u->notes[strlen(u->notes) - 1] == '\n' ? "" : "\n");
    if (oc_update_host_check(u->host_min, "", host) < 0) {
        printf("OCUpdate: OpenCode %s needs OpenCode %s or newer on the host, which runs %s\n", u->version, u->host_min, host);
        oc_update_clear(u);
        return FAIL;
    }
    return 0;
}

static void wait_app(void)
{
#ifdef __AROS__
    for (int i = 0; i < 120; i++) {
        Forbid();
        struct MsgPort *p = FindPort((CONST_STRPTR)"OPENCODE.1");
        Permit();
        if (!p) return;
        Delay(25);
    }
    printf("OCUpdate: OpenCode is still running; applying anyway\n");
#endif
}

static void run_app(void)
{
    char cmd[600];
    size_t n = strlen(dir);
    snprintf(cmd, sizeof cmd, "\"%s%sOpenCode\"", dir, (n && (dir[n - 1] == ':' || dir[n - 1] == '/')) ? "" : "/");
#ifdef __AROS__
    BPTR in = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE), out = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    if (SystemTags((CONST_STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Asynch, TRUE, TAG_END) == -1) {
        Close(in); Close(out);
        printf("OCUpdate: cannot start %s\n", cmd);
    }
#else
    printf("OCUpdate: would start %s\n", cmd);
#endif
}

int main(int argc, char **argv)
{
#ifdef __AROS__
    oc_crash_install("OCUpdate", OC_APP_VERSION);
#endif
    oc_update_cfg_load(&cfg);
#ifdef OC_BLOOD
    const char *cmd = NULL;
    int wait = 0, run = 0;
    int pr = oc_update_parse_args(&cfg, argc, argv, &cmd, dir, sizeof dir, host, sizeof host, &wait, &run);
    if (pr == 2) {
        printf("usage: OCUpdate STATUS|CHECK|FETCH|APPLY|ROLLBACK [DIR=d] [FEED=url] [CHANNEL=c] [CA=file] [HOST=version] [WAIT] [RUN]\n");
        return FAIL;
    }
    if (pr != 0) return FAIL;
#else
    const char *cmd = NULL;
    int wait = 0, run = 0;
    for (int i = 1; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        if (eq) {
            *eq = 0;
            for (char *k = argv[i]; *k; k++) if (*k >= 'A' && *k <= 'Z') *k = (char)(*k - 'A' + 'a');
            if (!strcmp(argv[i], "dir")) snprintf(dir, sizeof dir, "%s", eq + 1);
            else if (!strcmp(argv[i], "host")) snprintf(host, sizeof host, "%s", eq + 1);
            else if (oc_update_cfg_set(&cfg, argv[i], eq + 1)) { printf("OCUpdate: unknown setting %s\n", argv[i]); return FAIL; }
        }
        else if (!strcasecmp(argv[i], "WAIT")) wait = 1;
        else if (!strcasecmp(argv[i], "RUN")) run = 1;
        else if (!cmd) cmd = argv[i];
        else { printf("OCUpdate: unknown argument %s\n", argv[i]); return FAIL; }
    }
    if (!cmd) {
        printf("usage: OCUpdate STATUS|CHECK|FETCH|APPLY|ROLLBACK [DIR=d] [FEED=url] [CHANNEL=c] [CA=file] [HOST=version] [WAIT] [RUN]\n");
        return FAIL;
    }
#endif
    char err[512] = "", ver[64];
    oc_update u;
    int rc = FAIL;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if (!strcasecmp(cmd, "STATUS")) {
        char url[1024];
        oc_update_feed_url(&cfg, OC_UPDATE_TARGET, url, sizeof url);
        printf("installed %s, target %s, channel %s\nfeed %s\nworks with OpenCode servers %s to before %s\n",
               OC_APP_VERSION, OC_UPDATE_TARGET, cfg.channel, url, OC_HOST_MIN, OC_HOST_MAX);
        if (*host) {
            int h = oc_update_host_check(OC_HOST_MIN, OC_HOST_MAX, host);
            printf("server %s: %s\n", host, h < 0 ? "too old for this build" : h > 0 ? "newer than this build knows" : "in range");
        }
        if (oc_update_ready(dir, ver, sizeof ver)) printf("update %s is ready; it is applied at the next start\n", ver);
        rc = 0;
    } else if (!strcasecmp(cmd, "CHECK")) {
        rc = check(&u, 0);
        if (rc == 0) oc_update_clear(&u);
    } else if (!strcasecmp(cmd, "FETCH")) {
        rc = check(&u, 0);
        if (rc == 0) {
            if (oc_update_fetch(&u, cafile(), dir, err, sizeof err)) { printf("OCUpdate: %s\n", err); rc = FAIL; }
            else printf("OpenCode %s is ready; it is applied at the next start\n", u.version);
            oc_update_clear(&u);
        }
    } else if (!strcasecmp(cmd, "APPLY")) {
        if (!oc_update_ready(dir, ver, sizeof ver)) { printf("OCUpdate: no update is ready\n"); rc = 5; }
        else {
            if (wait) wait_app();
            if (oc_update_apply(dir, err, sizeof err)) { printf("OCUpdate: %s\n", err); rc = FAIL; }
            else { printf("OpenCode %s is installed; the old version is in Previous\n", ver); rc = 0; }
        }
        if (run && rc != FAIL) run_app();
    } else if (!strcasecmp(cmd, "ROLLBACK")) {
        if (wait) wait_app();
        if (oc_update_rollback(dir, err, sizeof err)) { printf("OCUpdate: %s\n", err); rc = FAIL; }
        else { printf("the previous version of OpenCode is back\n"); rc = 0; }
        if (run && rc == 0) run_app();
    } else {
        printf("OCUpdate: unknown command %s\n", cmd);
    }
    curl_global_cleanup();
#ifdef __AROS__
    oc_aros_tls_task_exit();
#endif
    return rc;
}
