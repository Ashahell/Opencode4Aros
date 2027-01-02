/* glue_view.c - the JSON-subtree view helpers of app/oc_view.c,
 * unchanged, on top of the Blood library (blood/bv.blood). The
 * glue dumps each json_t* with json_dumps, calls the Blood export
 * (size-first, trap-checked under ocb_lock), and copies the result
 * back. Store-backed helpers (rows, pickers, tab label, transcript
 * anchors) stay in C until the app logic is in Blood. */
#include <stdlib.h>
#include <string.h>
#include <jansson.h>
#include "oc_rt.h"
#include "oc_view.h"
#include "ocb.h"
#include "ocb_lock.h"

static char *dump_json(const json_t *j)
{
    if (!j) return NULL;
    if (json_is_string(j)) {
        /* json_dumps returns NULL for a bare string on this jansson */
        const char *v = json_string_value(j);
        size_t cap = strlen(v) * 6 + 3, len = 0;
        char *out = malloc(cap);
        if (!out) return NULL;
        out[len++] = '"';
        for (const unsigned char *p = (const unsigned char *)v; *p; p++) {
            if (*p == '"' || *p == '\\') { out[len++] = '\\'; out[len++] = *p; }
            else if (*p < 0x20) { len += snprintf(out + len, cap - len, "\\u%04x", *p); }
            else out[len++] = *p;
        }
        out[len++] = '"'; out[len] = 0;
        return out;
    }
    return json_dumps(j, 0);
}

/* Call a (json bytes -> string) export, sizing first. Returns the
 * string in a malloc'd buffer (caller frees), or NULL on trap or
 * a -1 "no value" answer. */
static char *call_str1(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                       const char *s, size_t len)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(s ? s : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return NULL;
    char *out = malloc((size_t)r + 1);
    if (!out) return NULL;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(s ? s : ""), len, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    return out;
}

static void put_str(char *buf, size_t n, const char *s)
{
    if (n) snprintf(buf, n, "%s", s ? s : "");
}

static int call_items(int64_t (*fn)(const uint8_t *, size_t, uint8_t *, size_t),
                      const char *json, size_t len, oc_view_item *items, int max)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(json ? json : ""), len, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return 0;
    uint8_t *out = malloc((size_t)r);
    if (!out) return 0;
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(json ? json : ""), len, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); return 0; }
    size_t at = 0;
    if (at + 4 > (size_t)r) { free(out); return 0; }
    size_t total = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    int filled = 0;
    for (size_t i = 0; i < total && at + 8 <= (size_t)r; i++) {
        size_t il = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
        at += 4;
        if (at + il + 4 > (size_t)r) break;
        size_t ll = out[at + il] | (out[at + il + 1] << 8) | (out[at + il + 2] << 16) | ((size_t)out[at + il + 3] << 24);
        if (filled < max) {
            snprintf(items[filled].id, sizeof items[filled].id, "%.*s", (int)il, (const char *)out + at);
            snprintf(items[filled].label, sizeof items[filled].label, "%.*s", (int)ll, (const char *)out + at + il + 4);
            filled++;
        }
        at += il + 4 + ll;
    }
    free(out);
    return filled < (int)total ? filled : (int)total;
}

void oc_view_count(double v, char *buf, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_count(v, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { put_str(buf, n, ""); return; }
    char *out = malloc((size_t)r + 1);
    if (!out) { put_str(buf, n, ""); return; }
    ocb_enter();
    int64_t r2 = bv_count(v, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); put_str(buf, n, ""); return; }
    out[r] = 0;
    put_str(buf, n, out);
    free(out);
}

