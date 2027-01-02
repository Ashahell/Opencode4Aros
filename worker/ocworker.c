/* ocworker.c - OpenCode machine worker for AROS (Phase 5).
 *
 *   ocworker BASE|- JOIN|@FILE|- [IDFILE] [HOME=dir] [SECS=n] [ONCE]
 *
 * Dials `opencode serve` (started with OPENCODE_FLAGS=machines) at BASE/api/experimental/machine/link,
 * runs the opencode-link-v1 Noise handshake, sends a protocol-3 hello and serves the home's file calls
 * (stat list read write append move remove mkdir) in HOME. Processes are refused for now.
 *   JOIN   an ocjoin_ string from POST /api/experimental/machine; @FILE reads it from a file;
 *          "-" reconnects with the identity already paired.
 *   IDFILE the worker's Ed25519 seed (made if missing); IDFILE.home keeps the pinned home key and
 *          IDFILE.url the BASE it joined. Default: ENVARC:OpenCode/machine.key on AROS,
 *          ~/.config/opencode/machine.key on the host.
 *   BASE   "-" uses IDFILE.url, so a paired machine restarts with `ocworker - -` (S:User-Startup).
 *   HOME   where "~" points (default: the current folder); POSIX on the host, "RAM:oc" style on AROS.
 *   SECS   stop after n seconds (0 = run until Ctrl-C); ONCE: do not reconnect when the link drops.
 * The link drops on any decrypt, decode or frame error; the worker then reconnects with "-". */
