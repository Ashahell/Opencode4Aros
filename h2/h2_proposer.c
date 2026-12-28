/* h2_proposer.c - see h2_proposer.h. Derived from Harness² (Copyright 2026 Google LLC), Apache
 * License 2.0.
 *
 * Differences from proposer.py, all forced by running through a server:
 *   - the workspace is a directory on the server's machine and is left there (the API has no
 *     delete); each attempt gets a fresh one;
 *   - step limit and the external_directory permission go into the workspace's opencode.json
 *     (proposer.py passes the permission in OPENCODE_PERMISSION);
 *   - a harvested workspace is cached as <label>.<key>.workspace.json, not as a directory;
 *   - the cache key hashes the workroot and the context files given, not a local path;
 *   - OpenCode counts every file inside the location's git project as internal, so a workspace
 *     must not sit inside a repository (proposer.py's temp directories never do): refused. */
#include "h2_proposer.h"
#include "h2_srv.h"
#include "h2_util.h"
#include "oc_sys.h"
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

const char h2_proposer_prompt[] =
    "Read MISSION.md first. Do what it asks. Reply with the requested output as "
    "your final message AND save it verbatim to output/answer.md.";

/* ---------------------------------------------------------------- names and keys */

char *h2_safe_label(const char *label)
{
    h2_sb b = { 0 };
    for (const char *p = label ? label : ""; *p;) {
        unsigned char c = (unsigned char)*p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-') {
            h2_sb_putn(&b, p++, 1);
            continue;
        }
        h2_sb_put(&b, "_");
        while (*p) {
            c = (unsigned char)*p;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-') break;
            p++;
        }
    }
    return h2_sb_take(&b);
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

char *h2_call_key(const char *label, const char *mission, const char *system, const char *workroot,
                  const json_t *context)
{
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    unsigned char md[32];
    unsigned int ml = 0;
    const char *parts[] = { label, mission, system, workroot };
    EVP_DigestInit_ex(c, EVP_sha256(), NULL);
    for (int i = 0; i < 4; i++) {
        const char *s = parts[i] ? parts[i] : "";
        EVP_DigestUpdate(c, s, strlen(s));
        EVP_DigestUpdate(c, "", 1);
    }
    size_t n = json_object_size(context), k = 0;
    const char **keys = calloc(n + 1, sizeof *keys);
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)context, rel, v) if (keys) keys[k++] = rel;
    if (keys) qsort(keys, k, sizeof *keys, cmp_str);
    for (size_t i = 0; keys && i < k; i++) {
        json_t *x = json_object_get(context, keys[i]);
        EVP_DigestUpdate(c, keys[i], strlen(keys[i]));
        EVP_DigestUpdate(c, "", 1);
        EVP_DigestUpdate(c, json_string_value(x) ? json_string_value(x) : "", json_string_length(x));
        EVP_DigestUpdate(c, "", 1);
    }
    free(keys);
    EVP_DigestFinal_ex(c, md, &ml);
    EVP_MD_CTX_free(c);
    char *hex = malloc(17);
    for (int i = 0; hex && i < 8; i++) snprintf(hex + 2 * i, 3, "%02x", md[i]);
    return hex;
}

/* ---------------------------------------------------------------- local audit trail */

static char *path_join(const char *dir, const char *name)
{
    h2_sb b = { 0 };
    h2_sb_put(&b, dir);
    size_t l = strlen(dir);
    if (l && dir[l - 1] != '/' && dir[l - 1] != ':') h2_sb_put(&b, "/");
    h2_sb_put(&b, name);
    return h2_sb_take(&b);
}

static char *audit_path(const h2_channel *ch, const char *label, const char *key, const char *what)
{
    char *safe = h2_safe_label(label);
    h2_sb n = { 0 };
    h2_sb_printf(&n, "%s.%s.%s", safe, key, what);
    char *p = path_join(ch->audit_dir, h2_sb_take(&n));
    free(n.p);
    free(safe);
    return p;
}

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    h2_sb b = { 0 };
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) h2_sb_putn(&b, buf, n);
    fclose(f);
    if (len) *len = b.len;
    return h2_sb_take(&b);
}

