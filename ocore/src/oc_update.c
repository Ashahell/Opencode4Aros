/* oc_update.c - self-update: feed, signature, download, LHA unpack, apply, rollback; see oc_update.h. */
#include "oc_update.h"
#include "oc_noise.h"
#include "oc_sys.h"
#include <curl/curl.h>
#include <jansson.h>
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __AROS__
#include <proto/dos.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define PATHMAX 1024
#define ERR(...) do { if (err && errlen) snprintf(err, errlen, __VA_ARGS__); } while (0)

/* ---------------------------------------------------------------- files */

static void join(char *out, size_t cap, const char *dir, const char *rel)
{
    size_t n = strlen(dir);
    const char *sep = (n == 0 || dir[n - 1] == ':' || dir[n - 1] == '/') ? "" : "/";
    snprintf(out, cap, "%s%s%s", dir, sep, rel);
}

static int fs_exists(const char *p)
{
#ifdef __AROS__
    BPTR l = Lock((CONST_STRPTR)p, SHARED_LOCK);
    if (l) UnLock(l);
    return l != BNULL;
#else
    struct stat st;
    return stat(p, &st) == 0;
#endif
}

static int fs_mkdir(const char *p)               /* 0 when made or already there */
{
#ifdef __AROS__
    BPTR l = CreateDir((CONST_STRPTR)p);
    if (l) { UnLock(l); return 0; }
    return fs_exists(p) ? 0 : -1;
#else
    return (mkdir(p, 0755) == 0 || errno == EEXIST) ? 0 : -1;
#endif
}

static int fs_remove(const char *p)
{
#ifdef __AROS__
    return DeleteFile((CONST_STRPTR)p) ? 0 : -1;
#else
    return remove(p);
#endif
}

static int fs_rename(const char *a, const char *b)
{
#ifdef __AROS__
    return Rename((CONST_STRPTR)a, (CONST_STRPTR)b) ? 0 : -1;
#else
    return rename(a, b);
#endif
}

/* make the folders of DIR/rel's parent */
static int mkparents(const char *dir, const char *rel)
{
    char sub[PATHMAX], p[PATHMAX];
    snprintf(sub, sizeof sub, "%s", rel);
    for (char *s = sub; (s = strchr(s, '/')); s++) {
        *s = 0;
        join(p, sizeof p, dir, sub);
        if (fs_mkdir(p)) return -1;
        *s = '/';
    }
    return 0;
}

/* delete the (now empty) folders that DIR/rel lives in, deepest first */
static void rmparents(const char *dir, const char *rel)
{
    char sub[PATHMAX], p[PATHMAX];
    snprintf(sub, sizeof sub, "%s", rel);
    char *s;
    while ((s = strrchr(sub, '/'))) {
        *s = 0;
        join(p, sizeof p, dir, sub);
        fs_remove(p);
    }
}

static char *slurp(const char *path, size_t max, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = malloc(max + 1);
    size_t n = b ? fread(b, 1, max + 1, f) : 0;
    fclose(f);
    if (!b || n > max) { free(b); return NULL; }
    b[n] = 0;
    if (len) *len = n;
    return b;
}

static int spit(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t n = strlen(text);
    int ok = fwrite(text, 1, n, f) == n;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

/* ---------------------------------------------------------------- settings */

/* Whether the app looks for updates by itself when the settings do not say. Builds made by the
 * AROS Ports recipe pass -DOC_UPDATE_CHECK=0: AROS updates them, and the feed's targets are the
 * project's own builds (aros-x86_64, aros-x86_64-dell), which may not match that system. */
#ifndef OC_UPDATE_CHECK
#define OC_UPDATE_CHECK 1
#endif

/* In Blood under OC_BLOOD (blood/bu.blood + glue_update.c). */
#ifndef OC_BLOOD
int oc_update_cfg_set(oc_update_cfg *c, const char *k, const char *v)
{
    if (!strcmp(k, "channel")) snprintf(c->channel, sizeof c->channel, "%s", v);
    else if (!strcmp(k, "feed")) snprintf(c->feed, sizeof c->feed, "%s", v);
    else if (!strcmp(k, "ca")) snprintf(c->ca, sizeof c->ca, "%s", v);
    else if (!strcmp(k, "check")) c->check = atoi(v) != 0;
    else return -1;
    return 0;
}

#endif /* OC_BLOOD */

void oc_update_cfg_load(oc_update_cfg *c)
{
    memset(c, 0, sizeof *c);
    snprintf(c->channel, sizeof c->channel, "stable");
    snprintf(c->feed, sizeof c->feed, "%s", OC_UPDATE_DEFAULT_FEED);
    c->check = OC_UPDATE_CHECK;
    char p[512];
#ifdef __AROS__
    /* ENV: (this boot, "SetEnv OpenCode/update ..."), else ENVARC: (kept; copied to ENV: at boot) */
    snprintf(p, sizeof p, "ENV:OpenCode/update");
    FILE *f = fopen(p, "r");
    if (!f) f = fopen("ENVARC:OpenCode/update", "r");
#else
    const char *h = getenv("HOME");
    snprintf(p, sizeof p, "%s/.config/opencode/update", h ? h : ".");
    FILE *f = fopen(p, "r");
#endif
    if (!f) return;
    char line[600];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        oc_update_cfg_set(c, line, eq + 1);
    }
    fclose(f);
}