#include "oc_mfs.h"
#include "oc_mproc.h"
#include "oc_noise.h"
#include "oc_sys.h"
#include <curl/curl.h>
#include <jansson.h>
#include <openssl/evp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef __AROS__
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>
void oc_aros_tls_task_exit(void);
int Curl_aros_select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
#define select Curl_aros_select
struct Library *Curl_aros_SocketBase(void);
#define SocketBase Curl_aros_SocketBase()
#include <proto/bsdsocket.h>
#define OS_NAME "aros"
#define SHELL_NAME "AmigaShell"   /* the home sends [SHELL_NAME, "-c", line] */
static int stop_asked(void) { return (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0; }
static void nap(void) { Delay(10); }
#else
#include <sys/select.h>
#define OS_NAME "linux"
#define SHELL_NAME NULL           /* none named: the home sends ["sh", "-c", line] */
static volatile sig_atomic_t stop_flag;
static void on_sig(int s) { (void)s; stop_flag = 1; }
static int stop_asked(void) { return stop_flag; }
static void nap(void) { usleep(200000); }
#endif

#define PIECE   65518                    /* plaintext bytes in a non-final frame */
#define MSG_MAX (160L * 1024 * 1024)     /* the wire's message limit */
#define KEEPALIVE 15000                  /* ms we may stay silent before we ping (the home's interval is 30 s) */

static CURL *ws;
static time_t last_sent;   /* when the home last heard from us: it drops a link silent for a ping interval */
static oc_link L;
static oc_mfs_cfg cfg;
static struct { long fs, refused, sent, frames, started, outputs; } n;

#define MAXPROC 64
static struct proc { char id[96]; oc_mproc *p; size_t sent; int attached, exit_sent; } procs[MAXPROC];
static int nprocs;

#ifdef OC_BLOOD
/* The pure decisions are in Blood under OC_BLOOD (blood/bk.blood +
 * glue_worker.c); the C side owns the curl calls and the buffers. */
int64_t oc_worker_b64url_padded(size_t len);
int64_t oc_worker_b64url_trim(size_t len);
int64_t oc_worker_recv_wait(int ms, size_t have, int waited);
int64_t oc_worker_recv_frame(int flags, int bytesleft, size_t have, size_t got, size_t cap);
int oc_worker_dispatch(const char *type);
int oc_worker_exit_ready(int running, int exit_sent, size_t sent, size_t bytes);
int oc_worker_proc_busy(int attached, size_t sent, size_t bytes, int exit_sent);
#endif

static long b64url_dec(const char *in, uint8_t *out, size_t cap)
{
    size_t len = strlen(in);
#ifdef OC_BLOOD
    int64_t mp = oc_worker_b64url_padded(len);
    if (mp < 0) return -1;
    size_t m = (size_t)mp;
#else
    size_t m = (len + 3) / 4 * 4;
#endif
    char *t = malloc(m + 1);
    if (!t) return -1;
    for (size_t i = 0; i < m; i++)
        t[i] = i < len ? (in[i] == '-' ? '+' : in[i] == '_' ? '/' : in[i]) : '=';
    t[m] = 0;
    if (m / 4 * 3 > cap) { free(t); return -1; }
    int r = EVP_DecodeBlock(out, (const unsigned char *)t, (int)m);
    free(t);
    if (r < 0) return -1;
#ifdef OC_BLOOD
    int64_t trim = oc_worker_b64url_trim(len);
    if (trim < 0) return -1;
    return r - (int)trim;
#else
    return r - (len % 4 == 2 ? 2 : len % 4 == 3 ? 1 : 0);
#endif
}

static int send_bin(const uint8_t *b, size_t len)
{
    size_t off = 0;
    while (off < len) {
        size_t sent = 0;
        CURLcode rc = curl_ws_send(ws, b + off, len - off, &sent, 0, off ? 0 : CURLWS_BINARY);
        if (rc == CURLE_AGAIN) continue;
        if (rc) return -1;
        off += sent;
    }
    last_sent = time(NULL);
    return 0;
}

static int readable(int ms)
{
    curl_socket_t s;
    if (curl_easy_getinfo(ws, CURLINFO_ACTIVESOCKET, &s) || s == CURL_SOCKET_BAD) return -1;
    fd_set r;
    FD_ZERO(&r);
    FD_SET(s, &r);
    struct timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select((int)s + 1, &r, NULL, NULL, &tv);
}

/* One whole WebSocket message: length, -1 error, -2 timeout (ms), -3 closed. Reads before it waits:
 * curl may hold frames a select() on the socket would not report. */
static char last_err[120];
static long recv_msg(uint8_t *buf, size_t cap, int ms)
{
    size_t have = 0;
    int waited = 0;
    for (;;) {
        size_t got = 0;
        const struct curl_ws_frame *m = NULL;
        CURLcode rc = curl_ws_recv(ws, buf + have, cap - have, &got, &m);
#ifdef OC_BLOOD
        if (rc == CURLE_AGAIN) {
            int64_t w = oc_worker_recv_wait(ms, have, waited);
            if (w < 0) return -1;
            if ((w >> 62) != 0) return -2;
            if (stop_asked()) return -2;
            if (readable((int)w) < 0) { snprintf(last_err, sizeof last_err, "select failed (errno %d)", errno); return -1; }
            waited += (int)w;
            continue;
        }
        if (rc) { snprintf(last_err, sizeof last_err, "%s", curl_easy_strerror(rc)); return -1; }
        {
            int64_t step = oc_worker_recv_frame(m->flags, m->bytesleft, have, got, cap);
            int16_t act = (int16_t)step;
            size_t h = (size_t)(step >> 16);
            if (act == -3) return -3;
            if (act == -2) {
                /* answer it ourselves: not every curl build does (the AROS one does not), and the home drops a
                 * link it has not heard from for a whole ping interval (30 s) */
                size_t sent = 0;
                CURLcode pr = curl_ws_send(ws, buf + have, got, &sent, 0, CURLWS_PONG);
                if (!pr) last_sent = time(NULL);
                if (getenv("OCWORKER_LOG")) printf("ping from the home, pong %s\n", pr ? curl_easy_strerror(pr) : "sent");
                continue;
            }
            if (act == 0) continue;
            if (act == -1) return -1;
            have = h;
            if (act == 2) return (long)have;
            continue;
        }
#else
        if (rc == CURLE_AGAIN) {
            if (!have && waited >= ms) return -2;
            if (stop_asked()) return -2;
            if (readable(ms < 200 ? (ms > 0 ? ms : 1) : 200) < 0) { snprintf(last_err, sizeof last_err, "select failed (errno %d)", errno); return -1; }
            waited += ms < 200 ? (ms > 0 ? ms : 1) : 200;
            continue;
        }
        if (rc) { snprintf(last_err, sizeof last_err, "%s", curl_easy_strerror(rc)); return -1; }
        if (m->flags & CURLWS_CLOSE) return -3;
        if (m->flags & CURLWS_PING) {
            /* answer it ourselves: not every curl build does (the AROS one does not), and the home drops a
             * link it has not heard from for a whole ping interval (30 s) */
            size_t sent = 0;
            CURLcode pr = curl_ws_send(ws, buf + have, got, &sent, 0, CURLWS_PONG);
            if (!pr) last_sent = time(NULL);
            if (getenv("OCWORKER_LOG")) printf("ping from the home, pong %s\n", pr ? curl_easy_strerror(pr) : "sent");
            continue;
        }
        if (m->flags & CURLWS_PONG) continue;
        have += got;
        if (m->bytesleft == 0 && !(m->flags & CURLWS_CONT)) return (long)have;
        if (have >= cap) return -1;
#endif
    }
}

/* AROSTCP's default receive buffer closes its window after one handshake message. */
static int sockopt_cb(void *u, curl_socket_t s, curlsocktype t)
{
    (void)u; (void)t;
    int sz = 65536;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&sz, sizeof sz);
    return CURL_SOCKOPT_OK;
}