static void spit(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "h2: cannot write %s\n", path); return; }
    fwrite(text, 1, strlen(text), f);
    fclose(f);
}

static void write_audit(const h2_channel *ch, const h2_reply *r, const char *mission, const char *system)
{
    if (!ch->audit_dir) return;
    mkdir(ch->audit_dir, 0755);
    char *p = audit_path(ch, r->label, r->key, "mission.md");
    spit(p, mission);
    free(p);
    if (system && *system) { p = audit_path(ch, r->label, r->key, "system.md"); spit(p, system); free(p); }
    p = audit_path(ch, r->label, r->key, "response.md");
    spit(p, r->text ? r->text : "");
    free(p);
    json_t *meta = json_pack("{s:s,s:b,s:s,s:s,s:s,s:i,s:f,s:f,s:s,s:s}", "label", r->label, "ok", r->ok,
                             "channel", "opencode", "model", ch->model ? ch->model : "", "effort", "",
                             "attempts", r->attempts, "wall_s", r->wall_s, "cost_usd", r->cost_usd,
                             "error", r->error ? r->error : "", "session", r->session ? r->session : "");
    char *m = json_dumps(meta, JSON_INDENT(2) | JSON_PRESERVE_ORDER);
    p = audit_path(ch, r->label, r->key, "meta.json");
    spit(p, m ? m : "{}");
    free(p);
    free(m);
    json_decref(meta);
    if (r->workspace) {
        char *w = json_dumps(r->workspace, JSON_INDENT(1) | JSON_SORT_KEYS);
        p = audit_path(ch, r->label, r->key, "workspace.json");
        spit(p, w ? w : "{}");
        free(p);
        free(w);
    }
}

/* proposer._cached */
static int cached(const h2_channel *ch, const char *label, const char *key, int need_ws, h2_reply *r)
{
    if (!ch->audit_dir) return 0;
    char *p = audit_path(ch, label, key, "response.md");
    char *txt = slurp(p, NULL);
    free(p);
    char *s = txt ? h2_strip(txt) : NULL;
    int ok = s && *s;
    free(s);
    if (!ok) { free(txt); return 0; }
    p = audit_path(ch, label, key, "workspace.json");
    json_t *ws = json_load_file(p, 0, NULL);
    free(p);
    if (need_ws && !json_is_object(ws)) { json_decref(ws); free(txt); return 0; }
    r->text = txt;
    r->ok = 1;
    r->cached = 1;
    r->workspace = json_is_object(ws) ? ws : NULL;
    if (!r->workspace) json_decref(ws);
    return 1;
}

/* ---------------------------------------------------------------- one session */

/* The final text (all non-blank text parts after the prompt, joined by blank lines), the
 * cost, and the error the session reported. Returns 1 when the session ended in an error: its
 * last idle says it did not succeed, or its last assistant message carries an error. An error
 * that a later message recovered from does not count. */
