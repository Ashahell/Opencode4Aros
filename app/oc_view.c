/* oc_view.c - see oc_view.h. */
#include "oc_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *jstr(const json_t *o, const char *k)
{
    const char *v = json_string_value(json_object_get(o, k));
    return v ? v : "";
}

static double jnum(const json_t *o, const char *k)
{
    json_t *v = json_object_get(o, k);
    return json_is_number(v) ? json_number_value(v) : 0;
}

#ifndef OC_BLOOD
void oc_view_count(double v, char *buf, size_t n)
{
    if (v >= 1e6) snprintf(buf, n, "%.1fM", v / 1e6);
    else if (v >= 1e3) snprintf(buf, n, "%.1fK", v / 1e3);
    else snprintf(buf, n, "%.0f", v);
}

/* ---------------------------------------------------------------- rows */

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
static int by_updated(const void *a, const void *b)
{
    const oc_view_row *x = a, *y = b;
    if (x->updated != y->updated) return x->updated < y->updated ? 1 : -1;
    return strcmp(x->id, y->id);
}

static const char *session_dir(const json_t *info)
{
    return jstr(json_object_get(info, "location"), "directory");
}

static int add_row(oc_view_row *tmp, int n, oc_store *s, const char *id, const json_t *info, const char *project,
                   const char *dir)
{
    if (json_string_value(json_object_get(info, "parentID"))) return n;
    if (dir && *dir) { if (strcmp(session_dir(info), dir)) return n; }
    else if (project && strcmp(jstr(info, "projectID"), project)) return n;
    if (oc_store_missing(s, id)) return n;
    if (json_object_get(json_object_get(info, "time"), "archived")) return n;
    oc_view_row *r = &tmp[n++];
    r->id = id;
    r->title = jstr(info, "title");
    if (!*r->title) r->title = id;
    r->updated = jnum(json_object_get(info, "time"), "updated");
    r->running = oc_store_running(s, id);
    r->children = 0;
    return n;
}

int oc_view_rows(oc_store *s, const json_t *listed, const char *project, oc_view_row *rows, int max)
{
    return oc_view_rows_at(s, listed, project, NULL, rows, max);
}

int oc_view_rows_at(oc_store *s, const json_t *listed, const char *project, const char *dir,
                    oc_view_row *rows, int max)
{
    json_t *all = oc_store_sessions(s);
    const char *id;
    json_t *info;
    int n = 0;
    size_t cap = json_object_size(all) + json_object_size(listed) + 1;
    oc_view_row *tmp = calloc(cap, sizeof *tmp);
    if (!tmp) return 0;
    json_object_foreach((json_t *)listed, id, info) {
        json_t *mine = json_object_get(all, id);
        n = add_row(tmp, n, s, id, mine ? mine : info, project, dir);
    }
    json_object_foreach(all, id, info) {
        if (json_object_get(listed, id)) continue;
        n = add_row(tmp, n, s, id, info, project, dir);
    }
    json_object_foreach(all, id, info) {
        const char *parent = json_string_value(json_object_get(info, "parentID"));
        if (!parent) continue;
        for (int i = 0; i < n; i++) if (!strcmp(tmp[i].id, parent)) { tmp[i].children++; break; }
    }
    qsort(tmp, n, sizeof *tmp, by_updated);
    memcpy(rows, tmp, sizeof *tmp * (size_t)(n < max ? n : max));
    free(tmp);
    return n;
}

/* ---------------------------------------------------------------- pickers */

static void item(oc_view_item *it, const char *id, const char *label)
{
    snprintf(it->id, sizeof it->id, "%s", id);
    snprintf(it->label, sizeof it->label, "%s", *label ? label : id);
}

int oc_view_agents(oc_store *s, oc_view_item *items, int max)
{
    size_t i;
    json_t *a;
    int n = 0;
    json_array_foreach(oc_store_catalog(s, OC_CAT_AGENT), i, a) {
        if (json_is_true(json_object_get(a, "hidden")) || !strcmp(jstr(a, "mode"), "subagent")) continue;
        if (n < max) item(&items[n], jstr(a, "id"), jstr(a, "name"));
        n++;
    }
    return n;
}

int oc_view_models(oc_store *s, oc_view_item *items, int max)
{
    size_t i;
    json_t *m;
    int n = 0;
    json_array_foreach(oc_store_catalog(s, OC_CAT_MODEL), i, m) {
        if (*jstr(m, "type") && strcmp(jstr(m, "type"), "chat")) continue;
        if (n < max) {
            char id[160], label[160];
            snprintf(id, sizeof id, "%s/%s", jstr(m, "providerID"), jstr(m, "id"));
            snprintf(label, sizeof label, "%s (%s)", *jstr(m, "name") ? jstr(m, "name") : jstr(m, "id"), jstr(m, "providerID"));
            item(&items[n], id, label);
        }
        n++;
    }
    return n;
}

