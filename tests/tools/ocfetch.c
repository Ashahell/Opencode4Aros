/* ocfetch.c - fetch one file over plain HTTP/1.0; a lane tool for shipping large files (the
 * native toolchain) to an AROS guest faster than the agent's puts.
 *   ocfetch IP PORT /path LOCALFILE      save the body; exit 0 when all of it arrived
 *   ocfetch -x IP PORT /path.tar DIR     unpack a ustar archive into DIR (an AROS path
 *                                        ending in ':' or '/'), making folders as needed */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/socket.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *SocketBase;

/* tar state: a 512-byte header, then the file's data padded to 512 */
static int xmode;
static const char *xdir;
static unsigned char hdr[512];
static size_t hfill, left, pad;
static FILE *xf;
static long nfiles;
static int xerr;

static void mkdirs(char *path)   /* every folder on the way to path's last part */
{
    for (char *p = path; *p; p++) {
        if (*p == '/' && p > path && p[-1] != ':') {
            *p = 0;
            BPTR l = Lock((STRPTR)path, SHARED_LOCK);
            if (l) UnLock(l); else { l = CreateDir((STRPTR)path); if (l) UnLock(l); }
            *p = '/';
        }
    }
}

static void tar_bytes(const unsigned char *p, size_t n)
{
    while (n > 0 && !xerr) {
        if (left > 0) {
            size_t k = n < left ? n : left;
            if (xf && fwrite(p, 1, k, xf) != k) { printf("ocfetch: write failed\n"); xerr = 1; }
            p += k; n -= k; left -= k;
            if (left == 0 && xf) { fclose(xf); xf = NULL; }
            continue;
        }
        if (pad > 0) { size_t k = n < pad ? n : pad; p += k; n -= k; pad -= k; continue; }
        size_t k = 512 - hfill < n ? 512 - hfill : n;
        memcpy(hdr + hfill, p, k);
        hfill += k; p += k; n -= k;
        if (hfill < 512) continue;
        hfill = 0;
        if (!hdr[0]) continue;                               /* end-of-archive blocks */
        char name[400];
        if (hdr[345]) snprintf(name, sizeof name, "%.155s/%.100s", (char *)hdr + 345, (char *)hdr);
        else snprintf(name, sizeof name, "%.100s", (char *)hdr);
        size_t size = strtoul((char *)hdr + 124, NULL, 8);
        char type = (char)hdr[156];
        const char *rel = name;
        while (rel[0] == '.' && rel[1] == '/') rel += 2;
        char full[600];
        snprintf(full, sizeof full, "%s%s", xdir, rel);
        if (type == '5') {
            size_t l = strlen(full);
            if (l && full[l - 1] != '/') { full[l] = '/'; full[l + 1] = 0; }
            mkdirs(full);
        } else if (type == '0' || type == 0) {
            mkdirs(full);
            xf = fopen(full, "wb");
            if (!xf) { printf("ocfetch: cannot write %s\n", full); xerr = 1; }
            nfiles++;
            if (size == 0 && xf) { fclose(xf); xf = NULL; }
        }
        left = (type == '0' || type == 0) ? size : 0;
        if (type != '0' && type != 0 && type != '5') left = 0;
        pad = (512 - size % 512) % 512;
        if (type != '0' && type != 0) { pad += (type == '5') ? 0 : size; }
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-x")) { xmode = 1; argv++; argc--; }
    if (argc != 5) { printf("usage: ocfetch [-x] IP PORT /path LOCALFILE|DIR\n"); return 10; }
    SocketBase = OpenLibrary((STRPTR)"bsdsocket.library", 4);
    if (!SocketBase) { printf("ocfetch: no bsdsocket.library\n"); return 20; }
    int rc = 20;
    long s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)atoi(argv[2]));
    a.sin_addr.s_addr = inet_addr((STRPTR)argv[1]);
    FILE *f = NULL;
    if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof a) < 0) { printf("ocfetch: connect failed\n"); goto out; }
    char req[600];
    int n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", argv[3], argv[1]);
    if (send(s, req, n, 0) != n) { printf("ocfetch: send failed\n"); goto out; }
    if (xmode) xdir = argv[4];
    else if (!(f = fopen(argv[4], "wb"))) { printf("ocfetch: cannot write %s\n", argv[4]); goto out; }
    static unsigned char buf[65536];
    char head[4096];
    size_t hl = 0, body = 0, want = (size_t)-1;
    int in_head = 1, status = 0;
    long k;
    while ((k = recv(s, buf, sizeof buf, 0)) > 0) {
        unsigned char *p = buf;
        if (in_head) {
            size_t take = (size_t)k < sizeof head - 1 - hl ? (size_t)k : sizeof head - 1 - hl;
            memcpy(head + hl, buf, take);
            hl += take;
            head[hl] = 0;
            char *e = strstr(head, "\r\n\r\n");
            if (!e) continue;
            size_t used = (size_t)(e + 4 - head) - (hl - take);
            sscanf(head, "HTTP/%*s %d", &status);
            char *cl = strstr(head, "Content-Length:");
            if (!cl) cl = strstr(head, "content-length:");
            if (cl) want = strtoul(cl + 15, NULL, 10);
            in_head = 0;
            p = buf + used;
            k -= (long)used;
            if (status != 200) break;
        }
        if (k <= 0) continue;
        if (xmode) tar_bytes(p, (size_t)k);
        else if (fwrite(p, 1, (size_t)k, f) != (size_t)k) { printf("ocfetch: write failed\n"); break; }
        body += (size_t)k;
        if (xerr) break;
    }
    if (f) fclose(f);
    if (xf) fclose(xf);
    if (status == 200 && !xerr && (want == (size_t)-1 || body == want)) rc = 0;
    printf("ocfetch: %s status %d, %lu bytes", argv[3], status, (unsigned long)body);
    if (xmode) printf(", %ld files", nfiles);
    printf("%s\n", rc ? " (FAILED)" : "");
out:
    if (s >= 0) CloseSocket(s);
    CloseLibrary(SocketBase);
    return rc;
}
