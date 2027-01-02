/* h2_tree.c - see h2_tree.h. The regular expressions of tree.py are matched by hand (AROS has
 * no regex library we link); each matcher names the pattern it stands for.
 * Derived from Harness² (Copyright 2026 Google LLC), Apache License 2.0. */
#include "h2_tree.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const oc_always_on[] = {
    "systemprompt.md", "guardrails.md", "LongTermMEMORY.md", "tool_descriptions/tool_guidance.md", NULL,
};

static const h2_stub oc_stubs[] = {
    { "scripts/README.md",
      "<!-- c7: deterministic helpers, run as `python3 scripts/<name>.py`. "
      "Add one by emitting scripts/<name>.py. -->\n" },
    { "sub_agents/README.md",
      "<!-- c5: delegated subagents, invoked with the `task` tool in their OWN context. "
      "Add one as sub_agents/<name>/AGENT.md with frontmatter `mode: subagent` and "
      "`description:`. -->\n" },
    { "plugin/README.md",
      "<!-- c8: OpenCode plugins. Acts INSIDE the tool loop -- the only lever that can "
      "enforce something the model cannot skip. Add one as plugin/<name>.ts. -->\n" },
    { "skills/README.md",
      "<!-- c6: reusable workflows loaded on demand via the `skill` tool. Add one as "
      "skills/<name>/SKILL.md with frontmatter `name:` matching the directory and a "
      "`description:`. -->\n" },
    { NULL, NULL },
};

const h2_surface h2_opencode_surface = {
    .name = "opencode",
    .always_on = oc_always_on,
    .always_on_max = 24000,
    .always_on_cap_reason = "every token here competes with the agent's own output budget",
    .skill_dir = "skills",
    .skill_name_must_match = 1,
    .trigger_hint = "Fix it by adding a trigger line naming `{name}` to systemprompt.md or "
                    "guardrails.md, e.g. \"When <the situation this skill handles>, load the "
                    "`{name}` skill.\"",
    .autotrigger_file = "guardrails.md",
    .trigger_line = "- When {desc}, load the `{name}` skill.\n",
    .subagent_requires_mode = 1,
    .plugin_dir = "plugin",
    .reject_empty_always_on = 0,
    .stubs = oc_stubs,
};

/* ---------------------------------------------------------------- small strings */

typedef struct sb { char *p; size_t len, cap; } sb;