#ifndef OC_BLOOD
void oc_update_feed_url(const oc_update_cfg *c, const char *target, char *out, size_t cap)
{
    size_t n = 0;
    if (!cap) return;
    for (const char *s = c->feed; *s && n + 1 < cap; ) {
        const char *v = NULL;
        if (!strncmp(s, "{channel}", 9)) { v = c->channel; s += 9; }
        else if (!strncmp(s, "{target}", 8)) { v = target; s += 8; }
        if (v) { n += (size_t)snprintf(out + n, cap - n, "%s", v); if (n >= cap) n = cap - 1; }
        else out[n++] = *s++;
    }
    out[n] = 0;
}

#endif /* OC_BLOOD */

#ifndef OC_BLOOD
const char *oc_update_cafile(const oc_update_cfg *c, const char *dir, char *buf, size_t cap)
{
    if (c->ca[0]) return c->ca;
    join(buf, cap, dir, "cacert.pem");
    return fs_exists(buf) ? buf : NULL;
}

#endif /* OC_BLOOD */

/* ---------------------------------------------------------------- feed */

#ifndef OC_BLOOD
static int getstr(json_t *o, const char *k, char *out, size_t cap, int need, char *err, size_t errlen)
{
    json_t *v = json_object_get(o, k);
    if (!v) {
        out[0] = 0;
        if (need) { ERR("feed: no %s", k); return -1; }
        return 0;
    }
    if (!json_is_string(v) || json_string_length(v) >= cap) { ERR("feed: bad %s", k); return -1; }
    memcpy(out, json_string_value(v), json_string_length(v) + 1);
    return 0;
}

int oc_update_parse(const char *json, size_t len, oc_update *u, char *err, size_t errlen)
{
    memset(u, 0, sizeof *u);
    json_error_t je;
    json_t *o = json_loadb(json, len, 0, &je);
    if (!json_is_object(o)) { ERR("feed: not a JSON object (%s)", je.text); json_decref(o); return -1; }
    char sig[160];
    json_t *size = json_object_get(o, "size"), *notes = json_object_get(o, "notes");
    int r = -1;
    if (getstr(o, "channel", u->channel, sizeof u->channel, 1, err, errlen) ||
        getstr(o, "target", u->target, sizeof u->target, 1, err, errlen) ||
        getstr(o, "version", u->version, sizeof u->version, 1, err, errlen) ||
        getstr(o, "upstream_version", u->upstream_version, sizeof u->upstream_version, 0, err, errlen) ||
        getstr(o, "host_min", u->host_min, sizeof u->host_min, 0, err, errlen) ||
        getstr(o, "host_max", u->host_max, sizeof u->host_max, 0, err, errlen) ||
        getstr(o, "url", u->url, sizeof u->url, 1, err, errlen) ||
        getstr(o, "sha512", u->sha512, sizeof u->sha512, 1, err, errlen) ||
        getstr(o, "date", u->date, sizeof u->date, 0, err, errlen) ||
        getstr(o, "sig", sig, sizeof sig, 1, err, errlen))
        goto out;
    if (!json_is_integer(size) || json_integer_value(size) < 0 ||
        (unsigned long long)json_integer_value(size) > OC_UPDATE_ARCHIVE_MAX) { ERR("feed: bad size"); goto out; }
    u->size = (unsigned long)json_integer_value(size);
    if (notes && !json_is_string(notes)) { ERR("feed: bad notes"); goto out; }
    u->notes = strdup(notes ? json_string_value(notes) : "");
    if (!u->notes) { ERR("out of memory"); goto out; }
    if (strlen(u->sha512) != 128 || strlen(sig) != 128) { ERR("feed: bad sha512 or sig"); goto out; }
    for (int i = 0; i < 64; i++) {
        unsigned b;
        if (sscanf(sig + 2 * i, "%2x", &b) != 1) { ERR("feed: bad sig"); goto out; }
        u->sig[i] = (uint8_t)b;
    }
    r = 0;
out:
    json_decref(o);
    if (r) oc_update_clear(u);
    return r;
}
#endif /* OC_BLOOD */

