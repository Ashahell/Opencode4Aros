/* oc_local.c - see oc_local.h */
#include "oc_local.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <proto/dos.h>
#define DIR_KEEP "ENVARC:OpenCode"
#define DIR_LIVE "ENV:OpenCode"
#else
#include <sys/stat.h>
#endif

static char path_buf[512];

const char *oc_local_path(void)
{
#ifdef __AROS__
    snprintf(path_buf, sizeof path_buf, "%s/client.json", DIR_KEEP);
#else
    const char *d = getenv("OC_LOCAL_DIR"), *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (d && *d) snprintf(path_buf, sizeof path_buf, "%s/client.json", d);
    else if (x && *x) snprintf(path_buf, sizeof path_buf, "%s/opencode-aros/client.json", x);
    else snprintf(path_buf, sizeof path_buf, "%s/.config/opencode-aros/client.json", h ? h : ".");
#endif
    return path_buf;
}

json_t *oc_local_load(void)
{
    json_t *doc = json_load_file(oc_local_path(), 0, NULL);
    if (!json_is_object(doc)) { json_decref(doc); doc = json_object(); }
    if (!json_is_array(json_object_get(doc, "servers"))) json_object_set_new(doc, "servers", json_array());
    return doc;
}

static void make_dir_of(const char *file)
{
    char d[512]; snprintf(d, sizeof d, "%s", file);
    char *slash = strrchr(d, '/');
    if (!slash) return;
    *slash = 0;
#ifdef __AROS__
    BPTR l = Lock((CONST_STRPTR)d, SHARED_LOCK);
    if (l) UnLock(l); else { l = CreateDir((CONST_STRPTR)d); if (l) UnLock(l); }
#else
    for (char *p = d + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(d, 0700); *p = '/'; }
    mkdir(d, 0700);
#endif
}

static int write_atomic(const char *path, const char *text)
{
    char tmp[600]; snprintf(tmp, sizeof tmp, "%s.new", path);
    make_dir_of(path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    size_t n = strlen(text);
    int ok = fwrite(text, 1, n, f) == n;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp); return -1; }
#ifdef __AROS__
    DeleteFile((CONST_STRPTR)path);                  /* Rename() does not replace */
    if (!Rename((CONST_STRPTR)tmp, (CONST_STRPTR)path)) return -1;
#else
    chmod(tmp, 0600);
    if (rename(tmp, path)) return -1;
#endif
    return 0;
}

int oc_local_save(json_t *doc)
{
    char *text = json_dumps(doc, JSON_INDENT(2) | JSON_SORT_KEYS);
    if (!text) return -1;
    int rc = write_atomic(oc_local_path(), text);
#ifdef __AROS__
    if (!rc) write_atomic(DIR_LIVE "/client.json", text);   /* ENV: mirrors ENVARC: */
#endif
    free(text);
    return rc;
}

json_t *oc_local_server(json_t *doc, const char *name)
{
    size_t i; json_t *s;
    json_array_foreach(json_object_get(doc, "servers"), i, s)
        if (name && !strcmp(json_string_value(json_object_get(s, "name")) ? json_string_value(json_object_get(s, "name")) : "", name)) return s;
    return NULL;
}

#ifndef OC_BLOOD
void oc_local_set_server(json_t *doc, const char *name, const char *base, const char *user, const char *password)
{
    json_t *s = json_pack("{s:s,s:s,s:s}", "name", name, "base", base, "user", user ? user : "opencode");
    if (!s) return;
    if (password) json_object_set_new(s, "password", json_string(password));
    json_t *arr = json_object_get(doc, "servers"), *old;
    size_t i;
    json_array_foreach(arr, i, old)
        if (json_string_value(json_object_get(old, "name")) && !strcmp(json_string_value(json_object_get(old, "name")), name)) {
            json_array_set_new(arr, i, s);
            return;
        }
    json_array_append_new(arr, s);
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
const char *oc_local_pick(json_t *doc, const char *base, const char *kind)
{
    const char *v = json_string_value(json_object_get(json_object_get(json_object_get(doc, "picks"), base ? base : ""), kind));
    return v ? v : "";
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
void oc_local_set_pick(json_t *doc, const char *base, const char *kind, const char *value)
{
    if (!doc || !base || !kind || !value) return;
    json_t *p = json_object_get(doc, "picks");
    if (!json_is_object(p)) { p = json_object(); json_object_set_new(doc, "picks", p); }
    json_t *b = json_object_get(p, base);
    if (!json_is_object(b)) { b = json_object(); json_object_set_new(p, base, b); }
    json_object_set_new(b, kind, json_string(value));
}
#endif /* OC_BLOOD */

#ifndef OC_BLOOD
int oc_local_remove_server(json_t *doc, const char *name)
{
    json_t *arr = json_object_get(doc, "servers"), *s;
    size_t i;
    json_array_foreach(arr, i, s)
        if (json_string_value(json_object_get(s, "name")) && !strcmp(json_string_value(json_object_get(s, "name")), name)) {
            json_array_remove(arr, i);
            return 1;
        }
    return 0;
}
#endif /* OC_BLOOD */