static int read_session(const json_t *ms, char **text, double *cost, char **err)
{
    int failed = 0;
    size_t i, k, user = 0;
    json_t *m, *c;
    json_array_foreach(ms, i, m) {
        const char *t = json_string_value(json_object_get(m, "type"));
        if (t && !strcmp(t, "user")) user = i;
    }
    h2_sb tb = { 0 }, eb = { 0 };
    json_array_foreach(ms, i, m) {
        if (i < user) continue;
        const char *t = json_string_value(json_object_get(m, "type"));
        if (!t) continue;
        if (!strcmp(t, "assistant")) {
            *cost += json_number_value(json_object_get(m, "cost"));
            json_array_foreach(json_object_get(m, "content"), k, c) {
                const char *ct = json_string_value(json_object_get(c, "type"));
                const char *tx = json_string_value(json_object_get(c, "text"));
                if (!ct || strcmp(ct, "text") || !tx) continue;
                char *s = h2_strip(tx);
                if (*s) { if (tb.len) h2_sb_put(&tb, "\n\n"); h2_sb_put(&tb, tx); }
                free(s);
            }
            const char *em = json_string_value(json_object_get(json_object_get(m, "error"), "message"));
            failed = json_is_object(json_object_get(m, "error"));
            if (em && *em) { if (eb.len) h2_sb_put(&eb, "; "); h2_sb_put(&eb, em); }
        } else if (!strcmp(t, "idle")) {
            const char *o = json_string_value(json_object_get(m, "outcome"));
            const char *em = json_string_value(json_object_get(json_object_get(m, "error"), "message"));
            if (o && strcmp(o, "succeeded")) {
                failed = 1;
                if (eb.len) h2_sb_put(&eb, "; ");
                h2_sb_put(&eb, em && *em ? em : o);
            }
        }
    }
    *text = h2_sb_take(&tb);
    /* "; ".join(errors)[-300:] */
    char *e = h2_sb_take(&eb);
    size_t l = strlen(e), cut = 0;
    long cps = 0;
    for (size_t j = l; j > 0; j--) if (((unsigned char)e[j - 1] & 0xC0) != 0x80 && ++cps == 300) { cut = j - 1; break; }
    *err = strdup(e + cut);
    free(e);
    return failed;
}

/* One attempt: 0 with *text (malloc'd, possibly blank), or -1 with *err. */
static int attempt(oc_net *n, const h2_channel *ch, const char *ws, const char *mission, const char *system,
                   const json_t *context, const char *label, const char *harvest, h2_reply *r,
                   char **text, char **err)
{
    const char *rel;
    json_t *v;
    char *e = NULL;
    *text = NULL;
    json_object_foreach((json_t *)context, rel, v) {
        h2_sb p = { 0 };
        h2_sb_put(&p, "context/");
        h2_sb_put(&p, rel);
        int rc = h2_srv_write(n, ws, h2_sb_take(&p), json_string_value(v), json_string_length(v));
        free(p.p);
        if (rc) { *err = strdup("could not write the context to the server"); return -1; }
    }
    h2_sb m = { 0 };
    if (system && *system) { h2_sb_put(&m, system); h2_sb_put(&m, "\n\n---\n\n"); }
    h2_sb_put(&m, mission);
    int rc = h2_srv_write(n, ws, "MISSION.md", h2_sb_take(&m), m.len);
    free(m.p);
    h2_sb all = { 0 };
    h2_sb_printf(&all, "%s/**", ws);
    json_t *cfg = json_pack("{s:{s:{s:i}},s:{s:{s:s,s:s,s:s}}}", "agent", "build", "steps", ch->steps > 0 ? ch->steps : 120,
                            "permission", "external_directory", "*", "deny", ws, "allow", h2_sb_take(&all), "allow");
    free(all.p);
    char *cj = json_dumps(cfg, JSON_COMPACT | JSON_PRESERVE_ORDER);
    json_decref(cfg);
    if (!rc) rc = h2_srv_write(n, ws, "opencode.json", cj, strlen(cj));
    free(cj);
    if (rc) { *err = strdup("could not write the workspace to the server"); return -1; }

    /* Files inside the location's project are not "external": a workspace inside a git
     * repository could read its siblings (earlier calls' evidence). Refuse it. */
    char *proj = h2_srv_project_dir(n, ws);
    if (!proj || strcmp(proj, ws)) {
        h2_sb t = { 0 };
        h2_sb_printf(&t, "workspace %s is inside the project %s, so it is not isolated from its siblings; "
                         "use a WORKROOT outside any git repository", ws, proj ? proj : "(unknown)");
        *err = h2_sb_take(&t);
        free(proj);
        return -1;
    }
    free(proj);
    char *sid = h2_srv_session(n, ws, label, ch->model);
    if (!sid) { *err = strdup("the server did not open a session"); return -1; }
    free(r->session);
    r->session = sid;
    if (h2_srv_prompt(n, sid, h2_proposer_prompt)) { *err = strdup("the server refused the prompt"); return -1; }
    long wall = ch->timeout > 0 ? ch->timeout : 3600;
    json_t *ms = NULL;
    int done = h2_srv_wait(n, sid, wall, &ms);
    double cost = 0;
    char *final = NULL;
    int failed = read_session(ms, &final, &cost, &e);
    json_decref(ms);
    r->cost_usd += cost;
    if (!done) {
        h2_sb t = { 0 };
        h2_sb_printf(&t, "timeout after %lds", wall);
        *err = h2_sb_take(&t);
        free(final);
        free(e);
        return -1;
    }
    /* neither an answer.md written before the error nor the text so far is a reply: taking it
     * would cache a half-made proposal */
    if (failed) {
        h2_sb t = { 0 };
        h2_sb_printf(&t, "session %s: %s", sid, e && *e ? e : "ended in an error");
        *err = h2_sb_take(&t);
        free(final);
        free(e);
        return -1;
    }
    size_t len = 0;
    char *ans = h2_srv_read(n, ws, "output/answer.md", &len);
    char *s = ans ? h2_strip(ans) : NULL;
    if (s && *s) { *text = ans; free(final); }
    else {
        free(ans);
        char *f = h2_strip(final);
        if (*f) *text = final;
        else {
            free(final);
            h2_sb t = { 0 };
            h2_sb_printf(&t, "session %s: %s", sid, e && *e ? e : "empty reply");
            *err = h2_sb_take(&t);
        }
        free(f);
    }
    free(s);
    free(e);
    if (*text && harvest) r->workspace = h2_srv_files(n, ws, harvest);
    return *text ? 0 : -1;
}