static void sb_putn(sb *b, const char *s, size_t n)
{
    if (b->len + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 64;
        while (c < b->len + n + 1) c *= 2;
        char *p = realloc(b->p, c);
        if (!p) return;
        b->p = p;
        b->cap = c;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
}
static void sb_put(sb *b, const char *s) { sb_putn(b, s, strlen(s)); }
static char *sb_take(sb *b) { if (!b->p) sb_putn(b, "", 0); return b->p; }

/* str.format with {name} and {desc} */
static char *fill(const char *tpl, const char *name, const char *desc)
{
    sb b = { 0 };
    for (const char *p = tpl; *p;) {
        if (!strncmp(p, "{name}", 6)) { sb_put(&b, name); p += 6; }
        else if (desc && !strncmp(p, "{desc}", 6)) { sb_put(&b, desc); p += 6; }
        else sb_putn(&b, p++, 1);
    }
    return sb_take(&b);
}

#ifndef OC_BLOOD
long h2_chars(const char *s)
{
    long n = 0;
    for (; s && *s; s++) n += ((unsigned char)*s & 0xC0) != 0x80;
    return n;
}

#endif /* OC_BLOOD */

/* the first 600 characters, as tree.py's [:600] */
static char *head600(const char *s)
{
    size_t i = 0;
    long c = 0;
    while (s[i]) {
        if (((unsigned char)s[i] & 0xC0) != 0x80 && c++ == 600) break;
        i++;
    }
    char *o = malloc(i + 1);
    if (o) { memcpy(o, s, i); o[i] = 0; }
    return o;
}

static int is_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
static int is_word(unsigned char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }

static const char *tstr(const json_t *tree, const char *rel)
{
    const char *v = json_string_value(json_object_get(tree, rel));
    return v ? v : "";
}

/* sorted keys of an object, as a json array */
static int cmp_str(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static json_t *sorted_array(const char **v, size_t n)
{
    qsort(v, n, sizeof *v, cmp_str);
    json_t *a = json_array();
    for (size_t i = 0; i < n; i++)
        if (!i || strcmp(v[i], v[i - 1])) json_array_append_new(a, json_string(v[i]));
    return a;
}

/* ---------------------------------------------------------------- the surface patterns */

/* _NAME = [a-z0-9][a-z0-9_\-]* over s[0..n) */
static int is_name(const char *s, size_t n)
{
    if (!n || !((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9'))) return 0;
    for (size_t i = 1; i < n; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-')) return 0;
    return 1;
}

/* "<prefix>/" NAME "<suffix>" in full; the name's span in *ns, *nl */
static int name_between(const char *rel, const char *prefix, const char *suffix, const char **ns, size_t *nl)
{
    size_t pl = strlen(prefix), sl = strlen(suffix), rl = strlen(rel);
    if (rl <= pl + 1 + sl || strncmp(rel, prefix, pl) || rel[pl] != '/' || strcmp(rel + rl - sl, suffix)) return 0;
    const char *s = rel + pl + 1;
    size_t n = rl - pl - 1 - sl;
    if (!is_name(s, n)) return 0;
    if (ns) { *ns = s; *nl = n; }
    return 1;
}

/* skill: {sd}/(NAME)/SKILL.md */
static int m_skill(const h2_surface *s, const char *rel, const char **ns, size_t *nl)
{
    return name_between(rel, s->skill_dir, "/SKILL.md", ns, nl);
}

/* skill_script: {sd}/NAME/scripts/[A-Za-z0-9_.\-]+ */
static int m_skill_script(const h2_surface *s, const char *rel)
{
    size_t sl = strlen(s->skill_dir);
    if (strncmp(rel, s->skill_dir, sl) || rel[sl] != '/') return 0;
    const char *n = rel + sl + 1, *e = strchr(n, '/');
    if (!e || !is_name(n, (size_t)(e - n)) || strncmp(e, "/scripts/", 9)) return 0;
    const char *f = e + 9;
    if (!*f) return 0;
    for (; *f; f++)
        if (!((*f >= 'a' && *f <= 'z') || (*f >= 'A' && *f <= 'Z') || (*f >= '0' && *f <= '9') || *f == '_' || *f == '.' || *f == '-'))
            return 0;
    return 1;
}

/* subagent: sub_agents/(NAME)/AGENT.md */
static int m_subagent(const char *rel, const char **ns, size_t *nl)
{
    return name_between(rel, "sub_agents", "/AGENT.md", ns, nl);
}

/* script: scripts/[a-z0-9_][a-z0-9_]*\.py */
static int m_script(const char *rel)
{
    if (strncmp(rel, "scripts/", 8)) return 0;
    const char *f = rel + 8;
    size_t n = strlen(f);
    if (n < 4 || strcmp(f + n - 3, ".py")) return 0;
    for (size_t i = 0; i < n - 3; i++)
        if (!((f[i] >= 'a' && f[i] <= 'z') || (f[i] >= '0' && f[i] <= '9') || f[i] == '_')) return 0;
    return 1;
}

/* plugin: {plugin_dir}/(NAME)\.ts */
static int m_plugin(const h2_surface *s, const char *rel)
{
    if (!s->plugin_dir) return 0;
    size_t pl = strlen(s->plugin_dir), rl = strlen(rel);
    if (rl <= pl + 4 || strncmp(rel, s->plugin_dir, pl) || rel[pl] != '/' || strcmp(rel + rl - 3, ".ts")) return 0;
    return is_name(rel + pl + 1, rl - pl - 4);
}

#ifndef OC_BLOOD
int h2_normalize_rel(const char *rel, char *out, size_t n)
{
    sb b = { 0 };
    /* strip(), "\\" -> "/" */
    const char *s = rel, *e = rel + strlen(rel);
    while (s < e && is_ws(*s)) s++;
    while (e > s && is_ws(e[-1])) e--;
    for (const char *p = s; p < e; p++) sb_putn(&b, *p == '\\' ? "/" : p, 1);
    char *r = sb_take(&b);
    int bad = r[0] == '/';
    for (char *p = r; !bad && *p;) {        /* ".." as a whole part */
        char *q = strchr(p, '/');
        size_t l = q ? (size_t)(q - p) : strlen(p);
        if (l == 2 && p[0] == '.' && p[1] == '.') bad = 1;
        p = q ? q + 1 : p + l;
    }
    if (bad) { free(r); return -1; }
    char *t = r;
    while (!strncmp(t, "./", 2)) t += 2;
    while (*t == '/') t++;
    size_t l = strlen(t);
    while (l && t[l - 1] == '/') l--;
    if (n) snprintf(out, n, "%.*s", (int)l, t);
    free(r);
    return 0;
}

int h2_is_allowed(const h2_surface *s, const char *rel)
{
    char r[1024];
    if (h2_normalize_rel(rel, r, sizeof r)) return 0;
    for (int i = 0; s->always_on[i]; i++) if (!strcmp(r, s->always_on[i])) return 1;
    return m_skill(s, r, NULL, NULL) || m_skill_script(s, r) || m_subagent(r, NULL, NULL) || m_script(r) || m_plugin(s, r);
}

#endif /* OC_BLOOD */

static json_t *names(const h2_surface *s, const json_t *tree, int skills)
{
    size_t n = json_object_size(tree), k = 0;
    const char **v = calloc(n + 1, sizeof *v);
    char **own = calloc(n + 1, sizeof *own);
    const char *rel;
    json_t *val;
    json_object_foreach((json_t *)tree, rel, val) {
        const char *ns;
        size_t nl;
        if (skills ? m_skill(s, rel, &ns, &nl) : m_subagent(rel, &ns, &nl)) {
            own[k] = strndup(ns, nl);
            v[k] = own[k];
            k++;
        }
    }
    json_t *a = sorted_array(v, k);
    for (size_t i = 0; i < k; i++) free(own[i]);
    free(own);
    free(v);
    return a;
}

json_t *h2_skill_names(const h2_surface *s, const json_t *tree) { return names(s, tree, 1); }
json_t *h2_subagent_names(const h2_surface *s, const json_t *tree) { return names(s, tree, 0); }

char *h2_always_on_text(const h2_surface *s, const json_t *tree)
{
    sb b = { 0 };
    for (int i = 0; s->always_on[i]; i++) {
        if (i) sb_put(&b, "\n\n");
        sb_put(&b, tstr(tree, s->always_on[i]));
    }
    return sb_take(&b);
}

/* ---------------------------------------------------------------- frontmatter (re.M) */

/* each line start of s */
#define FOR_LINES(s, p) for (const char *p = (s); p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)

/* ^key:\s*(.+)$ : the value (malloc'd) or NULL */
static char *fm_value(const char *fm, const char *key)
{
    size_t kl = strlen(key);
    FOR_LINES(fm, p) {
        if (strncmp(p, key, kl)) continue;
        const char *v = p + kl, *q = v;
        while (*q && is_ws(*q)) q++;
        if (!*q) {                       /* \s* gives back: .+ takes the last non-newline */
            while (q > v && q[-1] == '\n') q--;
            if (q == v) continue;
            q--;
        }
        const char *e = strchr(q, '\n');
        size_t n = e ? (size_t)(e - q) : strlen(q);
        return strndup(q, n);
    }
    return NULL;
}

#ifndef OC_BLOOD
char *h2_frontmatter(const char *text, const char *key)
{
    char *fm = head600(text ? text : "");
    char *v = fm ? fm_value(fm, key) : NULL;
    free(fm);
    return v;
}

#endif /* OC_BLOOD */

/* ^key:\s*\S */
static int fm_has(const char *fm, const char *key)
{
    size_t kl = strlen(key);
    FOR_LINES(fm, p) {
        if (strncmp(p, key, kl)) continue;
        const char *q = p + kl;
        while (*q && is_ws(*q)) q++;
        if (*q) return 1;
    }
    return 0;
}

/* ^key:\s*(\S+)\s*$  (word NULL: any; returns the word, malloc'd) and ^key:\s*word\s*$ */
static char *fm_word(const char *fm, const char *key, const char *word)
{
    size_t kl = strlen(key);
    FOR_LINES(fm, p) {
        if (strncmp(p, key, kl)) continue;
        const char *q = p + kl;
        while (*q && is_ws(*q)) q++;
        const char *w = q;
        while (*q && !is_ws(*q)) q++;
        if (q == w) continue;
        const char *r = q;
        while (*r && *r != '\n' && is_ws(*r)) r++;
        if (*r && *r != '\n') continue;
        if (word && ((size_t)(q - w) != strlen(word) || strncmp(w, word, q - w))) continue;
        return strndup(w, q - w);
    }
    return NULL;
}

static char *strip_desc(const char *v, const char *name)
{
    if (!v) { sb b = { 0 }; sb_put(&b, "the "); sb_put(&b, name); sb_put(&b, " workflow applies"); return sb_take(&b); }
    const char *s = v, *e = v + strlen(v);
    while (s < e && is_ws(*s)) s++;
    while (e > s && is_ws(e[-1])) e--;
    while (e > s && e[-1] == '.') e--;
    return strndup(s, e - s);
}

json_t *h2_autotrigger(const h2_surface *s, json_t *tree, long cap)
{
    if (!cap) cap = s->always_on_max;
    json_t *fixed = json_array(), *names_ = h2_skill_names(s, tree);
    char *body = h2_always_on_text(s, tree);
    size_t i;
    json_t *nv;
    json_array_foreach(names_, i, nv) {
        const char *name = json_string_value(nv);
        if (strstr(body, name)) continue;
        char rel[512];
        snprintf(rel, sizeof rel, "%s/%s/SKILL.md", s->skill_dir, name);
        char *fm = head600(tstr(tree, rel));
        char *v = fm ? fm_value(fm, "description:") : NULL;
        char *desc = strip_desc(v, name);
        char *line = fill(s->trigger_line, name, desc);
        free(fm); free(v); free(desc);
        if (h2_chars(body) + h2_chars(line) + 2 > cap) { free(line); continue; }
        const char *cur = tstr(tree, s->autotrigger_file);
        const char *ce = cur + strlen(cur);
        while (ce > cur && is_ws(ce[-1])) ce--;
        sb b = { 0 };
        if (ce > cur) { sb_putn(&b, cur, ce - cur); sb_put(&b, "\n"); }
        sb_put(&b, line);
        json_object_set_new(tree, s->autotrigger_file, json_string(sb_take(&b)));
        free(b.p);
        free(line);
        free(body);
        body = h2_always_on_text(s, tree);
        json_array_append(fixed, nv);
    }
    free(body);
    json_decref(names_);
    return fixed;
}

/* ---------------------------------------------------------------- validate */

static void err_add(sb *e, const char *m)
{
    if (e->len) sb_put(e, " | ");
    sb_put(e, m);
}

/* python3?\s+((?:{sd}/[\w\-]+/)?scripts/[\w.\-]+\.py), findall; calls f for each reference */
static void script_refs(const h2_surface *s, const char *src, void (*f)(void *, const char *, size_t), void *ctx)
{
    size_t sl = strlen(s->skill_dir);
    const char *p = src;
    while ((p = strstr(p, "python"))) {
        const char *q = p + 6;
        if (*q == '3') q++;
        const char *ws = q;
        while (*q && is_ws(*q)) q++;
        if (q == ws) { p += 6; continue; }
        /* the optional skill prefix first, then without it */
        const char *start = q, *at = NULL;
        for (int pass = 0; pass < 2 && !at; pass++) {
            const char *r = start;
            if (pass == 0) {
                if (strncmp(r, s->skill_dir, sl) || r[sl] != '/') continue;
                r += sl + 1;
                const char *w = r;
                while (is_word((unsigned char)*r) || *r == '-') r++;
                if (r == w || *r != '/') continue;
                r++;
            }
            if (strncmp(r, "scripts/", 8)) continue;
            r += 8;
            const char *w = r, *end = NULL;
            while (is_word((unsigned char)*r) || *r == '.' || *r == '-') r++;
            /* [\w.\-]+\.py backtracks to the last ".py" with at least one char before it */
            for (const char *t = r; t - 3 > w; t--)
                if (!strncmp(t - 3, ".py", 3)) { end = t; break; }
            if (end) { f(ctx, start, (size_t)(end - start)); at = end; }
        }
        p = at ? at : p + 6;
    }
}

typedef struct refctx { const h2_surface *s; const json_t *tree; const char *rel; sb *errs; } refctx;

static void check_ref(void *c, const char *ref, size_t n)
{
    refctx *x = c;
    char *r = strndup(ref, n);
    const char *base = strrchr(r, '/');
    base = base ? base + 1 : r;
    if (!strcmp(base, "read_doc.py") || !strcmp(base, "pack.py") || !strcmp(base, "unpack.py")) { free(r); return; }
    json_t *v = json_object_get(x->tree, r);
    if (!(v && (m_script(r) || m_skill_script(x->s, r)))) {
        sb m = { 0 };
        sb_put(&m, x->rel); sb_put(&m, " invokes `"); sb_put(&m, r); sb_put(&m, "` but that file is not in the harness");
        err_add(x->errs, m.p);
        free(m.p);
    }
    free(r);
}

json_t *h2_validate(const h2_surface *s, const json_t *tree, int allow_subagents, long cap, char **err)
{
    sb e = { 0 };
    char m[1024];
    if (!cap) cap = s->always_on_max;
    char *body = h2_always_on_text(s, tree);
    long chars = h2_chars(body);
    if (chars > cap) {
        snprintf(m, sizeof m, "always-on content is %ld chars, over the %ld cap; %s", chars, cap, s->always_on_cap_reason);
        err_add(&e, m);
    }
    if (s->reject_empty_always_on) {
        const char *q = body;
        while (*q && is_ws(*q)) q++;
        if (!*q) {
            snprintf(m, sizeof m, "%s is empty — it is the only always-on file on this framework, so an empty one is a "
                     "harness that does not exist", s->always_on[0]);
            err_add(&e, m);
        }
    }

    /* skills */
    json_t *skills = h2_skill_names(s, tree);
    size_t i;
    json_t *nv;
    json_array_foreach(skills, i, nv) {
        const char *name = json_string_value(nv);
        char rel[512];
        snprintf(rel, sizeof rel, "%s/%s/SKILL.md", s->skill_dir, name);
        char *fm = head600(tstr(tree, rel));
        if (!fm_has(fm, "description:")) {
            snprintf(m, sizeof m, "%s needs a `description:` in its frontmatter, or the skill is dropped SILENTLY at load", rel);
            err_add(&e, m);
        }
        char *nm = fm_word(fm, "name:", NULL);
        if (s->skill_name_must_match) {
            if (!(nm && !strcmp(nm, name))) {
                snprintf(m, sizeof m, "%s needs frontmatter `name: %s` matching its directory (a mismatch is dropped "
                         "SILENTLY at load)", rel, name);
                err_add(&e, m);
            }
        } else if (nm && strcmp(nm, name)) {
            snprintf(m, sizeof m, "%s frontmatter `name: %s` OVERRIDES the directory name at load, so every trigger line "
                     "naming `%s` stops matching; drop the `name:` line or make it `name: %s`", rel, nm, name, name);
            err_add(&e, m);
        }
        free(nm);
        free(fm);
        if (!strstr(body, name)) {
            char *hint = fill(s->trigger_hint, name, NULL);
            sb b = { 0 };
            sb_put(&b, "skill '"); sb_put(&b, name);
            sb_put(&b, "' is never named in the always-on text, so the agent will not know to invoke it — an "
                       "untriggered skill is dead weight. ");
            sb_put(&b, hint);
            err_add(&e, b.p);
            free(b.p);
            free(hint);
        }
    }

    /* sub-agents */
    json_t *subs = h2_subagent_names(s, tree);
    if (json_array_size(subs) && !allow_subagents) {
        sb b = { 0 };
        sb_put(&b, "sub_agents are not available on this deployment: [");
        json_array_foreach(subs, i, nv) { if (i) sb_put(&b, ", "); sb_put(&b, "'"); sb_put(&b, json_string_value(nv)); sb_put(&b, "'"); }
        sb_put(&b, "]");
        err_add(&e, b.p);
        free(b.p);
    }
    json_array_foreach(subs, i, nv) {
        const char *name = json_string_value(nv);
        char rel[512];
        snprintf(rel, sizeof rel, "sub_agents/%s/AGENT.md", name);
        char *fm = head600(tstr(tree, rel));
        char *mode = fm_word(fm, "mode:", "subagent");
        if (s->subagent_requires_mode && !mode) {
            snprintf(m, sizeof m, "%s needs frontmatter `mode: subagent`", rel);
            err_add(&e, m);
        }
        free(mode);
        if (!fm_has(fm, "description:")) {
            snprintf(m, sizeof m, "%s needs a `description:`", rel);
            err_add(&e, m);
        }
        free(fm);
    }

    /* scripts a skill or always-on file runs but the tree does not ship */
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)tree, rel, v) {
        int always = 0;
        for (int k = 0; s->always_on[k]; k++) always |= !strcmp(rel, s->always_on[k]);
        if (!(m_skill(s, rel, NULL, NULL) || always)) continue;
        refctx x = { s, tree, rel, &e };
        script_refs(s, json_string_value(v) ? json_string_value(v) : "", check_ref, &x);
    }

    json_t *out = NULL;
    if (e.len) {
        if (err) *err = sb_take(&e); else free(e.p);
    } else {
        long scripts = 0, plugins = 0;
        json_object_foreach((json_t *)tree, rel, v) { scripts += m_script(rel); plugins += m_plugin(s, rel); }
        out = json_pack("{s:I,s:I,s:I,s:I,s:I}", "always_on_chars", (json_int_t)chars, "n_files",
                        (json_int_t)json_object_size(tree), "skills", (json_int_t)json_array_size(skills), "sub_agents",
                        (json_int_t)json_array_size(subs), "scripts", (json_int_t)scripts);
        if (s->plugin_dir) json_object_set_new(out, "plugins", json_integer(plugins));
        if (err) *err = NULL;
        free(e.p);
    }
    json_decref(skills);
    json_decref(subs);
    free(body);
    return out;
}

/* ---------------------------------------------------------------- diff and diversity */

json_t *h2_diff_summary(const h2_surface *s, const json_t *before, const json_t *after)
{
    size_t na = json_object_size(after), nb = json_object_size(before);
    const char **add = calloc(na + 1, sizeof *add), **rem = calloc(nb + 1, sizeof *rem), **mod = calloc(na + 1, sizeof *mod);
    size_t ka = 0, kr = 0, km = 0;
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)after, rel, v) {
        json_t *o = json_object_get(before, rel);
        if (!o) add[ka++] = rel;
        else if (!json_equal(o, v)) mod[km++] = rel;
    }
    json_object_foreach((json_t *)before, rel, v) if (!json_object_get(after, rel)) rem[kr++] = rel;
    char *ta = h2_always_on_text(s, after), *tb = h2_always_on_text(s, before);
    json_t *out = json_pack("{s:o,s:o,s:o,s:I}", "added", sorted_array(add, ka), "removed", sorted_array(rem, kr),
                            "modified", sorted_array(mod, km), "always_on_char_delta", (json_int_t)(h2_chars(ta) - h2_chars(tb)));
    free(ta); free(tb); free(add); free(rem); free(mod);
    return out;
}

/* {"rel:line": true} for the non-blank lines (str.splitlines on \n, \r\n, \r) */
static json_t *line_set(const json_t *tree)
{
    json_t *set = json_object();
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)tree, rel, v) {
        const char *p = json_string_value(v);
        while (p && *p) {
            size_t n = strcspn(p, "\r\n");
            int blank = 1;
            for (size_t i = 0; i < n; i++) if (!is_ws(p[i])) blank = 0;
            if (!blank) {
                sb b = { 0 };
                sb_put(&b, rel); sb_put(&b, ":"); sb_putn(&b, p, n);
                json_object_set_new(set, b.p, json_true());
                free(b.p);
            }
            p += n;
            if (*p == '\r' && p[1] == '\n') p += 2;
            else if (*p) p++;
        }
    }
    return set;
}

