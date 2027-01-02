/* oc_mfs.c - the machine worker's file calls; see oc_mfs.h. */
#include "oc_mfs.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define PATHMAX 1024

/* ---------------------------------------------------------------- base64
 * oc_b64_encode/decode, oc_mfs_native and oc_mfs_posix are in Blood under
 * OC_BLOOD (blood/bm.blood + glue_mfs.c); the file calls below stay in C. */
#ifndef OC_BLOOD

long oc_b64_encode(const unsigned char *in, size_t n, char **out)
{
    *out = malloc(4 * ((n + 2) / 3) + 1);
    if (!*out) return -1;
    return EVP_EncodeBlock((unsigned char *)*out, in, (int)n);
}

long oc_b64_decode(const char *in, unsigned char **out)
{
    size_t n = strlen(in);
    *out = NULL;
    if (n % 4) return -1;
    *out = malloc(n / 4 * 3 + 1);
    if (!*out) return -1;
    if (!n) return 0;
    int r = EVP_DecodeBlock(*out, (const unsigned char *)in, (int)n);
    if (r < 0) { free(*out); *out = NULL; return -1; }
    if (in[n - 1] == '=') r--;
    if (in[n - 2] == '=') r--;
    return r;
}

/* ---------------------------------------------------------------- paths */

/* "/a/./b/../c" -> "/a/c"; out is absolute, no trailing slash (except "/"). */
static int normalize(const char *p, char *out, size_t n)
{
    size_t len = 0;
    out[0] = 0;
    while (*p) {
        while (*p == '/') p++;
        const char *s = p;
        while (*p && *p != '/') p++;
        size_t k = (size_t)(p - s);
        if (!k || (k == 1 && s[0] == '.')) continue;
        if (k == 2 && s[0] == '.' && s[1] == '.') {
            while (len && out[len - 1] != '/') len--;
            if (len) len--;
            out[len] = 0;
            continue;
        }
        if (len + 1 + k + 1 > n) return -1;
        out[len++] = '/';
        memcpy(out + len, s, k);
        len += k;
        out[len] = 0;
    }
    if (!len) { if (n < 2) return -1; strcpy(out, "/"); }
    return 0;
}

int oc_mfs_native(const oc_mfs_cfg *c, const char *posix, char *out, size_t n)
{
    char full[PATHMAX], norm[PATHMAX];
    if (!posix || !*posix) return -1;
    if (posix[0] == '~' && (posix[1] == 0 || posix[1] == '/')) {
        if (!c->home) return -1;
        if (snprintf(full, sizeof full, "%s/%s", c->home, posix + 1) >= (int)sizeof full) return -1;
    } else if (posix[0] == '/') {
        if (snprintf(full, sizeof full, "%s", posix) >= (int)sizeof full) return -1;
    } else return -1;
    if (normalize(full, norm, sizeof norm)) return -1;
    if (!c->aros) {
        if (strlen(norm) + 1 > n) return -1;
        strcpy(out, norm);
        return 0;
    }
    /* "/VOL/rest" -> "VOL:rest"; the root has no AROS name */
    const char *v = norm + 1, *slash = strchr(v, '/');
    if (!*v) return -1;
    size_t vl = slash ? (size_t)(slash - v) : strlen(v);
    const char *rest = slash ? slash + 1 : "";
    if (memchr(v, ':', vl)) return -1;
    if (vl + 1 + strlen(rest) + 1 > n) return -1;
    memcpy(out, v, vl);
    out[vl] = ':';
    strcpy(out + vl + 1, rest);
    return 0;
}

int oc_mfs_posix(const char *native, char *out, size_t n)
{
    const char *colon = strchr(native, ':');
    if (!colon || native[0] == '/') {
        if (strlen(native) + 1 > n) return -1;
        strcpy(out, native);
        return 0;
    }
    const char *rest = colon + 1;
    while (*rest == '/') rest++;
    int w = snprintf(out, n, "/%.*s%s%s", (int)(colon - native), native, *rest ? "/" : "", rest);
    if (w < 0 || (size_t)w >= n) return -1;
    size_t l = strlen(out);
    while (l > 1 && out[l - 1] == '/') out[--l] = 0;
    return 0;
}
#endif /* OC_BLOOD */

/* join a native folder and a name: "RAM:" + "x" -> "RAM:x", "RAM:a" + "x" -> "RAM:a/x" */
static void join(const char *dir, const char *name, char *out, size_t n)
{
    size_t l = strlen(dir);
    snprintf(out, n, "%s%s%s", dir, l && dir[l - 1] != '/' && dir[l - 1] != ':' ? "/" : "", name);
}

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/'), *c = strrchr(p, ':');
    if (c && (!s || c > s)) s = c;
    return s ? s + 1 : p;
}

/* ---------------------------------------------------------------- replies */