int h2_propose(oc_net *n, const h2_channel *ch, const char *mission, const char *system,
               const json_t *context, const char *label, const char *harvest, int max_attempts,
               h2_reply *r)
{
    memset(r, 0, sizeof *r);
    r->label = strdup(label);
    r->key = h2_call_key(label, mission, system, ch->workroot, context);
    if (cached(ch, label, r->key, harvest != NULL, r)) return 0;

    int tries = max_attempts > 0 ? max_attempts : ch->attempts > 0 ? ch->attempts : 2;
    long pause = ch->retry_ms >= 0 ? ch->retry_ms : 10000;
    int64_t t0 = oc_now_ms();
    char *last = NULL;
    char *safe = h2_safe_label(label);
    for (int a = 1; a <= tries; a++) {
        if (a > 1) h2_nap(pause * (a - 1));
        h2_sb ws = { 0 };
        h2_sb_put(&ws, ch->workroot);
        if (ws.len && ws.p[ws.len - 1] != '/') h2_sb_put(&ws, "/");
        h2_sb_printf(&ws, "%s.%s.%ld.a%d", safe, r->key, (long)time(NULL), a);
        char *text = NULL, *err = NULL;
        int rc = attempt(n, ch, h2_sb_take(&ws), mission, system, context, label, harvest, r, &text, &err);
        free(ws.p);
        if (rc == 0) {
            r->text = text;
            r->ok = 1;
            r->attempts = a;
            r->wall_s = (double)(oc_now_ms() - t0) / 1000.0;
            write_audit(ch, r, mission, system);
            free(last);
            free(safe);
            return 0;
        }
        json_decref(r->workspace);
        r->workspace = NULL;
        free(last);
        last = err ? err : strdup("empty reply");
    }
    free(safe);
    r->attempts = tries;
    r->wall_s = (double)(oc_now_ms() - t0) / 1000.0;
    r->error = last;
    r->text = strdup("");
    write_audit(ch, r, mission, system);
    h2_sb e = { 0 };
    h2_sb_printf(&e, "[%s] opencode/%s: %s", label, ch->model ? ch->model : "default", last);
    r->error = h2_sb_take(&e);
    free(last);
    return -1;
}

void h2_reply_free(h2_reply *r)
{
    free(r->label);
    free(r->text);
    free(r->error);
    free(r->session);
    free(r->key);
    json_decref(r->workspace);
    memset(r, 0, sizeof *r);
}