json_t *h2_diversity(const json_t *trees)
{
    size_t n = json_object_size(trees);
    if (n < 2) return json_pack("{s:I,s:I,s:f}", "n", (json_int_t)n, "n_distinct", (json_int_t)n, "mean_line_jaccard", 1.0);
    const char **keys = calloc(n, sizeof *keys);
    size_t k = 0;
    const char *name;
    json_t *t;
    json_object_foreach((json_t *)trees, name, t) keys[k++] = name;
    qsort(keys, n, sizeof *keys, cmp_str);
    json_t **sets = calloc(n, sizeof *sets);
    for (size_t i = 0; i < n; i++) sets[i] = line_set(json_object_get(trees, keys[i]));
    double sum = 0;
    long pairs = 0;
    for (size_t i = 0; i < n; i++)
        for (size_t j = i + 1; j < n; j++) {
            size_t inter = 0, uni = json_object_size(sets[j]);
            const char *l;
            json_t *x;
            json_object_foreach(sets[i], l, x) { if (json_object_get(sets[j], l)) inter++; else uni++; }
            sum += uni ? (double)inter / (double)uni : 1.0;
            pairs++;
        }
    size_t distinct = 0;
    for (size_t i = 0; i < n; i++) {
        int seen = 0;
        for (size_t j = 0; j < i && !seen; j++) seen = json_equal(json_object_get(trees, keys[i]), json_object_get(trees, keys[j]));
        distinct += !seen;
    }
    for (size_t i = 0; i < n; i++) json_decref(sets[i]);
    free(sets);
    free(keys);
    double mean = sum / (double)pairs;
    mean = (double)(long long)(mean * 10000.0 + 0.5) / 10000.0;
    return json_pack("{s:I,s:I,s:f}", "n", (json_int_t)n, "n_distinct", (json_int_t)distinct, "mean_line_jaccard", mean);
}