static const char *kind_of(mode_t m)
{
    if (S_ISREG(m)) return "file";
    if (S_ISDIR(m)) return "directory";
#ifdef S_ISLNK
    if (S_ISLNK(m)) return "symlink";
#endif
    return "other";
}

static json_t *info(const struct stat *st)
{
    return json_pack("{s:s,s:I,s:I}", "type", kind_of(st->st_mode), "size", (json_int_t)st->st_size,
                     "mtimeMs", (json_int_t)st->st_mtime * 1000);
}

static json_t *ok(json_int_t req, json_t *result)
{
    return json_pack("{s:s,s:I,s:b,s:o}", "type", "fs", "req", req, "ok", 1, "result", result ? result : json_null());
}

static json_t *fail(json_int_t req, const char *kind, const char *path, const char *what, const char *actual)
{
    char msg[PATHMAX + 200];
    snprintf(msg, sizeof msg, "%s: %s", path, what);
    json_t *e = json_pack("{s:s,s:s}", "kind", kind, "message", msg);
    if (actual) json_object_set_new(e, "actual", json_string(actual));
    return json_pack("{s:s,s:I,s:b,s:o}", "type", "fs", "req", req, "ok", 0, "error", e);
}

static json_t *fail_errno(json_int_t req, const char *path, int err, int missing_ok)
{
    return fail(req, missing_ok && (err == ENOENT || err == ENOTDIR) ? "not_found" : "failed", path, strerror(err), NULL);
}

/* ---------------------------------------------------------------- calls */

static int lstat_any(const char *p, struct stat *st)
{
#ifdef S_ISLNK
    return lstat(p, st);
#else
    return stat(p, st);
#endif
}

static int mkdirs(const char *p)
{
    char t[PATHMAX];
    struct stat st;
    if (snprintf(t, sizeof t, "%s", p) >= (int)sizeof t) { errno = ENAMETOOLONG; return -1; }
    size_t l = strlen(t);
    while (l > 1 && t[l - 1] == '/') t[--l] = 0;
    if (!stat(t, &st)) return S_ISDIR(st.st_mode) ? 0 : (errno = ENOTDIR, -1);
    char *colon = strchr(t, ':');
    for (char *s = (colon ? colon + 1 : t + 1); *s; s++) {
        if (*s != '/') continue;
        *s = 0;
        if (*t && (!colon || s > colon + 1) && stat(t, &st) && mkdir(t, 0777) && errno != EEXIST) return -1;
        *s = '/';
    }
    if (*t && t[strlen(t) - 1] == ':') return 0;      /* a volume */
    return mkdir(t, 0777) && errno != EEXIST ? -1 : 0;
}

static int remove_all(const char *p)
{
    struct stat st;
    if (lstat_any(p, &st)) return errno == ENOENT ? 0 : -1;
    if (!S_ISDIR(st.st_mode)) return unlink(p);
    DIR *d = opendir(p);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while (!rc && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[PATHMAX];
        join(p, e->d_name, sub, sizeof sub);
        rc = remove_all(sub);
    }
    closedir(d);
    return rc ? rc : rmdir(p);
}

static json_t *do_read(json_int_t req, const oc_mfs_cfg *c, const char *path, const char *p, const json_t *range)
{
    struct stat st;
    if (stat(p, &st)) return fail_errno(req, path, errno, 1);
    if (!S_ISREG(st.st_mode)) return fail(req, "wrong_kind", path, "not a file", kind_of(st.st_mode));
    size_t max = c->read_max ? c->read_max : (size_t)64 << 20;
    long long off = 0, len = (long long)st.st_size;
    if (range) {
        off = json_integer_value(json_object_get(range, "offset"));
        len = json_integer_value(json_object_get(range, "length"));
        if (off < 0 || len < 0) return fail(req, "failed", path, "bad range", NULL);
        if (off > (long long)st.st_size) off = st.st_size;
        if (len > (long long)st.st_size - off) len = (long long)st.st_size - off;
    }
    if ((unsigned long long)len > max) return fail(req, "failed", path, "too large to read at once; read a range", NULL);
    unsigned char *buf = malloc((size_t)len + 1);
    if (!buf) return fail(req, "failed", path, "out of memory", NULL);
    size_t got = 0;
    if (len) {
        FILE *f = fopen(p, "rb");
        if (!f) { int e = errno; free(buf); return fail_errno(req, path, e, 1); }
        if (off && fseek(f, (long)off, SEEK_SET)) { int e = errno; fclose(f); free(buf); return fail_errno(req, path, e, 0); }
        got = fread(buf, 1, (size_t)len, f);
        fclose(f);
    }
    char *b64;
    if (oc_b64_encode(buf, got, &b64) < 0) { free(buf); return fail(req, "failed", path, "out of memory", NULL); }
    free(buf);
    json_t *r = json_pack("{s:o,s:s}", "info", info(&st), "bytes", b64);
    free(b64);
    return ok(req, r);
}