/* The identity's default place, its folder made if missing. */
static int default_idfile(char *out, size_t cap)
{
#ifdef __AROS__
    BPTR l = Lock((CONST_STRPTR)"ENVARC:OpenCode", SHARED_LOCK);
    if (!l) l = CreateDir((CONST_STRPTR)"ENVARC:OpenCode");
    if (!l) return -1;
    UnLock(l);
    snprintf(out, cap, "ENVARC:OpenCode/machine.key");
#else
    const char *h = getenv("HOME");
    char d[400];
    if (!h) return -1;
    snprintf(d, sizeof d, "%s/.config", h);
    mkdir(d, 0755);
    snprintf(d, sizeof d, "%s/.config/opencode", h);
    mkdir(d, 0755);
    snprintf(out, cap, "%s/machine.key", d);
#endif
    return 0;
}

static int load_id(const char *path, oc_ident *id)
{
    uint8_t seed[32];
    FILE *f = fopen(path, "rb");
    if (f) {
        int ok = fread(seed, 1, 32, f) == 32;
        fclose(f);
        return ok ? oc_ident_from_seed(id, seed) : -1;
    }
    if (oc_ident_generate(id)) return -1;
    f = fopen(path, "wb");
    if (!f) return -1;
#ifndef __AROS__
    chmod(path, 0600);   /* the seed is the machine's secret */
#endif
    fwrite(id->seed, 1, 32, f);
    fclose(f);
    return 0;
}

/* One message to the home, in pieces of PIECE bytes. */
static int send_json(json_t *j)
{
    static uint8_t ct[OC_NOISE_MAX + 16];
    char *s = json_dumps(j, JSON_COMPACT);
    if (!s) return -1;
    size_t len = strlen(s), off = 0;
    int rc = 0;
    do {
        size_t k = len - off > PIECE ? PIECE : len - off;
        int more = off + k < len;
        long c = oc_link_seal(&L, more, (const uint8_t *)s + off, k, ct, sizeof ct);
        if (c < 0 || send_bin(ct, (size_t)c)) { rc = -1; break; }
        n.frames++;
        off += k;
    } while (off < len);
    free(s);
    if (!rc) n.sent++;
    return rc;
}

static void refuse(const json_t *m, const char *type)
{
    json_t *r = NULL;
    if (!strncmp(type, "peer-", 5))
        r = json_pack("{s:s,s:O,s:b,s:s}", "type", "peer", "req", json_object_get(m, "req"), "ok", 0,
                      "message", "peer links are not supported by this worker");
    if (r) { send_json(r); json_decref(r); n.refused++; }
}