/* ---------------------------------------------------------------- files */

static int is_stub(const h2_surface *s, const char *rel)
{
    for (int i = 0; s->stubs && s->stubs[i].rel; i++) if (!strcmp(rel, s->stubs[i].rel)) return 1;
    return 0;
}

static char *join(const char *a, const char *b)
{
    sb x = { 0 };
    sb_put(&x, a);
    if (*a && *b && a[strlen(a) - 1] != '/' && a[strlen(a) - 1] != ':') sb_put(&x, "/");
    sb_put(&x, b);
    return sb_take(&x);
}

/* invalid UTF-8 bytes become U+FFFD, as errors="replace" */
static json_t *text_value(const char *p, size_t n)
{
    sb b = { 0 };
    size_t i = 0;
    while (i < n) {
        unsigned char c = (unsigned char)p[i];
        size_t l = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        int ok = l && i + l <= n && (l == 1 || c != 0);
        for (size_t k = 1; ok && k < l; k++) ok = ((unsigned char)p[i + k] & 0xC0) == 0x80;
        if (ok && c) { sb_putn(&b, p + i, l); i += l; }
        else { sb_put(&b, "\xEF\xBF\xBD"); i++; }
    }
    json_t *v = json_stringn(sb_take(&b), b.len);
    free(b.p);
    return v ? v : json_string("");
}

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    sb b = { 0 };
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) sb_putn(&b, buf, n);
    fclose(f);
    *len = b.len;
    return sb_take(&b);
}

