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

int oc_rexx_run(oc_app *a, const char *name, const char *arg, char *res, size_t n)
{
    if (n) *res = 0;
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
        if (n) snprintf(res, n, "%s %s %s", oc_app_connection(a), *sel && oc_store_running(st, sel) ? "running" : "idle",
                        *sel ? sel : "none");
        return OC_REXX_OK;
    }
    if (!strcasecmp(name, "LASTREPLY")) {
        if (!*sel) return OC_REXX_WARN;
        oc_buf b = { 0 };
        oc_view_last_reply(oc_store_messages(st, sel), &b);
        if (n) snprintf(res, n, "%s", b.p ? b.p : "");
        oc_buf_free(&b);
        return OC_REXX_OK;
    }
    return OC_REXX_UNKNOWN;
}