int oc_view_projects(oc_store *s, oc_view_item *items, int max)
{
    const char *id;
    json_t *p;
    int n = 0;
    json_object_foreach(oc_store_projects(s), id, p) {
        if (n < max) {
            const char *name = jstr(p, "name");
            if (!*name) {
                const char *c = jstr(p, "canonical"), *slash = strrchr(c, '/');
                name = slash && slash[1] ? slash + 1 : c;
            }
            item(&items[n], id, name);
        }
        n++;
    }
    return n;
}

const char *oc_view_project_dir(oc_store *s, const char *project)
{
    return project && *project ? jstr(json_object_get(oc_store_projects(s), project), "canonical") : "";
}

/* "" for the root itself, "sub/dir" below it, else the whole path */
static void below(const char *root, const char *dir, char *buf, size_t n)
{
    size_t rl = strlen(root);
    while (rl > 1 && root[rl - 1] == '/') rl--;
    if (rl && !strncmp(dir, root, rl) && (!dir[rl] || dir[rl] == '/')) {
        const char *r = dir + rl;
        while (*r == '/') r++;
        snprintf(buf, n, "%s", r);
    } else snprintf(buf, n, "%s", dir);
}

static int add_location(oc_view_item *items, int n, int max, json_t *seen, const char *root, const char *dir,
                        const char *what)
{
    if (!dir || !*dir || json_object_get(seen, dir)) return n;
    json_object_set_new(seen, dir, json_true());
    if (n < max) {
        char rel[400], label[200];
        below(root, dir, rel, sizeof rel);
        if (!*rel) snprintf(label, sizeof label, "%.60s", what ? what : "project root");
        else if (what) snprintf(label, sizeof label, "%.170s (%.20s)", rel, what);
        else snprintf(label, sizeof label, "%.199s", rel);
        item(&items[n], dir, label);
    }
    return n + 1;
}

int oc_view_locations(oc_store *s, const json_t *listed, const char *project, oc_view_item *items, int max)
{
    json_t *p = project && *project ? json_object_get(oc_store_projects(s), project) : NULL;
    const char *root = jstr(p, "canonical");
    int n = 0;
    if (!p) return 0;
    json_t *seen = json_object();
    n = add_location(items, n, max, seen, root, root, NULL);
    size_t i;
    json_t *v;
    json_array_foreach(json_object_get(p, "sandboxes"), i, v) {
        const char *d = json_is_string(v) ? json_string_value(v) : jstr(v, "directory");
        n = add_location(items, n, max, seen, root, d, "sandbox");
    }
    const char *id;
    json_t *info;
    json_t *all = oc_store_sessions(s);
    for (int pass = 0; pass < 2; pass++)
        json_object_foreach(pass ? all : (json_t *)listed, id, info) {
            if (json_string_value(json_object_get(info, "parentID"))) continue;
            /* the project's own sessions, and any below its root (outside git a sub-directory
             * can be a project of its own) */
            char rel[400];
            below(root, session_dir(info), rel, sizeof rel);
            if (strcmp(jstr(info, "projectID"), project) && !strcmp(rel, session_dir(info))) continue;
            n = add_location(items, n, max, seen, root, session_dir(info), NULL);
        }
    json_decref(seen);
    return n;
}

#ifndef OC_BLOOD
int oc_view_location_resolve(const char *root, const char *text, char *out, size_t n)
{
    while (text && (*text == ' ' || *text == '\t')) text++;
    if (!text || !*text || !n) return -1;
    oc_buf b = { 0 };
    if (*text != '/') {
        if (!root || *root != '/') return -1;
        oc_buf_put(&b, root);
        oc_buf_put(&b, "/");
    }
    oc_buf_put(&b, text);
    /* normalise: no "." parts, ".." goes up, no doubled or trailing slashes */
    char *parts[128];
    int np = 0;
    for (char *t = strtok(b.p, "/"); t; t = strtok(NULL, "/")) {
        size_t tl = strlen(t);
        while (tl && (t[tl - 1] == ' ' || t[tl - 1] == '\t')) t[--tl] = 0;
        if (!tl || !strcmp(t, ".")) continue;
        if (!strcmp(t, "..")) { if (np) np--; continue; }
        if (np == 128) { oc_buf_free(&b); return -1; }
        parts[np++] = t;
    }
    size_t len = 0;
    out[0] = 0;
    if (!np) snprintf(out, n, "/"), len = 1;
    for (int i = 0; i < np; i++) {
        int w = snprintf(out + len, n - len, "/%s", parts[i]);
        if (w < 0 || (size_t)w >= n - len) { oc_buf_free(&b); return -1; }
        len += (size_t)w;
    }
    oc_buf_free(&b);
    return 0;
}