typedef void (*walk_fn)(void *ctx, const char *rel, const char *path);

static void walk(const char *root, const char *rel, walk_fn f, void *ctx)
{
    char *dir = *rel ? join(root, rel) : strdup(root);
    DIR *d = opendir(dir);
    if (!d) { free(dir); return; }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || !strcmp(de->d_name, "__pycache__")) continue;
        char *r = *rel ? join(rel, de->d_name) : strdup(de->d_name);
        char *p = join(root, r);
        struct stat st;
        if (!stat(p, &st)) {
            if (S_ISDIR(st.st_mode)) walk(root, r, f, ctx);
            else if (S_ISREG(st.st_mode)) f(ctx, r, p);
        }
        free(p);
        free(r);
    }
    closedir(d);
    free(dir);
}

typedef struct readctx { const h2_surface *s; json_t *tree, *rejected; } readctx;

static void read_one(void *c, const char *rel, const char *path)
{
    readctx *x = c;
    if (is_stub(x->s, rel)) return;
    if (!h2_is_allowed(x->s, rel)) {
        if (x->rejected) json_array_append_new(x->rejected, json_string(rel));
        return;
    }
    size_t n = 0;
    char *b = slurp(path, &n);
    if (b) json_object_set_new(x->tree, rel, text_value(b, n));
    free(b);
}