static struct proc *find_proc(const char *id)
{
    for (int i = 0; id && i < nprocs; i++) if (!strcmp(procs[i].id, id)) return &procs[i];
    return NULL;
}

static void proc_failed(const char *id, const char *request, const char *message)
{
    json_t *r = json_pack("{s:s,s:s,s:s,s:s}", "type", "failed", "id", id ? id : "", "request", request, "message", message);
    send_json(r);
    json_decref(r);
}

/* start, stdin, attach, kill, release */
static void process_call(const json_t *m, const char *type)
{
    const char *id = json_string_value(json_object_get(m, "id"));
    struct proc *pr = find_proc(id);
    if (!strcmp(type, "start")) {
        char err[300];
        if (!id || pr) { proc_failed(id, "start", "a process with that id exists"); return; }
        if (nprocs == MAXPROC) { proc_failed(id, "start", "too many processes; release some"); return; }
        oc_mproc *p = oc_mproc_start(&cfg, SHELL_NAME, json_object_get(m, "argv"), json_string_value(json_object_get(m, "cwd")),
                                     json_object_get(m, "env"), json_is_true(json_object_get(m, "stdin")),
                                     json_string_value(json_object_get(m, "outputFile")), err, sizeof err);
        if (!p) { proc_failed(id, "start", err); return; }
        pr = &procs[nprocs++];
        memset(pr, 0, sizeof *pr);
        snprintf(pr->id, sizeof pr->id, "%s", id);
        pr->p = p;
        pr->attached = 1;    /* a start attaches from byte 0 */
        json_t *r = json_pack("{s:s,s:s,s:I}", "type", "started", "id", id, "pid", (json_int_t)oc_mproc_pid(p));
        send_json(r);
        json_decref(r);
        n.started++;
        if (getenv("OCWORKER_LOG")) printf("start %s pid %ld\n", id, oc_mproc_pid(p));
    } else if (!strcmp(type, "attach")) {
        if (!pr) { proc_failed(id, "attach", "no such process"); return; }
        json_int_t from = json_integer_value(json_object_get(m, "from"));
        pr->sent = from < 0 ? 0 : (size_t)from > oc_mproc_bytes(pr->p) ? oc_mproc_bytes(pr->p) : (size_t)from;
        pr->attached = 1;
        pr->exit_sent = 0;
    } else if (!strcmp(type, "kill")) {
        if (!pr) { proc_failed(id, "kill", "no such process"); return; }
        oc_mproc_kill(pr->p, json_string_value(json_object_get(m, "signal")) ? json_string_value(json_object_get(m, "signal")) : "SIGTERM");
    } else if (!strcmp(type, "stdin")) {
        json_t *data = json_object_get(m, "data");
        int rc = -1;
        const char *why = "no such process";
        if (pr && json_is_null(data)) { rc = oc_mproc_stdin_close(pr->p); why = "stdin is not open"; }
        else if (pr) {
            unsigned char *b = NULL;
            long k = oc_b64_decode(json_string_value(data) ? json_string_value(data) : "", &b);
            rc = k < 0 ? -1 : oc_mproc_stdin(pr->p, b, (size_t)k);
            why = k < 0 ? "bad base64" : "stdin is not open";
            free(b);
        }
        json_t *r = rc ? json_pack("{s:s,s:s,s:O,s:b,s:s}", "type", "stdin", "id", id ? id : "", "req", json_object_get(m, "req"), "ok", 0, "message", why)
                       : json_pack("{s:s,s:s,s:O,s:b}", "type", "stdin", "id", id ? id : "", "req", json_object_get(m, "req"), "ok", 1);
        send_json(r);
        json_decref(r);
    } else if (!strcmp(type, "release")) {
        if (!pr) return;
        oc_mproc_free(pr->p);
        *pr = procs[--nprocs];
    }
}