void oc_update_clear(oc_update *u)
{
    free(u->notes);
    memset(u, 0, sizeof *u);
}

#ifndef OC_BLOOD
size_t oc_update_message(const oc_update *u, char *buf, size_t cap)
{
    char size[24], nh[129];
    snprintf(size, sizeof size, "%lu", u->size);
    const char *notes = u->notes ? u->notes : "";
    unsigned char md[64];
    unsigned int mdlen = 0;
    EVP_Digest(notes, strlen(notes), md, &mdlen, EVP_sha512(), NULL);
    for (int i = 0; i < 64; i++) sprintf(nh + 2 * i, "%02x", md[i]);
    const char *k[] = { "channel", "target", "version", "upstream_version", "host_min", "host_max", "url",
                        "sha512", "size", "date", "notes_sha512" };
    const char *v[] = { u->channel, u->target, u->version, u->upstream_version, u->host_min, u->host_max,
                        u->url, u->sha512, size, u->date, nh };
    size_t n = (size_t)snprintf(buf, cap, "opencode-aros-update/1\n");
    for (size_t i = 0; i < sizeof k / sizeof *k; i++) {
        if (strpbrk(v[i], "\r\n")) return 0;
        n += (size_t)snprintf(n < cap ? buf + n : NULL, n < cap ? cap - n : 0, "%s=%s\n", k[i], v[i]);
    }
    return n;
}
#endif /* OC_BLOOD */

int oc_update_verify(const oc_update *u, const uint8_t pub[32])
{
    char m[2048];
    size_t n = oc_update_message(u, m, sizeof m);
    if (!n || n >= sizeof m) return 0;
    return oc_ident_verify(pub, (const uint8_t *)m, n, u->sig) == 0;
}

#ifndef OC_BLOOD
int oc_version_cmp(const char *a, const char *b)
{
    while (*a || *b) {
        unsigned long x = 0, y = 0;
        while (*a >= '0' && *a <= '9') x = x * 10 + (unsigned long)(*a++ - '0');
        while (*b >= '0' && *b <= '9') y = y * 10 + (unsigned long)(*b++ - '0');
        if (x != y) return x < y ? -1 : 1;
        /* a suffix ("-beta") sorts before the plain release */
        int sa = *a && *a != '.', sb = *b && *b != '.';
        if (sa || sb) {
            if (sa && sb) return strcmp(a, b) < 0 ? -1 : strcmp(a, b) > 0;
            return sa ? -1 : 1;
        }
        if (*a == '.') a++;
        if (*b == '.') b++;
    }
    return 0;
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
int oc_update_host_check(const char *min, const char *max, const char *server)
{
    if (!server || !*server) return 0;
    if (*server == 'v') server++;
    if (min && *min && oc_version_cmp(server, min) < 0) return -1;
    if (max && *max && oc_version_cmp(server, max) >= 0) return 1;
    return 0;
}

#endif /* OC_BLOOD */

int oc_sha512_file(const char *path, char hex[129])
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    int ok = c && EVP_DigestInit_ex(c, EVP_sha512(), NULL) == 1;
    unsigned char buf[16384];
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, f)) > 0) ok = EVP_DigestUpdate(c, buf, n) == 1;
    ok = ok && !ferror(f);
    unsigned char md[64];
    unsigned int len = 0;
    ok = ok && EVP_DigestFinal_ex(c, md, &len) == 1 && len == 64;
    EVP_MD_CTX_free(c);
    fclose(f);
    if (!ok) return -1;
    for (int i = 0; i < 64; i++) sprintf(hex + 2 * i, "%02x", md[i]);
    return 0;
}

/* ---------------------------------------------------------------- HTTP */

typedef struct { char *b; size_t n, max; FILE *f; unsigned long fn, fmax; int over; } sink;