static int cmp_json_str(const void *a, const void *b)
{
    return strcmp(json_string_value(*(json_t *const *)a), json_string_value(*(json_t *const *)b));
}

json_t *h2_read_tree(const h2_surface *s, const char *dir, json_t *rejected)
{
    json_t *rej = rejected ? json_array() : NULL;
    readctx x = { s, json_object(), rej };
    walk(dir, "", read_one, &x);
    if (rej) {
        size_t n = json_array_size(rej);
        json_t **v = calloc(n + 1, sizeof *v);
        for (size_t i = 0; i < n; i++) v[i] = json_array_get(rej, i);
        qsort(v, n, sizeof *v, cmp_json_str);
        for (size_t i = 0; i < n; i++) json_array_append(rejected, v[i]);
        free(v);
        json_decref(rej);
    }
    return x.tree;
}

json_t *h2_tree_from_files(const h2_surface *s, const json_t *files, json_t *rejected)
{
    json_t *rej = rejected ? json_array() : NULL;
    readctx x = { s, json_object(), rej };
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)files, rel, v) {
        if (strstr(rel, "__pycache__")) {               /* the walk skips __pycache__ directories */
            int skip = 0;
            for (const char *p = rel; p && !skip; p = strchr(p, '/') ? strchr(p, '/') + 1 : NULL)
                skip = !strncmp(p, "__pycache__/", 12);
            if (skip) continue;
        }
        if (is_stub(s, rel)) continue;
        if (!h2_is_allowed(s, rel)) {
            if (rej) json_array_append_new(rej, json_string(rel));
            continue;
        }
        const char *t = json_string_value(v);
        json_object_set_new(x.tree, rel, json_string(t ? t : ""));
    }
    if (rej) {
        size_t n = json_array_size(rej);
        json_t **a = calloc(n + 1, sizeof *a);
        for (size_t i = 0; i < n; i++) a[i] = json_array_get(rej, i);
        qsort(a, n, sizeof *a, cmp_json_str);
        for (size_t i = 0; i < n; i++) json_array_append(rejected, a[i]);
        free(a);
        json_decref(rej);
    }
    return x.tree;
}