/* new output to the attached, then the exit once every byte is sent; 1 while something is still to come */
#define OUT_PIECE 32768
static int pump_procs(void)
{
    int busy = 0;
    for (int i = 0; i < nprocs; i++) {
        struct proc *pr = &procs[i];
        oc_mproc_poll(pr->p);
        if (oc_mproc_running(pr->p)) busy = 1;
        if (!pr->attached) continue;
        const char *stream;
        const unsigned char *d;
        size_t k;
        long lines = oc_mproc_lines(pr->p);
        if (lines >= 0) pr->sent = oc_mproc_bytes(pr->p);   /* it is in the output file, not on the link */
        while ((k = oc_mproc_output(pr->p, pr->sent, OUT_PIECE, &stream, &d)) > 0) {
            char *b64;
            if (oc_b64_encode(d, k, &b64) < 0) break;
            json_t *r = json_pack("{s:s,s:s,s:I,s:s,s:s}", "type", "output", "id", pr->id, "offset", (json_int_t)pr->sent,
                                  "stream", stream, "data", b64);
            free(b64);
            int bad = send_json(r);
            json_decref(r);
            if (bad) return busy;
            pr->sent += k;
            n.outputs++;
        }
#ifdef OC_BLOOD
        if (oc_worker_exit_ready(oc_mproc_running(pr->p), pr->exit_sent, pr->sent, oc_mproc_bytes(pr->p))) {
#else
        if (!oc_mproc_running(pr->p) && !pr->exit_sent && pr->sent == oc_mproc_bytes(pr->p)) {
#endif
            const char *sig = NULL;
            int code = oc_mproc_code(pr->p, &sig);
            json_t *r = sig ? json_pack("{s:s,s:s,s:I,s:n,s:s}", "type", "exit", "id", pr->id, "bytes", (json_int_t)pr->sent, "code", "signal", sig)
                            : json_pack("{s:s,s:s,s:I,s:i}", "type", "exit", "id", pr->id, "bytes", (json_int_t)pr->sent, "code", code);
            if (lines >= 0) json_object_set_new(r, "lines", json_integer(lines));
            if (oc_mproc_outerror(pr->p)) json_object_set_new(r, "outputError", json_string(oc_mproc_outerror(pr->p)));
            if (!send_json(r)) pr->exit_sent = 1;
            json_decref(r);
            if (getenv("OCWORKER_LOG")) printf("exit %s code %d%s%s, %zu bytes\n", pr->id, code, sig ? " " : "", sig ? sig : "", pr->sent);
        }
#ifdef OC_BLOOD
        if (oc_worker_proc_busy(pr->attached, pr->sent, oc_mproc_bytes(pr->p), pr->exit_sent)) busy = 1;
#else
        if (pr->attached && (pr->sent < oc_mproc_bytes(pr->p) || !pr->exit_sent)) busy = 1;
#endif
    }
    return busy;
}

/* the hello's list: every process still held, running or exited */
static json_t *held_processes(void)
{
    json_t *a = json_array();
    for (int i = 0; i < nprocs; i++) {
        oc_mproc *p = procs[i].p;
        oc_mproc_poll(p);
        json_t *e = json_pack("{s:s,s:I,s:I}", "id", procs[i].id, "pid", (json_int_t)oc_mproc_pid(p), "bytes", (json_int_t)oc_mproc_bytes(p));
        if (oc_mproc_running(p)) json_object_set_new(e, "state", json_string("running"));
        else {
            const char *sig = NULL;
            int code = oc_mproc_code(p, &sig);
            json_object_set_new(e, "state", json_string("exited"));
            json_object_set_new(e, "code", sig ? json_null() : json_integer(code));
            if (sig) json_object_set_new(e, "signal", json_string(sig));
        }
        json_array_append_new(a, e);
        procs[i].attached = 0;   /* the home attaches again after this hello */
    }
    return a;
}

static void handle(const char *text, size_t len)
{
    json_t *m = json_loadb(text, len, 0, NULL);
    const char *type = json_string_value(json_object_get(m, "type"));
#ifdef OC_BLOOD
    int disp = oc_worker_dispatch(type);
    if (disp == 3) { json_decref(m); return; }
    if (disp == 0) {
        json_t *r = oc_mfs_call(&cfg, m);
        send_json(r);
        json_decref(r);
        n.fs++;
        if (getenv("OCWORKER_LOG"))
            printf("fs %s %s\n", json_string_value(json_object_get(m, "call")),
                   json_string_value(json_object_get(m, json_object_get(m, "path") ? "path" : "from")));
    } else if (disp == 1) process_call(m, type);
    else refuse(m, type);
#else
    if (!type) { json_decref(m); return; }
    if (!strcmp(type, "fs")) {
        json_t *r = oc_mfs_call(&cfg, m);
        send_json(r);
        json_decref(r);
        n.fs++;
        if (getenv("OCWORKER_LOG"))
            printf("fs %s %s\n", json_string_value(json_object_get(m, "call")),
                   json_string_value(json_object_get(m, json_object_get(m, "path") ? "path" : "from")));
    } else if (!strcmp(type, "start") || !strcmp(type, "stdin") || !strcmp(type, "attach") || !strcmp(type, "kill")
               || !strcmp(type, "release")) process_call(m, type);
    else refuse(m, type);
#endif
    json_decref(m);
}

/* Handshake, hello, then serve until the link drops (-1), time is up or Ctrl-C (0). */
static int session(const char *base, const oc_ident *id, const uint8_t home[32], const uint8_t *secret,
                   const char *home_posix, const char *instance, time_t end)
{
    static uint8_t buf[OC_NOISE_MAX + 16], pt[OC_NOISE_MAX + 1];
    uint8_t m1[32], m3[193];
    char url[512];
    snprintf(url, sizeof url, "ws%s/api/experimental/machine/link", strncmp(base, "https", 5) ? base + 4 : base + 5);
    if (!oc_net_up()) { printf("link: %s\n", OC_NET_NO_STACK); return -1; }
    ws = curl_easy_init();
    curl_easy_setopt(ws, CURLOPT_URL, url);
    curl_easy_setopt(ws, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(ws, CURLOPT_SOCKOPTFUNCTION, sockopt_cb);
    curl_easy_setopt(ws, CURLOPT_CONNECTTIMEOUT, 15L);
    CURLcode rc = curl_easy_perform(ws);
    if (rc) { printf("link: connect failed (%s)\n", curl_easy_strerror(rc)); goto drop; }
    if (oc_link_dial_init(&L, id, home, secret, NULL, NULL) || oc_link_msg1(&L, m1) != 32 || send_bin(m1, 32)) goto drop;
    long k = recv_msg(buf, sizeof buf, 15000);
    if (k != OC_LINK_M2) { printf("link: no handshake answer (%ld)\n", k); goto drop; }
    if (oc_link_msg3(&L, buf, (size_t)k, m3) != OC_LINK_M3) { printf("link: the home's proof does not match the pinned key\n"); goto drop; }
    if (send_bin(m3, sizeof m3)) goto drop;
    k = recv_msg(buf, sizeof buf, 15000);
    if (k < 0 || oc_link_welcome(&L, buf, (size_t)k)) { printf("link: not welcomed (%ld)\n", k); goto drop; }
    printf("link: welcomed as \"%s\" (%s)\n", L.machine, secret ? "join" : "reconnect");

    json_t *hello = json_pack("{s:s,s:i,s:s,s:s,s:s,s:s,s:o,s:[s]}", "type", "hello", "protocol", 3, "os", OS_NAME,
                              "arch", "x86_64", "home", home_posix, "instance", instance, "processes", held_processes(),
                              "capabilities", "output-file");
    if (SHELL_NAME) json_object_set_new(hello, "shell", json_string(SHELL_NAME));
    int bad = send_json(hello);
    json_decref(hello);
    if (bad) goto drop;

    char *msg = NULL;
    size_t mlen = 0;
    for (;;) {
        int left = end ? (int)(end - time(NULL)) * 1000 : 3600000;
        if (left <= 0 || stop_asked()) { free(msg); curl_easy_cleanup(ws); return 0; }
        /* a ping of our own whenever we have said nothing for a while, whatever the home sends us */
        if (time(NULL) - last_sent >= KEEPALIVE / 1000) {
            size_t sent = 0;
            if (curl_ws_send(ws, "", 0, &sent, 0, CURLWS_PING) != CURLE_OK) { printf("link: keepalive failed\n"); free(msg); goto drop; }
            last_sent = time(NULL);
            if (getenv("OCWORKER_LOG")) printf("keepalive ping\n");
        }
        int busy = pump_procs();
        int wait = busy ? 50 : 1000;
        k = recv_msg(buf, sizeof buf, left < wait ? left : wait);
        if (k == -2) continue;
        if (k < 0) { printf("link: closed by the home (%ld%s%s)\n", k, k == -1 ? ": " : "", k == -1 ? last_err : ""); free(msg); goto drop; }
        int more;
        long p = oc_link_open(&L, buf, (size_t)k, &more, pt, sizeof pt - 1);
        if (p < 0) { printf("link: bad frame\n"); free(msg); goto drop; }
        if (mlen + (size_t)p > (size_t)MSG_MAX) { printf("link: message too large\n"); free(msg); goto drop; }
        char *g = realloc(msg, mlen + (size_t)p + 1);
        if (!g) { free(msg); goto drop; }
        msg = g;
        memcpy(msg + mlen, pt, (size_t)p);
        mlen += (size_t)p;
        if (more) continue;
        handle(msg, mlen);
        free(msg);
        msg = NULL;
        mlen = 0;
    }
drop:
    curl_easy_cleanup(ws);
    ws = NULL;
    return -1;
}

int main(int argc, char **argv)
{
#ifdef __AROS__
    oc_crash_install("ocworker", "");
#endif
    uint8_t home[32], secret[32];
    oc_ident id;
    const char *homedir = NULL;
    int secs = 0, once = 0;
    const char *idfile = NULL;
    if (argc < 3) { fprintf(stderr, "usage: ocworker BASE|- JOIN|@FILE|- [IDFILE] [HOME=dir] [SECS=n] [ONCE]\n"); return 2; }
    for (int i = 3; i < argc; i++) {
        if (!strncmp(argv[i], "HOME=", 5)) homedir = argv[i] + 5;
        else if (!strncmp(argv[i], "SECS=", 5)) secs = atoi(argv[i] + 5);
        else if (!strcmp(argv[i], "ONCE")) once = 1;
        else if (i == 3) idfile = argv[i];
    }
    static char idbuf[512];
    if (!idfile) {
        if (default_idfile(idbuf, sizeof idbuf)) { printf("FAIL no folder for the identity\n"); return 1; }
        idfile = idbuf;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
#ifndef __AROS__
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
#endif
    char cwd[512], home_posix[600];
    if (!homedir) homedir = getcwd(cwd, sizeof cwd);
#ifdef __AROS__
    cfg.aros = 1;
    /* a path on a volume that is not mounted must fail, not open an "insert volume" requester nobody sees */
    ((struct Process *)FindTask(NULL))->pr_WindowPtr = (APTR)-1;
    if (!homedir || !strchr(homedir, ':')) {
        /* a relative AROS folder: its full name */
        static char full[512];
        BPTR lk = Lock((CONST_STRPTR)(homedir ? homedir : ""), SHARED_LOCK);
        if (!lk || !NameFromLock(lk, (STRPTR)full, sizeof full)) { printf("FAIL home folder %s\n", homedir ? homedir : ""); return 1; }
        UnLock(lk);
        homedir = full;
    }
#endif
    if (!homedir || oc_mfs_posix(homedir, home_posix, sizeof home_posix) || home_posix[0] != '/') {
        printf("FAIL home folder %s\n", homedir ? homedir : "?");
        return 1;
    }
    cfg.home = home_posix;
    if (load_id(idfile, &id)) { printf("FAIL identity %s\n", idfile); return 1; }

    char hpath[520], upath[520];
    static char basebuf[1024];
    snprintf(hpath, sizeof hpath, "%s.home", idfile);
    snprintf(upath, sizeof upath, "%s.url", idfile);
    const char *base = argv[1];
    if (!strcmp(base, "-")) {
        FILE *uf = fopen(upath, "r");
        if (!uf || !fgets(basebuf, sizeof basebuf, uf)) { printf("FAIL no server address (%s); join first\n", upath); if (uf) fclose(uf); return 1; }
        fclose(uf);
        basebuf[strcspn(basebuf, "\r\n")] = 0;
        base = basebuf;
    }
    static char joinbuf[4200];
    const char *join = argv[2];
    if (join[0] == '@') {
        FILE *jf = fopen(join + 1, "r");
        if (!jf || !fgets(joinbuf, sizeof joinbuf, jf)) { printf("FAIL read %s\n", join + 1); return 1; }
        fclose(jf);
        joinbuf[strcspn(joinbuf, "\r\n")] = 0;
        join = joinbuf;
    }
    int have_secret = 0;
    if (strcmp(join, "-")) {
        uint8_t raw[4096];
        long k = strncmp(join, "ocjoin_", 7) ? -1 : b64url_dec(join + 7, raw, sizeof raw - 1);
        if (k < 0) { printf("FAIL join string\n"); return 1; }
        raw[k] = 0;
        json_t *j = json_loads((const char *)raw, 0, NULL);
        /* 43 base64url characters decode to 33 bytes with the padding byte: decode into room for it */
        uint8_t kh[36], ks[36];
        const char *jh = json_string_value(json_object_get(j, "home")), *js = json_string_value(json_object_get(j, "secret"));
        if (!j || json_integer_value(json_object_get(j, "v")) != 1 || !jh || !js ||
            b64url_dec(jh, kh, sizeof kh) != 32 || b64url_dec(js, ks, sizeof ks) != 32) {
            json_decref(j);
            printf("FAIL join decode\n");
            return 1;
        }
        memcpy(home, kh, 32);
        memcpy(secret, ks, 32);
        json_decref(j);
        have_secret = 1;
        FILE *f = fopen(hpath, "wb");
        if (f) { fwrite(home, 1, 32, f); fclose(f); }
        f = fopen(upath, "w");
        if (f) { fprintf(f, "%s\n", base); fclose(f); }
    } else {
        FILE *f = fopen(hpath, "rb");
        if (!f || fread(home, 1, 32, f) != 32) { printf("FAIL no pinned home key (%s); join first\n", hpath); if (f) fclose(f); return 1; }
        fclose(f);
    }

    char instance[64];
    snprintf(instance, sizeof instance, "ocworker-%lx-%lx", (unsigned long)time(NULL), (unsigned long)(uintptr_t)&id);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    time_t end = secs ? time(NULL) + secs : 0;
    int links = 0, rc;
    printf("worker: home %s (%s)\n", home_posix, homedir);
    for (;;) {
        L.machine[0] = 0;
        rc = session(base, &id, home, have_secret ? secret : NULL, home_posix, instance, end);
        if (L.machine[0]) links++;
        if (L.machine[0]) have_secret = 0;          /* the join secret is spent once welcomed */
        if (rc == 0 || once || stop_asked() || (end && time(NULL) >= end)) break;
        printf("link: reconnecting in 3 s\n");
        for (int i = 0; i < 15 && !stop_asked(); i++) nap();
    }
    printf("%s worker: machine %s, %d link(s), %ld file calls, %ld processes, %ld output messages, %ld refused, %ld messages in %ld frames sent\n",
           links ? "PASS" : "FAIL", L.machine[0] ? L.machine : "-", links, n.fs, n.started, n.outputs, n.refused, n.sent, n.frames);
    while (nprocs) oc_mproc_free(procs[--nprocs].p);
    curl_global_cleanup();
#ifdef __AROS__
    oc_aros_tls_task_exit();
#endif
    return links ? 0 : 1;
}