static size_t on_data(char *p, size_t sz, size_t nm, void *ud)
{
    sink *s = ud;
    size_t n = sz * nm;
    if (s->f) {
        if (s->fn + n > s->fmax) { s->over = 1; return 0; }
        s->fn += n;
        return fwrite(p, 1, n, s->f);
    }
    if (s->n + n > s->max) { s->over = 1; return 0; }
    char *nb = realloc(s->b, s->n + n + 1);
    if (!nb) return 0;
    s->b = nb;
    memcpy(s->b + s->n, p, n);
    s->n += n;
    s->b[s->n] = 0;
    return n;
}

static int fetch(const char *url, const char *cafile, sink *s, char *err, size_t errlen)
{
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) { ERR("not an http(s) URL: %s", url); return -1; }
    if (!oc_net_up()) { ERR("%s", OC_NET_NO_STACK); return -1; }
    CURL *c = curl_easy_init();
    if (!c) { ERR("curl_easy_init failed"); return -1; }
    char ebuf[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);          /* GitHub release assets redirect */
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#endif
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "OpenCode-AROS-updater");
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, s);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, ebuf);
    if (cafile) curl_easy_setopt(c, CURLOPT_CAINFO, cafile);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (s->over) { ERR("%s: larger than allowed", url); return -1; }
    if (rc != CURLE_OK) { ERR("%s: %s", url, ebuf[0] ? ebuf : curl_easy_strerror(rc)); return -1; }
    return 0;
}

int oc_update_get(const char *url, const char *cafile, size_t max, char **body, size_t *len,
                  char *err, size_t errlen)
{
    sink s = { .max = max };
    *body = NULL;
    if (fetch(url, cafile, &s, err, errlen)) { free(s.b); return -1; }
    if (!s.b) s.b = calloc(1, 1);
    *body = s.b;
    if (len) *len = s.n;
    return s.b ? 0 : -1;
}

int oc_update_download(const char *url, const char *cafile, const char *path, unsigned long max,
                       char *err, size_t errlen)
{
    sink s = { .fmax = max };
    s.f = fopen(path, "wb");
    if (!s.f) { ERR("cannot write %s", path); return -1; }
    int r = fetch(url, cafile, &s, err, errlen);
    if (fclose(s.f) && !r) { ERR("cannot write %s", path); r = -1; }
    if (r) fs_remove(path);
    return r;
}

int oc_update_check(const char *feed_url, const char *cafile, const uint8_t pub[32],
                    const char *channel, const char *target, const char *current,
                    oc_update *u, char *err, size_t errlen)
{
    char *b;
    size_t n;
    memset(u, 0, sizeof *u);
    if (oc_update_get(feed_url, cafile, OC_UPDATE_FEED_MAX, &b, &n, err, errlen)) return -1;
    int r = oc_update_parse(b, n, u, err, errlen);
    free(b);
    if (r) return -1;
    if (!oc_update_verify(u, pub)) { ERR("feed: bad signature"); oc_update_clear(u); return -1; }
    if (strcmp(u->channel, channel) || strcmp(u->target, target)) {
        ERR("feed is for %s/%s, not %s/%s", u->channel, u->target, channel, target);
        oc_update_clear(u);
        return -1;
    }
    if (oc_version_cmp(u->version, current) <= 0) { oc_update_clear(u); return 0; }
    return 1;
}

/* ---------------------------------------------------------------- LHA (-lh0- and -lh5-, level 2) */

#ifdef OC_BLOOD
/* In Blood under OC_BLOOD (blood/bu.blood + glue_update.c). */
unsigned oc_update_crc16(const unsigned char *p, size_t n, unsigned crc);
unsigned oc_update_le16(const unsigned char *p);
unsigned long oc_update_le32(const unsigned char *p);
int oc_update_safe_rel(const char *r);
static unsigned crc16(const unsigned char *p, size_t n, unsigned crc) { return oc_update_crc16(p, n, crc); }
static unsigned le16(const unsigned char *p) { return oc_update_le16(p); }
static unsigned long le32(const unsigned char *p) { return oc_update_le32(p); }
static int safe_rel(const char *r) { return oc_update_safe_rel(r); }
#else
static unsigned crc16(const unsigned char *p, size_t n, unsigned crc)
{
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return crc & 0xffff;
}