/* the parent folder of `p`; "VOL:x" has the volume as parent, which exists or not */
static int mkparent(const char *p)
{
    char dir[PATHMAX];
    snprintf(dir, sizeof dir, "%s", p);
    char *s = strrchr(dir, '/');
    if (!s || s == dir) return 0;
    *s = 0;
    return mkdirs(dir);
}

int oc_mfs_create(const oc_mfs_cfg *c, const char *posix, char *native, size_t n, char *err, size_t errn)
{
    struct stat st;
    if (oc_mfs_native(c, posix, native, n)) { snprintf(err, errn, "outputFile must be absolute"); return -1; }
    if (!lstat_any(native, &st)) { snprintf(err, errn, "%s: File exists", posix); return -1; }
    int fd = mkparent(native) ? -1 : open(native, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) { snprintf(err, errn, "%s: %s", posix, strerror(errno)); return -1; }
    close(fd);
    return 0;
}

static json_t *do_write(json_int_t req, const char *path, const char *p, const char *bytes, int append)
{
    unsigned char *data;
    long n = oc_b64_decode(bytes ? bytes : "", &data);
    if (n < 0) return fail(req, "failed", path, "bad base64", NULL);
    if (!append && mkparent(p)) { int e = errno; free(data); return fail_errno(req, path, e, 0); }
    FILE *f = fopen(p, append ? "ab" : "wb");
    if (!f) { int e = errno; free(data); return fail_errno(req, path, e, 0); }
    size_t w = n ? fwrite(data, 1, (size_t)n, f) : 0;
    int bad = fclose(f) || w != (size_t)n;
    free(data);
    return bad ? fail(req, "failed", path, "short write", NULL) : ok(req, NULL);
}

static json_t *do_list(json_int_t req, const char *path, const char *p)
{
    struct stat st;
    if (stat(p, &st)) return fail_errno(req, path, errno, 1);
    if (!S_ISDIR(st.st_mode)) return fail(req, "wrong_kind", path, "not a directory", kind_of(st.st_mode));
    DIR *d = opendir(p);
    if (!d) return fail_errno(req, path, errno, 1);
    json_t *a = json_array();
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[PATHMAX];
        struct stat es;
        join(p, e->d_name, sub, sizeof sub);
        const char *k = lstat_any(sub, &es) ? "other" : kind_of(es.st_mode);
        json_array_append_new(a, json_pack("{s:s,s:s}", "name", e->d_name, "type", k));
    }
    closedir(d);
    return ok(req, a);
}

json_t *oc_mfs_call(const oc_mfs_cfg *c, const json_t *call)
{
    json_int_t req = json_integer_value(json_object_get(call, "req"));
    const char *op = json_string_value(json_object_get(call, "call"));
    const char *path = json_string_value(json_object_get(call, "path"));
    char p[PATHMAX], q[PATHMAX];
    struct stat st;
    if (!op) return fail(req, "failed", "?", "no call", NULL);
    if (!strcmp(op, "move")) {
        const char *from = json_string_value(json_object_get(call, "from")), *to = json_string_value(json_object_get(call, "to"));
        if (oc_mfs_native(c, from, p, sizeof p) || oc_mfs_native(c, to, q, sizeof q))
            return fail(req, "failed", from ? from : "?", "path has no native form", NULL);
        if (lstat_any(p, &st)) return fail_errno(req, from, errno, 1);
        if (!stat(q, &st) && S_ISDIR(st.st_mode)) {
            char t[PATHMAX];
            join(q, base_name(p), t, sizeof t);
            snprintf(q, sizeof q, "%s", t);
        }
        return rename(p, q) ? fail_errno(req, from, errno, 0) : ok(req, NULL);
    }
    if (!path) return fail(req, "failed", "?", "no path", NULL);
    if (oc_mfs_native(c, path, p, sizeof p)) return fail(req, "failed", path, "path has no native form", NULL);
    if (!strcmp(op, "stat")) return lstat_any(p, &st) ? fail_errno(req, path, errno, 1) : ok(req, info(&st));
    if (!strcmp(op, "list")) return do_list(req, path, p);
    if (!strcmp(op, "read")) return do_read(req, c, path, p, json_object_get(call, "range"));
    if (!strcmp(op, "write") || !strcmp(op, "append"))
        return do_write(req, path, p, json_string_value(json_object_get(call, "bytes")), op[0] == 'a');
    if (!strcmp(op, "mkdir")) return mkdirs(p) ? fail_errno(req, path, errno, 0) : ok(req, NULL);
    if (!strcmp(op, "remove")) return remove_all(p) ? fail_errno(req, path, errno, 0) : ok(req, NULL);
    return fail(req, "failed", path, "unknown call", NULL);
}