void oc_view_status(const json_t *session, int running, char *buf, size_t n)
{
    char *d = dump_json(session);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_status((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, running ? 1 : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(d); put_str(buf, n, ""); return; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(d); put_str(buf, n, ""); return; }
    ocb_enter();
    int64_t r2 = bv_status((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, running ? 1 : 0, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(out); put_str(buf, n, ""); return; }
    out[r] = 0;
    put_str(buf, n, out);
    free(out);
}

void oc_view_permission(const json_t *req, char *buf, size_t n)
{
    char *d = dump_json(req);
    char *s = call_str1(bv_permission, d, d ? strlen(d) : 0);
    free(d);
    put_str(buf, n, s);
    free(s);
}

void oc_view_pending(const json_t *pending, oc_buf *out)
{
    char *d = dump_json(pending);
    char *s = call_str1(bv_pending, d, d ? strlen(d) : 0);
    free(d);
    if (s && *s) oc_buf_put(out, s);
    free(s);
}

void oc_view_last_reply(const json_t *messages, oc_buf *out)
{
    char *d = dump_json(messages);
    char *s = call_str1(bv_last_reply, d, d ? strlen(d) : 0);
    free(d);
    if (s && *s) oc_buf_put(out, s);
    free(s);
}

void oc_view_tool(const json_t *tool, unsigned flags, oc_buf *out)
{
    char *d = dump_json(tool);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_tool((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (int64_t)flags, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap == 0 && r >= 0) {
        char *s = malloc((size_t)r + 1);
        if (s) {
            ocb_enter();
            int64_t r2 = bv_tool((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (int64_t)flags, (uint8_t *)s, (size_t)r);
            trap = blood_last_trap_code();
            ocb_leave();
            if (trap == 0 && r2 == r) { s[r] = 0; oc_buf_put(out, s); }
            free(s);
        }
    }
    free(d);
}

void oc_view_tool_summary(const json_t *tool, char *buf, size_t n)
{
    char *d = dump_json(tool);
    char *s = call_str1(bv_tool_summary, d, d ? strlen(d) : 0);
    free(d);
    put_str(buf, n, s);
    free(s);
}

static void choice_pair(int64_t (*fn)(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *, size_t),
                        const char *a, size_t al, const char *b, size_t bl,
                        char *agent, size_t an, char *model, size_t mn)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = fn((const uint8_t *)(a ? a : ""), al, (const uint8_t *)(b ? b : ""), bl, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 4) { put_str(agent, an, ""); put_str(model, mn, ""); return; }
    uint8_t *out = malloc((size_t)r);
    if (!out) { put_str(agent, an, ""); put_str(model, mn, ""); return; }
    ocb_enter();
    int64_t r2 = fn((const uint8_t *)(a ? a : ""), al, (const uint8_t *)(b ? b : ""), bl, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    /* packed pair: u32 total, then (u32 len + agent), (u32 len + model) */
    size_t at = 4;
    if (at + 4 > (size_t)r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    size_t al2 = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    if (at + al2 + 4 > (size_t)r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    snprintf(agent, an, "%.*s", (int)al2, (const char *)out + at);
    at += al2;
    size_t ml = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    if (at + ml > (size_t)r) { free(out); put_str(model, mn, ""); return; }
    snprintf(model, mn, "%.*s", (int)ml, (const char *)out + at);
    free(out);
}

void oc_view_session_choice(const json_t *session, char *agent, size_t an, char *model, size_t mn)
{
    char *d = dump_json(session);
    /* bv_session_choice packs one pair; reuse choice_pair with an empty second input */
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_session_choice((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 4) { free(d); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    uint8_t *out = malloc((size_t)r);
    if (!out) { free(d); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    ocb_enter();
    int64_t r2 = bv_session_choice((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    size_t at = 4;
    if (at + 4 > (size_t)r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    size_t al2 = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    if (at + al2 + 4 > (size_t)r) { free(out); put_str(agent, an, ""); put_str(model, mn, ""); return; }
    snprintf(agent, an, "%.*s", (int)al2, (const char *)out + at);
    at += al2;
    size_t ml = out[at] | (out[at + 1] << 8) | (out[at + 2] << 16) | ((size_t)out[at + 3] << 24);
    at += 4;
    if (at + ml > (size_t)r) { free(out); put_str(model, mn, ""); return; }
    snprintf(model, mn, "%.*s", (int)ml, (const char *)out + at);
    free(out);
}

void oc_view_used_choice(const json_t *session, const json_t *messages, char *agent, size_t an, char *model, size_t mn)
{
    char *d = dump_json(session), *m = dump_json(messages);
    choice_pair(bv_used_choice, d, d ? strlen(d) : 0, m, m ? strlen(m) : 0, agent, an, model, mn);
    free(d); free(m);
}

int oc_view_location_resolve(const char *root, const char *text, char *out, size_t n)
{
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_location_resolve((const uint8_t *)(root ? root : ""), root ? strlen(root) : 0,
                            (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0,
                            (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) return -1;
    char *s = malloc((size_t)r + 1);
    if (!s) return -1;
    ocb_enter();
    int64_t r2 = bv_location_resolve((const uint8_t *)(root ? root : ""), root ? strlen(root) : 0,
                                     (const uint8_t *)(text ? text : ""), text ? strlen(text) : 0,
                                     (uint8_t *)s, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r2 != r) { free(s); return -1; }
    s[r] = 0;
    if ((size_t)r >= n) { free(s); return -1; }
    snprintf(out, n, "%s", s);
    free(s);
    return 0;
}

int oc_view_mcp(const json_t *servers, oc_view_item *items, int max)
{
    char *d = dump_json(servers);
    int r = call_items(bv_mcp, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

int oc_view_providers(const json_t *providers, oc_view_item *items, int max)
{
    char *d = dump_json(providers);
    int r = call_items(bv_providers, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

int oc_view_plugins(const json_t *plugins, oc_view_item *items, int max)
{
    char *d = dump_json(plugins);
    int r = call_items(bv_plugins, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

int oc_view_vcs_files(const json_t *status, oc_view_item *items, int max)
{
    char *d = dump_json(status);
    int r = call_items(bv_vcs_files, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

int oc_view_integrations(const json_t *integrations, oc_view_item *items, int max)
{
    char *d = dump_json(integrations);
    int r = call_items(bv_integrations, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

int oc_view_worktrees(const json_t *worktrees, oc_view_item *items, int max)
{
    char *d = dump_json(worktrees);
    int r = call_items(bv_worktrees, d, d ? strlen(d) : 0, items, max);
    free(d);
    return r;
}

void oc_view_vcs(const json_t *vcs, const json_t *status, const json_t *branches, char *buf, size_t n)
{
    char *a = dump_json(vcs), *b = dump_json(status), *c = dump_json(branches);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_vcs((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
               (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0,
               (const uint8_t *)(c ? c : ""), c ? strlen(c) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(a); free(b); free(c); put_str(buf, n, ""); return; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(a); free(b); free(c); put_str(buf, n, ""); return; }
    ocb_enter();
    int64_t r2 = bv_vcs((const uint8_t *)(a ? a : ""), a ? strlen(a) : 0,
                        (const uint8_t *)(b ? b : ""), b ? strlen(b) : 0,
                        (const uint8_t *)(c ? c : ""), c ? strlen(c) : 0, out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(a); free(b); free(c);
    if (trap != 0 || r2 != r) { free(out); put_str(buf, n, ""); return; }
    out[r] = 0;
    put_str(buf, n, out);
    free(out);
}

void oc_view_usage(const json_t *usage, char *buf, size_t n)
{
    char *d = dump_json(usage);
    char *s = call_str1(bv_usage, d, d ? strlen(d) : 0);
    free(d);
    put_str(buf, n, s);
    free(s);
}

const char *oc_view_integration_credential(const json_t *integrations, const char *id)
{
    static char buf[256];
    char *d = dump_json(integrations);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_integration_credential((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                                  (const uint8_t *)(id ? id : ""), id ? strlen(id) : 0, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(d); return NULL; }
    char *s = malloc((size_t)r + 1);
    if (!s) { free(d); return NULL; }
    ocb_enter();
    int64_t r2 = bv_integration_credential((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                                           (const uint8_t *)(id ? id : ""), id ? strlen(id) : 0, s, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(s); return NULL; }
    s[r] = 0;
    snprintf(buf, sizeof buf, "%s", s);
    free(s);
    return buf;
}

int oc_view_integration_takes_key(const json_t *integrations, const char *id)
{
    char *d = dump_json(integrations);
    ocb_enter();
    int64_t v = bv_integration_takes_key((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                                         (const uint8_t *)(id ? id : ""), id ? strlen(id) : 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    return trap == 0 && v != 0;
}

/* ---- transcript (blood/bv.blood) ---- */

static int transcript_call(const json_t *messages, unsigned flags, const json_t *toggled,
                           int collect, oc_buf *out, json_t *anchors)
{
    char *m = dump_json(messages), *t = dump_json(toggled);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_transcript((const uint8_t *)(m ? m : ""), m ? strlen(m) : 0, (int64_t)flags,
                      (const uint8_t *)(t ? t : ""), t ? strlen(t) : 0, collect ? 1 : 0,
                      (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(m); free(t); return -1; }
    uint8_t *outb = malloc((size_t)r);
    if (!outb) { free(m); free(t); return -1; }
    ocb_enter();
    int64_t r2 = bv_transcript((const uint8_t *)(m ? m : ""), m ? strlen(m) : 0, (int64_t)flags,
                               (const uint8_t *)(t ? t : ""), t ? strlen(t) : 0, collect ? 1 : 0,
                               outb, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(m); free(t);
    if (trap != 0 || r2 != r) { free(outb); return -1; }
    size_t at = 0;
    if (at + 4 > (size_t)r) { free(outb); return -1; }
    size_t tl = outb[at] | (outb[at + 1] << 8) | (outb[at + 2] << 16) | ((size_t)outb[at + 3] << 24);
    at += 4;
    if (at + tl > (size_t)r) { free(outb); return -1; }
    if (tl) {
        char *txt = malloc(tl + 1);
        if (!txt) { free(outb); return -1; }
        memcpy(txt, outb + at, tl); txt[tl] = 0;
        oc_buf_put(out, txt);
        free(txt);
    }
    at += tl;
    if (anchors) {
        if (at + 4 > (size_t)r) { free(outb); return -1; }
        size_t n = outb[at] | (outb[at + 1] << 8) | (outb[at + 2] << 16) | ((size_t)outb[at + 3] << 24);
        at += 4;
        for (size_t i = 0; i < n; i++) {
            if (at + 20 > (size_t)r) break;
            uint64_t first = 0, end = 0;
            for (int k = 0; k < 8; k++) { first |= (uint64_t)outb[at + k] << (k * 8); end |= (uint64_t)outb[at + 8 + k] << (k * 8); }
            at += 16;
            size_t il = outb[at] | (outb[at + 1] << 8) | (outb[at + 2] << 16) | ((size_t)outb[at + 3] << 24);
            at += 4;
            if (at + il > (size_t)r) break;
            char *id = malloc(il + 1);
            if (!id) break;
            memcpy(id, outb + at, il); id[il] = 0;
            json_array_append_new(anchors, json_pack("[I,I,s]", (json_int_t)first, (json_int_t)end, id));
            free(id);
            at += il;
        }
    }
    free(outb);
    return 0;
}

void oc_view_transcript(const json_t *messages, unsigned flags, oc_buf *out)
{
    if (transcript_call(messages, flags, NULL, 0, out, NULL) != 0) {
        /* trap: leave out as it was, as a C error does */
    }
}

void oc_view_transcript_tools(const json_t *messages, unsigned flags, const json_t *toggled,
                              json_t *anchors, oc_buf *out)
{
    transcript_call(messages, flags, toggled, 1, out, anchors);
}

/* ---- history (blood/bv.blood) ---- */

void oc_view_history_push(json_t *doc, const char *text, int max)
{
    if (!doc || !text || !*text) return;
    char *d = dump_json(doc);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_history_push((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                        (const uint8_t *)text, strlen(text), (int64_t)max, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r < 0) return;
    char *out = malloc((size_t)r + 1);
    if (!out) return;
    /* second call needs the dump again */
    d = dump_json(doc);
    ocb_enter();
    int64_t r2 = bv_history_push((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0,
                                 (const uint8_t *)text, strlen(text), (int64_t)max, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(out); return; }
    out[r] = 0;
    json_t *fresh = json_loadb(out, (size_t)r, 0, NULL);
    free(out);
    if (!fresh || !json_is_object(fresh)) { json_decref(fresh); return; }
    json_object_clear(doc);
    const char *key; json_t *v;
    json_object_foreach(fresh, key, v) json_object_set_new(doc, key, json_incref(v));
    json_decref(fresh);
}

/* ---- anchor_at (blood/bv.blood) ---- */

const char *oc_view_anchor_at(const json_t *anchors, long line)
{
    static char buf[400];
    char *d = dump_json(anchors);
    const uint8_t empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bv_anchor_at((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (int64_t)line, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r < 0) return NULL;
    char *s = malloc((size_t)r + 1);
    if (!s) return NULL;
    /* second call needs the dump again */
    d = dump_json(anchors);
    ocb_enter();
    int64_t r2 = bv_anchor_at((const uint8_t *)(d ? d : ""), d ? strlen(d) : 0, (int64_t)line, (uint8_t *)s, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(d);
    if (trap != 0 || r2 != r) { free(s); return NULL; }
    s[r] = 0;
    snprintf(buf, sizeof buf, "%s", s);
    free(s);
    return buf;
}