static unsigned le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned long le32(const unsigned char *p)
{
    return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

static int safe_rel(const char *r)
{
    if (!*r || strchr(r, ':') || strchr(r, '\\')) return 0;
    for (const char *s = r; *s; ) {
        const char *e = strchr(s, '/');
        size_t n = e ? (size_t)(e - s) : strlen(s);
        if (n == 0 || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.')) return 0;
        if (!e) break;
        s = e + 1;
    }
    return strcmp(r, ".files") && strcmp(r, ".ready");
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
/* -lh5- (LZSS, 8 KB window, static Huffman blocks; tools/lha/lh5enc.c writes it), decoded as
 * LHa for UNIX does, with canonical codes read a bit at a time. */
#define LH5_NC 510
#define LH5_NT 19
#define LH5_NP 14
#define LH5_DIC 8192
typedef struct lh5_huff { unsigned short count[17], sym[LH5_NC]; int only; } lh5_huff;
typedef struct lh5 {
    FILE *f;
    unsigned long left;            /* compressed bytes not yet read; past them the stream is zeros */
    unsigned long bits;
    int nbits, bad;
    unsigned block;
    lh5_huff c, p, t;
} lh5;

static unsigned lh5_get(lh5 *z, int k)
{
    while (z->nbits < k) {
        int ch = 0;
        if (z->left) { ch = fgetc(z->f); if (ch == EOF) { z->bad = 1; ch = 0; } else z->left--; }
        z->bits = (z->bits << 8 | (unsigned)ch) & 0xffffffUL;
        z->nbits += 8;
    }
    z->nbits -= k;
    return (unsigned)(z->bits >> z->nbits) & ((1u << k) - 1);
}

static void lh5_build(lh5 *z, lh5_huff *h, const unsigned char *len, int n)
{
    unsigned short offs[18];
    memset(h->count, 0, sizeof h->count);
    h->only = -1;
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    int left = 1;
    for (int l = 1; l <= 16; l++) { left = left * 2 - h->count[l]; if (left < 0) { z->bad = 1; return; } }
    offs[1] = 0;
    for (int l = 1; l < 16; l++) offs[l + 1] = (unsigned short)(offs[l] + h->count[l]);
    for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (unsigned short)i;
}

static int lh5_sym(lh5 *z, const lh5_huff *h)
{
    if (h->only >= 0) return h->only;
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 16; l++) {
        code |= (int)lh5_get(z, 1);
        int count = h->count[l];
        if (code - count < first) return h->sym[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    z->bad = 1;
    return 0;
}

static void lh5_pt_len(lh5 *z, lh5_huff *h, int nn, int nbit, int special)
{
    unsigned char len[LH5_NT > LH5_NP ? LH5_NT : LH5_NP] = { 0 };
    int n = (int)lh5_get(z, nbit);
    if (n == 0) {
        int c = (int)lh5_get(z, nbit);
        if (c >= nn) z->bad = 1;
        h->only = c;
        return;
    }
    if (n > nn) { z->bad = 1; return; }
    for (int i = 0; i < n && !z->bad; ) {
        int c = (int)lh5_get(z, 3);
        if (c == 7) while (lh5_get(z, 1)) if (++c > 16) { z->bad = 1; return; }
        len[i++] = (unsigned char)c;
        if (i == special) for (int k = (int)lh5_get(z, 2); k > 0 && i < nn; k--) len[i++] = 0;
    }
    lh5_build(z, h, len, nn);
}

static void lh5_c_len(lh5 *z)
{
    unsigned char len[LH5_NC] = { 0 };
    int n = (int)lh5_get(z, 9);
    if (n == 0) {
        int c = (int)lh5_get(z, 9);
        if (c >= LH5_NC) z->bad = 1;
        z->c.only = c;
        return;
    }
    if (n > LH5_NC) { z->bad = 1; return; }
    for (int i = 0; i < n && !z->bad; ) {
        int c = lh5_sym(z, &z->t);
        if (c <= 2) {
            int k = c == 0 ? 1 : c == 1 ? (int)lh5_get(z, 4) + 3 : (int)lh5_get(z, 9) + 20;
            while (k-- > 0 && i < LH5_NC) len[i++] = 0;
        } else len[i++] = (unsigned char)(c - 2);
    }
    lh5_build(z, &z->c, len, LH5_NC);
}

/* decode comp bytes at f's position into orig bytes on o; their CRC-16 into *crc. 0, or -1 */
static int lh5_unpack(FILE *f, unsigned long comp, unsigned long orig, FILE *o, unsigned *crc)
{
    lh5 *z = calloc(1, sizeof *z);
    unsigned char *ring = malloc(LH5_DIC), *out = malloc(65536);
    int r = -1;
    if (!z || !ring || !out) goto done;
    memset(ring, ' ', LH5_DIC);
    z->f = f;
    z->left = comp;
    unsigned long pos = 0;
    size_t on = 0;
    *crc = 0;
#define LH5_PUT(ch) do { unsigned char b_ = (unsigned char)(ch); ring[pos++ & (LH5_DIC - 1)] = b_; out[on++] = b_; \
        if (on == 65536) { if (fwrite(out, 1, on, o) != on) goto done; *crc = crc16(out, on, *crc); on = 0; } } while (0)
    while (pos < orig) {
        if (!z->block) {
            z->block = lh5_get(z, 16);
            if (!z->block) goto done;
            lh5_pt_len(z, &z->t, LH5_NT, 5, 3);
            lh5_c_len(z);
            lh5_pt_len(z, &z->p, LH5_NP, 4, -1);
            if (z->bad) goto done;
        }
        z->block--;
        int c = lh5_sym(z, &z->c);
        if (c < 256) LH5_PUT(c);
        else {
            unsigned long len = (unsigned long)c - 253;
            int j = lh5_sym(z, &z->p);
            unsigned long d = j ? (1UL << (j - 1)) + lh5_get(z, j - 1) : 0;
            if (len > orig - pos) goto done;
            unsigned long from = pos - d - 1;
            while (len--) LH5_PUT(ring[from++ & (LH5_DIC - 1)]);
        }
        if (z->bad) goto done;
    }
#undef LH5_PUT
    if (on && fwrite(out, 1, on, o) != on) goto done;
    *crc = crc16(out, on, *crc);
    r = 0;
done:
    free(z); free(ring); free(out);
    return r;
}
#else
/* The Blood decoder (blood/bl.blood behind blood/glue_lh5.c) replaces it: the same 0 or -1,
 * and on 0 *crc the CRC-16 of all decoded bytes; the glue owns every buffer and the lock.
 * crc16 stays: the archive headers above use it. */
int oc_lh5_unpack(FILE *f, unsigned long comp, unsigned long orig, FILE *o, unsigned *crc);
#define lh5_unpack oc_lh5_unpack
#endif

int oc_lha_unpack(const char *archive, const char *root, const char *dest, char *err, size_t errlen)
{
    FILE *f = fopen(archive, "rb");
    if (!f) { ERR("cannot read %s", archive); return -1; }
    size_t listcap = 4096, listn = 0;
    char *list = malloc(listcap);
    unsigned char *hdr = malloc(65536), *buf = malloc(65536);
    int r = -1, count = 0;
    if (!list || !hdr || !buf) { ERR("out of memory"); goto out; }
    list[0] = 0;
    if (fs_mkdir(dest)) { ERR("cannot make %s", dest); goto out; }
    for (;;) {
        int c = fgetc(f);
        if (c == EOF || c == 0) break;                       /* end of archive */
        int c2 = fgetc(f);
        if (c2 == EOF) { ERR("archive: truncated header"); goto out; }
        unsigned hsize = (unsigned)c | (unsigned)c2 << 8;
        if (hsize < 26) { ERR("archive: bad header"); goto out; }
        hdr[0] = (unsigned char)c; hdr[1] = (unsigned char)c2;
        if (fread(hdr + 2, 1, hsize - 2, f) != hsize - 2) { ERR("archive: truncated header"); goto out; }
        int packed = !memcmp(hdr + 2, "-lh5-", 5);
        if ((!packed && memcmp(hdr + 2, "-lh0-", 5)) || hdr[20] != 2) { ERR("archive: only -lh0- and -lh5- level-2 entries"); goto out; }
        unsigned long comp = le32(hdr + 7), orig = le32(hdr + 11);
        unsigned dcrc = le16(hdr + 21);
        if ((!packed && comp != orig) || orig > OC_UPDATE_ARCHIVE_MAX || comp > OC_UPDATE_ARCHIVE_MAX) { ERR("archive: bad sizes"); goto out; }
        char name[256] = "", dir[PATHMAX] = "";
        unsigned hcrc = 0, mode = 0644;
        size_t hcrc_at = 0;
        for (size_t o = 24; o + 2 <= hsize; ) {
            unsigned es = le16(hdr + o);
            if (es == 0) break;
            if (es < 3 || o + es > hsize) { ERR("archive: bad extended header"); goto out; }
            unsigned char t = hdr[o + 2];
            const unsigned char *d = hdr + o + 3;
            size_t dn = es - 3;
            if (t == 0x00 && dn >= 2) { hcrc = le16(d); hcrc_at = o + 3; }
            else if (t == 0x01) { if (dn >= sizeof name) { ERR("archive: long name"); goto out; } memcpy(name, d, dn); name[dn] = 0; }
            else if (t == 0x50 && dn >= 2) mode = le16(d) & 0777;     /* UNIX permissions */
            else if (t == 0x02) {
                if (dn >= sizeof dir) { ERR("archive: long folder"); goto out; }
                for (size_t i = 0; i < dn; i++) dir[i] = d[i] == 0xff ? '/' : (char)d[i];
                dir[dn] = 0;
                if (dn && dir[dn - 1] == '/') dir[dn - 1] = 0;
            }
            o += es;
        }
        if (hcrc_at) {
            hdr[hcrc_at] = hdr[hcrc_at + 1] = 0;
            if (crc16(hdr, hsize, 0) != hcrc) { ERR("archive: header CRC"); goto out; }
        }
        size_t rl = strlen(root);
        if (strncmp(dir, root, rl) || (dir[rl] && dir[rl] != '/')) { ERR("archive: %s/%s is outside %s/", dir, name, root); goto out; }
        char rel[PATHMAX];
        snprintf(rel, sizeof rel, "%s%s%s", dir[rl] ? dir + rl + 1 : "", dir[rl] ? "/" : "", name);
        if (!safe_rel(rel) || strchr(name, '/')) { ERR("archive: refused name %s", rel); goto out; }
        char p[PATHMAX];
        if (mkparents(dest, rel)) { ERR("cannot make folders for %s", rel); goto out; }
        join(p, sizeof p, dest, rel);
        FILE *o = fopen(p, "wb");
        if (!o) { ERR("cannot write %s", p); goto out; }
        unsigned crc = 0;
        unsigned long left = packed ? 0 : orig;
        int ok = 1;
        if (packed) {
            long at = ftell(f);
            ok = at >= 0 && lh5_unpack(f, comp, orig, o, &crc) == 0 && fseek(f, at + (long)comp, SEEK_SET) == 0;
        }
        while (left && ok) {
            size_t n = left > 65536 ? 65536 : (size_t)left;
            ok = fread(buf, 1, n, f) == n && fwrite(buf, 1, n, o) == n;
            crc = crc16(buf, n, crc);
            left -= n;
        }
        if (fclose(o) || !ok) { ERR("archive: %s data for %s", packed ? "bad compressed" : "short", rel); goto out; }
        if (crc != dcrc) { ERR("archive: data CRC for %s", rel); goto out; }
#ifndef __AROS__
        chmod(p, mode);
#else
        (void)mode;
#endif
        size_t need = listn + strlen(rel) + 2;
        if (need > listcap) {
            char *nl = realloc(list, listcap = need * 2);
            if (!nl) { ERR("out of memory"); goto out; }
            list = nl;
        }
        listn += (size_t)sprintf(list + listn, "%s\n", rel);
        count++;
    }
    if (!count) { ERR("archive: no files"); goto out; }
    char lp[PATHMAX];
    join(lp, sizeof lp, dest, ".files");
    if (spit(lp, list)) { ERR("cannot write %s", lp); goto out; }
    r = 0;
out:
    fclose(f);
    free(list); free(hdr); free(buf);
    return r;
}

/* ---------------------------------------------------------------- fetch, apply, rollback */

int oc_update_fetch(const oc_update *u, const char *cafile, const char *dir, char *err, size_t errlen)
{
    char arc[PATHMAX], upd[PATHMAX], p[PATHMAX], hex[129];
    join(arc, sizeof arc, dir, "Update.lha");
    join(upd, sizeof upd, dir, "Update");
    join(p, sizeof p, upd, ".ready");
    fs_remove(p);
    if (oc_update_download(u->url, cafile, arc, u->size, err, errlen)) return -1;
    if (oc_sha512_file(arc, hex) || strcmp(hex, u->sha512)) {
        ERR("archive: SHA-512 differs from the feed");
        fs_remove(arc);
        return -1;
    }
    int r = oc_lha_unpack(arc, "OpenCode", upd, err, errlen);
    fs_remove(arc);
    if (r) return -1;
    if (spit(p, u->version)) { ERR("cannot write %s", p); return -1; }
    return 0;
}

int oc_update_ready(const char *dir, char *ver, size_t cap)
{
    char p[PATHMAX];
    join(p, sizeof p, dir, "Update/.ready");
    char *b = slurp(p, 64, NULL);
    if (!b) return 0;
    snprintf(ver, cap, "%s", b);
    free(b);
    return ver[0] != 0;
}

/* the next line of a .files list (cut in place), or NULL at the end */
static char *next_line(char **s)
{
    char *l = *s;
    if (!l || !*l) return NULL;
    char *e = strchr(l, '\n');
    if (e) { *e = 0; *s = e + 1; } else *s = l + strlen(l);
    return l;
}
#define EACH_LINE(list, l) for (char *s_ = (list), *l; s_ && (l = next_line(&s_)); )

int oc_update_apply(const char *dir, char *err, size_t errlen)
{
    char upd[PATHMAX], prev[PATHMAX], p[PATHMAX], q[PATHMAX], ver[64];
    join(upd, sizeof upd, dir, "Update");
    join(prev, sizeof prev, dir, "Previous");
    if (!oc_update_ready(dir, ver, sizeof ver)) { ERR("no update is ready"); return -1; }
    join(p, sizeof p, upd, ".files");
    char *list = slurp(p, 1 << 20, NULL);
    if (!list) { ERR("cannot read %s", p); return -1; }
    /* a half-applied update left Update/.applying: keep its Previous, it holds the old files */
    join(q, sizeof q, upd, ".applying");
    int resume = fs_exists(q);
    if (!resume) {
        join(p, sizeof p, prev, ".files");
        char *old = slurp(p, 1 << 20, NULL);
        if (old) {
            char *c = strdup(old);
            EACH_LINE(old, l) { if (safe_rel(l)) { join(p, sizeof p, prev, l); fs_remove(p); } }
            if (c) { EACH_LINE(c, l) if (safe_rel(l)) rmparents(prev, l); }
            free(c);
            join(p, sizeof p, prev, ".files");
            fs_remove(p);
            free(old);
        }
        fs_remove(prev);
        if (fs_mkdir(prev)) { ERR("cannot make %s", prev); free(list); return -1; }
        join(p, sizeof p, upd, ".files");
        char *copy = slurp(p, 1 << 20, NULL);
        join(p, sizeof p, prev, ".files");
        if (!copy || spit(p, copy) || spit(q, ver)) { ERR("cannot write %s", p); free(copy); free(list); return -1; }
        free(copy);
    }
    int r = 0;
    char *c = strdup(list);
    EACH_LINE(list, l) {
        if (!safe_rel(l)) { ERR("bad name in update list: %s", l); r = -1; break; }
        char src[PATHMAX], dst[PATHMAX], old[PATHMAX];
        join(src, sizeof src, upd, l);
        join(dst, sizeof dst, dir, l);
        join(old, sizeof old, prev, l);
        if (!fs_exists(src)) continue;                    /* moved in an earlier run */
        if (fs_exists(dst)) {
            if (mkparents(prev, l) || (!fs_exists(old) && fs_rename(dst, old)) || (fs_exists(dst) && fs_remove(dst))) {
                ERR("cannot move %s aside", dst); r = -1; break;
            }
        }
        if (mkparents(dir, l) || fs_rename(src, dst)) { ERR("cannot move %s into place", l); r = -1; break; }
    }
    if (!r) {
        if (c) { EACH_LINE(c, l) if (safe_rel(l)) rmparents(upd, l); }
        join(p, sizeof p, upd, ".files"); fs_remove(p);
        join(p, sizeof p, upd, ".ready"); fs_remove(p);
        fs_remove(q);
        fs_remove(upd);
    }
    free(c);
    free(list);
    return r;
}

int oc_update_rollback(const char *dir, char *err, size_t errlen)
{
    char prev[PATHMAX], p[PATHMAX];
    join(prev, sizeof prev, dir, "Previous");
    join(p, sizeof p, prev, ".files");
    char *list = slurp(p, 1 << 20, NULL);
    if (!list) { ERR("no previous version to go back to"); return -1; }
    int r = 0;
    char *c = strdup(list);
    EACH_LINE(list, l) {
        if (!safe_rel(l)) continue;
        char cur[PATHMAX], old[PATHMAX];
        join(cur, sizeof cur, dir, l);
        join(old, sizeof old, prev, l);
        if (fs_exists(old)) {
            if ((fs_exists(cur) && fs_remove(cur)) || fs_rename(old, cur)) { ERR("cannot put %s back", l); r = -1; break; }
        } else if (fs_exists(cur) && fs_remove(cur)) { ERR("cannot delete %s", l); r = -1; break; }
    }
    if (!r) {
        if (c) { EACH_LINE(c, l) if (safe_rel(l)) rmparents(prev, l); }
        fs_remove(p);
        fs_remove(prev);
    }
    free(c);
    free(list);
    return r;
}
