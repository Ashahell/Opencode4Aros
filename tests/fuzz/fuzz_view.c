/* fuzz_view.c - the views of what the server sends (oc_view.c): the input is JSON; it is given
 * as a transcript (messages), a tool, a session, a permission request, status lists and a form
 * to every view that takes such a value, whatever its shape. */
#include "oc_view.h"
#include "oc_form.h"
#include <stdint.h>
#include <string.h>

#define MAXI 16

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    json_t *j = json_loadb((const char *)d, n, JSON_DECODE_ANY, NULL);
    if (!j) return 0;
    oc_buf b = { 0 };
    char s[512], s2[64];
    oc_view_item it[MAXI];
    oc_view_transcript(j, 0, &b);
    oc_view_transcript(j, OC_VIEW_TOOLS_FULL | OC_VIEW_REASONING, &b);
    json_t *anchors = json_array();
    oc_view_transcript_tools(j, 0, j, anchors, &b);
    oc_view_anchor_at(anchors, 3);
    json_decref(anchors);
    oc_view_last_reply(j, &b);
    oc_view_pending(j, &b);
    oc_view_tool(j, 0, &b);
    oc_view_tool(j, OC_VIEW_TOOLS_FULL, &b);
    oc_buf_free(&b);
    oc_view_tool_summary(j, s, sizeof s);
    oc_view_status(j, 1, s, sizeof s);
    oc_view_status(j, 70, s2, sizeof s2);
    oc_view_permission(j, s, sizeof s);
    oc_view_mcp(j, it, MAXI);
    oc_view_providers(j, it, MAXI);
    oc_view_plugins(j, it, MAXI);
    oc_view_vcs_files(j, it, MAXI);
    oc_view_integrations(j, it, MAXI);
    oc_view_integration_credential(j, "a");
    oc_view_integration_takes_key(j, "a");
    oc_view_worktrees(j, it, MAXI);
    oc_view_vcs(j, j, j, s, sizeof s);
    oc_view_usage(j, s, sizeof s);
    oc_view_session_choice(j, s, sizeof s, s2, sizeof s2);
    oc_view_used_choice(j, j, s, sizeof s, s2, sizeof s2);
    json_t *def = oc_form_defaults(j);
    if (def) {
        oc_form_shown(j, def, 0);
        oc_form_check(j, def, s, sizeof s);
        json_t *r = oc_form_reply(j, def);
        json_decref(r);
        json_decref(def);
    }
    int empty;
    json_t *p = oc_form_parse(j, "12", &empty); json_decref(p);
    p = oc_form_parse(j, "a, b", &empty); json_decref(p);
    json_decref(j);
    return 0;
}