json_t *h2_tree_files(const h2_surface *s, const json_t *tree, int stubs)
{
    json_t *o = json_object();
    for (int i = 0; s->always_on[i]; i++) json_object_set_new(o, s->always_on[i], json_string(""));
    const char *rel;
    json_t *v;
    json_object_foreach((json_t *)tree, rel, v) {
        char n[1024];
        if (h2_normalize_rel(rel, n, sizeof n) == 0) json_object_set(o, n, v);
    }
    for (int i = 0; stubs && s->stubs[i].rel; i++)
        if (!json_object_get(o, s->stubs[i].rel)) json_object_set_new(o, s->stubs[i].rel, json_string(s->stubs[i].body));
    return o;
}

int h2_mkdirs(const char *path)
{
    char *p = strdup(path);
    if (!p) return -1;
    for (char *q = p + 1; *q; q++) {
        if (*q != '/') continue;
        *q = 0;
        if (q[-1] != ':' && mkdir(p, 0755) && errno != EEXIST) { free(p); return -1; }
        *q = '/';
    }
    int rc = mkdir(p, 0755) && errno != EEXIST ? -1 : 0;
    free(p);
    return rc;
}

static int write_file(const char *root, const char *rel, const char *text)
{
    char *p = join(root, rel);
    char *slash = strrchr(p, '/');
    if (slash) { *slash = 0; h2_mkdirs(p); *slash = '/'; }
    FILE *f = fopen(p, "wb");
    int rc = -1;
    if (f) { size_t n = strlen(text); rc = fwrite(text, 1, n, f) == n ? 0 : -1; if (fclose(f)) rc = -1; }
    free(p);
    return rc;
}

