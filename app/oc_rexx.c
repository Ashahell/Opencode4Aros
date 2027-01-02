/* oc_rexx.c - see oc_rexx.h. */
#include "oc_rexx.h"
#include "oc_view.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

const oc_rexx_cmd oc_rexx_cmds[] = {
    { "PROMPT", "TEXT/F/A" }, { "NEWSESSION", "TITLE/F" }, { "ABORT", "" },
    { "OPEN", "SESSION/A" }, { "GETSTATUS", "" }, { "LASTREPLY", "" }, { NULL, NULL },
};

static int sent(int rc) { return rc == 0 ? OC_REXX_OK : OC_REXX_ERROR; }

int oc_rexx_fits(size_t n) { return n <= (size_t)OC_REXX_MAXRESULT; }

#ifndef OC_BLOOD
int oc_rexx_run(oc_app *a, const char *name, const char *arg, oc_buf *res)
{
    if (res && res->len) { res->len = 0; if (res->p) res->p[0] = 0; }   /* a result overwrites */
    if (!name) return OC_REXX_UNKNOWN;
    const char *sel = oc_app_selected(a);
    oc_store *st = oc_core_store(oc_app_core(a));
    if (!strcasecmp(name, "PROMPT")) {
        if (!arg || !*arg) return OC_REXX_ERROR;
        return sent(oc_app_submit(a, arg));
    }
    if (!strcasecmp(name, "NEWSESSION")) return sent(oc_app_new_session(a, arg && *arg ? arg : NULL));
    if (!strcasecmp(name, "ABORT")) return *sel ? sent(oc_app_abort(a)) : OC_REXX_WARN;
    if (!strcasecmp(name, "OPEN")) {
        if (!arg || !*arg) return OC_REXX_ERROR;
        if (!oc_store_session(st, arg) && !json_object_get(oc_app_listed(a), arg)) return OC_REXX_ERROR;
        oc_app_select(a, arg);
        return OC_REXX_OK;
    }
    if (!strcasecmp(name, "GETSTATUS")) {
        if (res) {
            oc_buf_put(res, oc_app_connection(a));
            oc_buf_put(res, " ");
            oc_buf_put(res, *sel && oc_store_running(st, sel) ? "running" : "idle");
            oc_buf_put(res, " ");
            oc_buf_put(res, *sel ? sel : "none");
        }
        return OC_REXX_OK;
    }
    if (!strcasecmp(name, "LASTREPLY")) {
        if (!*sel) return OC_REXX_WARN;
        if (res) oc_view_last_reply(oc_store_messages(st, sel), res);
        return OC_REXX_OK;
    }
    return OC_REXX_UNKNOWN;
}
#endif /* OC_BLOOD */