#endif /* OC_BLOOD */
int oc_view_commands(oc_store *s, oc_view_item *items, int max)
{
    size_t i;
    json_t *c;
    int n = 0;
    json_array_foreach(oc_store_catalog(s, OC_CAT_COMMAND), i, c) {
        if (n < max) {
            char label[160];
            snprintf(label, sizeof label, "/%s%s%s", jstr(c, "name"), *jstr(c, "description") ? " - " : "", jstr(c, "description"));
            item(&items[n], jstr(c, "name"), label);
        }
        n++;
    }
    return n;
}

#ifndef OC_BLOOD
void oc_view_session_choice(const json_t *session, char *agent, size_t an, char *model, size_t mn)
{
    snprintf(agent, an, "%s", jstr(session, "agent"));
    json_t *m = json_object_get(session, "model");
    if (m && *jstr(m, "id")) snprintf(model, mn, "%s/%s", jstr(m, "providerID"), jstr(m, "id"));
    else if (mn) *model = 0;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_used_choice(const json_t *session, const json_t *messages, char *agent, size_t an, char *model, size_t mn)
{
    oc_view_session_choice(session, agent, an, model, mn);
    size_t i = json_array_size(messages);
    while (i-- > 0 && ((an && !*agent) || (mn && !*model))) {
        const json_t *m = json_array_get(messages, i);
        if (strcmp(jstr(m, "type"), "assistant")) continue;
        if (an && !*agent) snprintf(agent, an, "%s", jstr(m, "agent"));
        json_t *mo = json_object_get(m, "model");
        if (mn && !*model && *jstr(mo, "id")) snprintf(model, mn, "%s/%s", jstr(mo, "providerID"), jstr(mo, "id"));
    }
}

#endif /* OC_BLOOD */
int oc_view_parse_command(oc_store *s, const char *text, char *name, size_t n, const char **args)
{
    if (!text || text[0] != '/' || !n) return 0;
    size_t len = strcspn(text + 1, " \t\n");
    if (!len || len >= n) return 0;
    size_t i;
    json_t *c;
    json_array_foreach(oc_store_catalog(s, OC_CAT_COMMAND), i, c) {
        const char *cn = jstr(c, "name");
        if (strlen(cn) == len && !strncmp(cn, text + 1, len)) {
            memcpy(name, text + 1, len);
            name[len] = 0;
            const char *a = text + 1 + len;
            while (*a == ' ' || *a == '\t') a++;
            *args = a;
            return 1;
        }
    }
    return 0;
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
void oc_view_history_push(json_t *doc, const char *text, int max)
{
    if (!doc || !text || !*text) return;
    json_t *h = json_object_get(doc, "history");
    if (!json_is_array(h)) { h = json_array(); json_object_set_new(doc, "history", h); }
    size_t n = json_array_size(h);
    if (n && !strcmp(json_string_value(json_array_get(h, n - 1)) ? json_string_value(json_array_get(h, n - 1)) : "", text)) return;
    json_array_append_new(h, json_string(text));
    while ((int)json_array_size(h) > max) json_array_remove(h, 0);
}

#endif /* OC_BLOOD */

/* ---------------------------------------------------------------- transcript */

/* Text as paragraphs; a line that starts like Markdown we do not mean stays as it is. */
static void put_text(oc_buf *o, const char *t)
{
    if (!*t) return;
    oc_buf_put(o, t);
    if (t[strlen(t) - 1] != '\n') oc_buf_put(o, "\n");
    oc_buf_put(o, "\n");
}

/* At most `lines` lines of t inside a ``` block; a note says how many were left out. */
static void put_block(oc_buf *o, const char *t, int lines)
{
    if (!*t) return;
    oc_buf_put(o, "```\n");
    const char *p = t;
    int shown = 0, total = 0;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        total++;
        if (lines <= 0 || shown < lines) {
            /* a fence inside the output would end the block early */
            if (len >= 3 && !strncmp(p, "```", 3)) oc_buf_put(o, " ");
            oc_buf_putn(o, p, len);
            oc_buf_put(o, "\n");
            shown++;
        }
        p = e ? e + 1 : p + len;
    }
    oc_buf_put(o, "```\n");
    if (shown < total) {
        char note[64];
        snprintf(note, sizeof note, "(%d more lines)\n", total - shown);
        oc_buf_put(o, note);
    }
    oc_buf_put(o, "\n");
}

static void first_line(const char *t, char *buf, size_t n)
{
    size_t len = strcspn(t, "\n");
    if (len >= n) len = n - 1;
    memcpy(buf, t, len);
    buf[len] = 0;
}

#ifndef OC_BLOOD
void oc_view_tool_summary(const json_t *tool, char *buf, size_t n)
{
    static const char *const keys[] = { "filePath", "path", "command", "pattern", "url", "query", "description", NULL };
    const char *name = jstr(tool, "name");
    json_t *input = json_object_get(json_object_get(tool, "state"), "input");
    const char *arg = NULL;
    for (int i = 0; keys[i] && !arg; i++) {
        const char *v = json_string_value(json_object_get(input, keys[i]));
        if (v && *v) arg = v;
    }
    if (!arg) {
        const char *k;
        json_t *v;
        json_object_foreach(input, k, v) if (json_is_string(v) && *json_string_value(v)) { arg = json_string_value(v); break; }
    }
    char one[160];
    first_line(arg ? arg : "", one, sizeof one);
    snprintf(buf, n, "%s%s%s", *name ? name : "tool", *one ? " " : "", one);
}

#endif /* OC_BLOOD */
static void tool_output(const json_t *state, oc_buf *out)
{
    json_t *content = json_object_get(state, "content");
    size_t i;
    json_t *c;
    json_array_foreach(content, i, c) {
        if (strcmp(jstr(c, "type"), "text")) continue;
        oc_buf_put(out, jstr(c, "text"));
        if (out->len && out->p[out->len - 1] != '\n') oc_buf_put(out, "\n");
    }
}

#ifndef OC_BLOOD
void oc_view_tool(const json_t *tool, unsigned flags, oc_buf *out)
{
    char sum[200];
    oc_view_tool_summary(tool, sum, sizeof sum);
    json_t *state = json_object_get(tool, "state");
    const char *status = jstr(state, "status");
    oc_buf_put(out, "- **");
    oc_buf_put(out, *status ? status : "pending");
    oc_buf_put(out, "** `");
    for (char *p = sum; *p; p++) if (*p == '`') *p = '\'';
    oc_buf_put(out, sum);
    oc_buf_put(out, "`\n\n");
    if (!strcmp(status, "error")) {
        const char *m = jstr(json_object_get(state, "error"), "message");
        put_block(out, *m ? m : "failed", OC_VIEW_TOOL_LINES);
        return;
    }
    if (strcmp(status, "completed")) return;
    oc_buf text = { 0 };
    tool_output(state, &text);
    if (text.p) put_block(out, text.p, flags & OC_VIEW_TOOLS_FULL ? 0 : OC_VIEW_TOOL_LINES);
    oc_buf_free(&text);
}

#endif /* OC_BLOOD */

/* Click-to-toggle state for one transcript build; lines are counted as out grows. */
static const json_t *g_toggled;
static json_t *g_anchors;
static size_t g_seen;
static long g_lines;

static long lines_in(const oc_buf *b)
{
    for (; g_seen < b->len; g_seen++) g_lines += b->p[g_seen] == '\n';
    return g_lines;
}

static void tool_card(const json_t *tool, unsigned flags, oc_buf *out)
{
    const char *id = jstr(tool, "id");
    if (*id && g_toggled && json_object_get(g_toggled, id)) flags ^= OC_VIEW_TOOLS_FULL;
    long first = json_is_array(g_anchors) ? lines_in(out) : 0;
    oc_view_tool(tool, flags, out);
    if (*id && json_is_array(g_anchors))
        json_array_append_new(g_anchors, json_pack("[I,I,s]", (json_int_t)first, (json_int_t)lines_in(out), id));
}

static void assistant(const json_t *m, unsigned flags, oc_buf *out)
{
    size_t i;
    json_t *c;
    json_array_foreach(json_object_get(m, "content"), i, c) {
        const char *type = jstr(c, "type");
        if (!strcmp(type, "text")) put_text(out, jstr(c, "text"));
        else if (!strcmp(type, "tool")) tool_card(c, flags, out);
        else if (!strcmp(type, "reasoning")) {
            const char *t = jstr(c, "text");
            if (!*t) continue;
            if (flags & OC_VIEW_REASONING) { oc_buf_put(out, "- **thinking**\n\n"); put_text(out, t); }
            else {
                char line[96], n[16];
                first_line(t, line, sizeof line);
                oc_view_count((double)strlen(t), n, sizeof n);
                oc_buf_put(out, "- **thinking** ");
                oc_buf_put(out, line);
                oc_buf_put(out, " (");
                oc_buf_put(out, n);
                oc_buf_put(out, " chars)\n\n");
            }
        }
    }
    json_t *err = json_object_get(m, "error");
    if (err) {
        oc_buf_put(out, "- **error** ");
        oc_buf_put(out, jstr(err, "message"));
        oc_buf_put(out, "\n\n");
    }
}

static void shell(const json_t *m, oc_buf *out)
{
    oc_buf b = { 0 };
    oc_buf_put(&b, "$ ");
    oc_buf_put(&b, jstr(m, "command"));
    oc_buf_put(&b, "\n");
    oc_buf_put(&b, jstr(json_object_get(m, "output"), "output"));
    oc_buf_put(out, "## Shell\n\n");
    put_block(out, b.p, OC_VIEW_TOOL_LINES * 2);
    oc_buf_free(&b);
}

#ifndef OC_BLOOD
void oc_view_transcript_tools(const json_t *messages, unsigned flags, const json_t *toggled,
                              json_t *anchors, oc_buf *out)
{
    g_toggled = toggled;
    g_anchors = anchors;
    g_seen = 0;
    g_lines = 0;
    lines_in(out);
    g_lines = 0;
    oc_view_transcript(messages, flags, out);
    g_toggled = NULL;
    g_anchors = NULL;
}

#endif /* OC_BLOOD */

#ifndef OC_BLOOD
const char *oc_view_anchor_at(const json_t *anchors, long line)
{
    size_t i;
    json_t *a;
    json_array_foreach(anchors, i, a)
        if (json_integer_value(json_array_get(a, 0)) <= line && line < json_integer_value(json_array_get(a, 1)))
            return json_string_value(json_array_get(a, 2));
    return NULL;
}

#ifndef OC_BLOOD
void oc_view_last_reply(const json_t *messages, oc_buf *out)
{
    size_t i, from = 0;
    json_t *m;
    json_array_foreach(messages, i, m) if (!strcmp(jstr(m, "type"), "user")) from = i + 1;
    for (i = from; i < json_array_size(messages); i++) {
        m = json_array_get(messages, i);
        if (strcmp(jstr(m, "type"), "assistant")) continue;
        size_t k;
        json_t *c;
        json_array_foreach(json_object_get(m, "content"), k, c) {
            if (strcmp(jstr(c, "type"), "text") || !*jstr(c, "text")) continue;
            if (out->p && out->len) oc_buf_put(out, "\n");
            oc_buf_put(out, jstr(c, "text"));
        }
    }
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_transcript(const json_t *messages, unsigned flags, oc_buf *out)
{
    size_t i;
    json_t *m;
    const char *prev = "";
    json_array_foreach(messages, i, m) {
        const char *type = jstr(m, "type");
        if (!strcmp(type, "user")) {
            oc_buf_put(out, "## You\n\n");
            put_text(out, jstr(m, "text"));
        } else if (!strcmp(type, "assistant")) {
            if (strcmp(prev, "assistant")) oc_buf_put(out, "## OpenCode\n\n");
            assistant(m, flags, out);
        } else if (!strcmp(type, "synthetic")) {
            oc_buf_put(out, "- **note** ");
            char line[200];
            first_line(*jstr(m, "description") ? jstr(m, "description") : jstr(m, "text"), line, sizeof line);
            oc_buf_put(out, line);
            oc_buf_put(out, "\n\n");
        } else if (!strcmp(type, "shell")) {
            shell(m, out);
        } else if (!strcmp(type, "compaction")) {
            oc_buf_put(out, "- **compacted** earlier messages were summarised\n\n");
        } else if (!strcmp(type, "agent-switched")) {
            /* rare; shown so a switch is visible */
            oc_buf_put(out, "- **agent** ");
            oc_buf_put(out, jstr(m, "agent"));
            oc_buf_put(out, "\n\n");
        } else if (!strcmp(type, "idle") && strcmp(jstr(m, "outcome"), "succeeded")) {
            oc_buf_put(out, "- **");
            oc_buf_put(out, jstr(m, "outcome"));
            oc_buf_put(out, "** ");
            oc_buf_put(out, jstr(json_object_get(m, "error"), "message"));
            oc_buf_put(out, "\n\n");
        } else {
            continue;   /* model/location switches, system: not part of the conversation */
        }
        prev = type;
    }
}

/* ---------------------------------------------------------------- status, permissions */

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
#endif /* OC_BLOOD */
void oc_view_status(const json_t *session, int running, char *buf, size_t n)
{
    json_t *tok = json_object_get(session, "tokens");
    char in[16], outc[16];
    oc_view_count(jnum(tok, "input") + jnum(json_object_get(tok, "cache"), "read"), in, sizeof in);
    oc_view_count(jnum(tok, "output") + jnum(tok, "reasoning"), outc, sizeof outc);
    snprintf(buf, n, "%s in, %s out, $%.4f%s", in, outc, jnum(session, "cost"), running ? ", running" : "");
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_permission(const json_t *req, char *buf, size_t n)
{
    size_t used = (size_t)snprintf(buf, n, "%s:", jstr(req, "action"));
    size_t i;
    json_t *r;
    json_array_foreach(json_object_get(req, "resources"), i, r) {
        if (used >= n) break;
        used += (size_t)snprintf(buf + used, n - used, "%s%s", i ? ", " : " ", json_string_value(r) ? json_string_value(r) : "");
    }
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_pending(const json_t *pending, oc_buf *out)
{
    size_t i;
    json_t *e;
    int head = 0;
    json_array_foreach(pending, i, e) {
        json_t *pl = json_object_get(e, "payload");
        const char *t = jstr(pl, "text");
        if (!*t) continue;
        if (!head) { oc_buf_put(out, "## Queued\n\n"); head = 1; }
        char line[200];
        first_line(t, line, sizeof line);
        oc_buf_put(out, "- ");
        oc_buf_put(out, line);
        size_t nf = json_array_size(json_object_get(pl, "files"));
        if (nf) {
            char n[32];
            snprintf(n, sizeof n, " (%zu file%s)", nf, nf == 1 ? "" : "s");
            oc_buf_put(out, n);
        }
        oc_buf_put(out, "\n\n");
    }
}

/* ---------------------------------------------------------------- status panel */

#endif /* OC_BLOOD */
static int put_item(oc_view_item *items, int n, int max, const char *id, const char *label)
{
    if (n >= max) return n;
    snprintf(items[n].id, sizeof items[n].id, "%s", id);
    snprintf(items[n].label, sizeof items[n].label, "%s", label);
    return n + 1;
}

#ifndef OC_BLOOD
int oc_view_mcp(const json_t *servers, oc_view_item *items, int max)
{
    int n = 0;
    size_t i;
    json_t *v;
    json_array_foreach(servers, i, v) {
        const char *name = jstr(v, "name"), *title = jstr(v, "title");
        json_t *st = json_object_get(v, "status");
        const char *s = jstr(st, "status"), *err = jstr(st, "error");
        if (!*name) continue;
        const char *word = !strcmp(s, "needs_auth") ? "needs sign-in" : *s ? s : "unknown";
        char label[200];
        snprintf(label, sizeof label, "%s%s%s%s: %s%s%.120s", name, *title ? " (" : "", title,
                 *title ? ")" : "", word, *err ? " - " : "", err);
        n = put_item(items, n, max, name, label);
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_providers(const json_t *providers, oc_view_item *items, int max)
{
    int n = 0;
    size_t i;
    json_t *v;
    json_array_foreach(providers, i, v) {
        const char *id = jstr(v, "id"), *name = jstr(v, "name"), *act = jstr(v, "activation");
        if (!*id) continue;
        char label[200];
        snprintf(label, sizeof label, "%s (%s): %s", *name ? name : id, id, *act ? act : "auto");
        n = put_item(items, n, max, id, label);
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_plugins(const json_t *plugins, oc_view_item *items, int max)
{
    int n = 0, builtin = 0, broken = 0;
    size_t i;
    json_t *v;
    json_array_foreach(plugins, i, v) {
        json_t *src = json_object_get(v, "source"), *st = json_object_get(v, "state");
        const char *type = jstr(src, "type"), *id = jstr(v, "id"), *s = jstr(st, "status"), *err = jstr(st, "error");
        if (!strcmp(type, "builtin")) {
            builtin++;
            if (!strcmp(s, "active")) continue;     /* the server's own parts: only a failed one is news */
            broken++;
        }
        char from[160];
        if (!strcmp(type, "package"))
            snprintf(from, sizeof from, "%s%s%s%s", jstr(src, "target"), *jstr(src, "version") ? "@" : "",
                     jstr(src, "version"), json_is_true(json_object_get(src, "outdated")) ? ", update available" : "");
        else if (!strcmp(type, "local")) snprintf(from, sizeof from, "%s", jstr(src, "path"));
        else snprintf(from, sizeof from, "%s", *type ? type : "unknown");
        char label[200];
        snprintf(label, sizeof label, "%s%s%s: %s%s%.80s", *id ? id : from, *id ? " - " : "", *id ? from : "",
                 *s ? s : "unknown", *err ? " - " : "", err);
        /* a package is updated by its target */
        n = put_item(items, n, max, !strcmp(type, "package") ? jstr(src, "target") : *id ? id : from, label);
    }
    if (builtin) {
        char label[80];
        snprintf(label, sizeof label, "%d built-in, %d active", builtin, builtin - broken);
        n = put_item(items, n, max, "", label);
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_vcs_files(const json_t *status, oc_view_item *items, int max)
{
    int n = 0;
    size_t i;
    json_t *v;
    json_array_foreach(status, i, v) {
        const char *file = jstr(v, "file"), *s = jstr(v, "status");
        if (!*file) continue;
        char label[200];
        snprintf(label, sizeof label, "%c %s  +%lld -%lld", !strcmp(s, "added") ? 'A' : !strcmp(s, "deleted") ? 'D' : 'M',
                 file, (long long)json_integer_value(json_object_get(v, "additions")),
                 (long long)json_integer_value(json_object_get(v, "deletions")));
        n = put_item(items, n, max, file, label);
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_vcs(const json_t *vcs, const json_t *status, const json_t *branches, char *buf, size_t n)
{
    if (!n) return;
    if (json_is_string(vcs)) { snprintf(buf, n, "Version control: %s", json_string_value(vcs)); return; }
    if (!vcs) { snprintf(buf, n, "Version control: ..."); return; }
    const char *prov = jstr(vcs, "provider");
    if (!*prov) { snprintf(buf, n, "No version control here"); return; }
    json_t *br = json_object_get(vcs, "branch");
    const char *cur = jstr(br, "current"), *def = jstr(br, "default");
    long long adds = 0, dels = 0;
    size_t i, files = json_is_array(status) ? json_array_size(status) : 0;
    json_t *v;
    json_array_foreach(status, i, v) {
        adds += json_integer_value(json_object_get(v, "additions"));
        dels += json_integer_value(json_object_get(v, "deletions"));
    }
    char other[64] = "";
    if (*def && strcmp(def, cur)) snprintf(other, sizeof other, " (default %.40s)", def);
    char nb[48] = "";
    if (json_is_array(branches))
        snprintf(nb, sizeof nb, ", %zu branch%s", json_array_size(branches), json_array_size(branches) == 1 ? "" : "es");
    if (files)
        snprintf(buf, n, "%s, on %s%s%s; %zu changed file%s, +%lld -%lld", prov, *cur ? cur : "no branch", other, nb,
                 files, files == 1 ? "" : "s", adds, dels);
    else
        snprintf(buf, n, "%s, on %s%s%s; no changes", prov, *cur ? cur : "no branch", other, nb);
}

#endif /* OC_BLOOD */
static void money(double v, char *buf, size_t n) { snprintf(buf, n, "$%.2f", v); }

#ifndef OC_BLOOD
void oc_view_usage(const json_t *usage, char *buf, size_t n)
{
    if (!n) return;
    if (json_is_string(usage)) { snprintf(buf, n, "Usage: %s", json_string_value(usage)); return; }
    if (!usage || json_is_null(usage)) { snprintf(buf, n, "Usage: not signed in to OpenCode Console"); return; }
    oc_buf b = { 0 };
    json_t *ws = json_object_get(usage, "workspace");
    oc_buf_put(&b, "Workspace ");
    oc_buf_put(&b, *jstr(ws, "name") ? jstr(ws, "name") : jstr(ws, "id"));
    json_t *go = json_object_get(usage, "go");
    if (go) {
        static const char *const win[] = { "rolling", "weekly", "monthly" };
        oc_buf_put(&b, ". Go:");
        for (int k = 0; k < 3; k++) {
            json_t *m = json_object_get(go, win[k]);
            char t[64];
            snprintf(t, sizeof t, "%s %s %.0f%%%s", k ? "," : "", win[k], json_number_value(json_object_get(m, "percent")),
                     json_is_true(json_object_get(m, "limited")) ? " (limited)" : "");
            oc_buf_put(&b, t);
        }
    }
    size_t i;
    json_t *v;
    json_array_foreach(json_object_get(usage, "budgets"), i, v) {
        char s[24], l[24], t[96];
        money(json_number_value(json_object_get(v, "spent")), s, sizeof s);
        money(json_number_value(json_object_get(v, "limit")), l, sizeof l);
        snprintf(t, sizeof t, "%s budget %s of %s this month%s", i ? ";" : ".", s, l,
                 json_is_true(json_object_get(v, "shared")) ? " (shared)" : "");
        oc_buf_put(&b, t);
    }
    snprintf(buf, n, "%s", b.p ? b.p : "");
    oc_buf_free(&b);
}

/* ---------------------------------------------------------------- keys, worktrees, tabs */

#endif /* OC_BLOOD */
static const json_t *integration_of(const json_t *list, const char *id)
{
    size_t i;
    json_t *v;
    json_array_foreach(list, i, v) if (!strcmp(jstr(v, "id"), id)) return v;
    return NULL;
}

#ifndef OC_BLOOD
const char *oc_view_integration_credential(const json_t *integrations, const char *id)
{
    size_t i;
    json_t *c;
    json_array_foreach(json_object_get(integration_of(integrations, id), "connections"), i, c)
        if (!strcmp(jstr(c, "type"), "credential") && *jstr(c, "id")) return jstr(c, "id");
    return NULL;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_integration_takes_key(const json_t *integrations, const char *id)
{
    size_t i;
    json_t *m;
    json_array_foreach(json_object_get(integration_of(integrations, id), "methods"), i, m)
        if (!strcmp(jstr(m, "type"), "key")) return 1;
    return 0;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_integrations(const json_t *integrations, oc_view_item *items, int max)
{
    static const char *const popular[] = { "opencode-go", "opencode", "openai", "anthropic", "claude-agent",
                                           "github-copilot", "google", "openrouter", "vercel", NULL };
    int n = 0;
    for (int pass = 0; pass < 3; pass++) {
        size_t i;
        json_t *v;
        json_array_foreach(integrations, i, v) {
            const char *id = jstr(v, "id"), *name = jstr(v, "name");
            json_t *cs = json_object_get(v, "connections");
            int conn = json_array_size(cs) > 0, pop = 0;
            for (int k = 0; popular[k]; k++) if (!strcmp(popular[k], id)) pop = 1;
            if (!*id || (pass == 0) != conn || (pass == 1 && !pop) || (pass == 2 && pop)) continue;
            char how[160] = "not connected";
            json_t *c = json_array_get(cs, 0);
            if (c && !strcmp(jstr(c, "type"), "credential"))
                snprintf(how, sizeof how, "%s '%s'%s", jstr(c, "method"), jstr(c, "label"),
                         json_array_size(cs) > 1 ? ", more" : "");
            else if (c) snprintf(how, sizeof how, "env %s", jstr(c, "name"));
            char label[200];
            snprintf(label, sizeof label, "%s (%s): %s", *name ? name : id, id, how);
            n = put_item(items, n, max, id, label);
        }
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
int oc_view_worktrees(const json_t *worktrees, oc_view_item *items, int max)
{
    int n = 0;
    size_t i;
    json_t *v;
    json_array_foreach(worktrees, i, v) {
        const char *d = jstr(v, "directory");
        if (!*d) continue;
        const char *base = d;
        for (const char *c = d; *c; c++) if (*c == '/' && c[1]) base = c + 1;
        char label[200];
        snprintf(label, sizeof label, "%s  %s", base, d);
        n = put_item(items, n, max, d, label);
    }
    return n;
}

#endif /* OC_BLOOD */
#ifndef OC_BLOOD
void oc_view_tab_label(oc_store *s, const json_t *listed, const char *id, const char *untitled, int max_chars,
                       char *buf, size_t n)
{
    json_t *info = oc_store_session(s, id);
    if (!info) info = json_object_get(listed, id);
    const char *t = jstr(info, "title");
    size_t forms = 0, i;
    json_t *f;
    json_array_foreach(oc_store_forms(s, id), i, f) {
        const char *st = jstr(json_object_get(f, "state"), "status");
        if (!*st || !strcmp(st, "pending")) forms++;
    }
    const char *mark = json_array_size(oc_store_permissions(s, id)) || forms ? "! " : oc_store_running(s, id) ? "* " : "";
    if (!*t) t = untitled ? untitled : "New session";
    /* cut at a character boundary: count UTF-8 lead bytes */
    size_t end = 0;
    int chars = 0;
    while (t[end] && chars < max_chars) { end++; while ((t[end] & 0xC0) == 0x80) end++; chars++; }
    snprintf(buf, n, "%s%.*s%s", mark, (int)end, t, t[end] ? "..." : "");
}
#endif /* OC_BLOOD */