typedef struct delctx { const h2_surface *s; json_t *paths; } delctx;

static void collect(void *c, const char *rel, const char *path)
{
    delctx *x = c;
    if (h2_is_allowed(x->s, rel) || is_stub(x->s, rel)) json_array_append_new(x->paths, json_string(path));
}

int h2_write_tree(const h2_surface *s, const json_t *tree, const char *dir, int stubs)
{
    if (h2_mkdirs(dir)) return -1;
    delctx x = { s, json_array() };
    walk(dir, "", collect, &x);
    size_t i;
    json_t *v;
    json_array_foreach(x.paths, i, v) remove(json_string_value(v));
    json_decref(x.paths);
    int rc = 0;
    for (int k = 0; s->always_on[k]; k++) {
        if (json_object_get(tree, s->always_on[k])) continue;
        char *p = join(dir, s->always_on[k]);
        struct stat st;
        if (stat(p, &st) && write_file(dir, s->always_on[k], "")) rc = -1;
        free(p);
    }
    const char *rel;
    json_object_foreach((json_t *)tree, rel, v) {
        char r[1024];
        if (h2_normalize_rel(rel, r, sizeof r) || write_file(dir, r, json_string_value(v) ? json_string_value(v) : "")) rc = -1;
    }
    for (int k = 0; stubs && s->stubs && s->stubs[k].rel; k++) {
        char *p = join(dir, s->stubs[k].rel);
        struct stat st;
        if (stat(p, &st) && write_file(dir, s->stubs[k].rel, s->stubs[k].body)) rc = -1;
        free(p);
    }
    return rc;
}
