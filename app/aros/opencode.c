/* opencode.c - OpenCode for AROS, the Zune desktop (Phase 3).
 *
 *   OpenCode [URL] [PASSWORD=pw] [SECS=n] [PROMPT=text] [SAVE]
 *
 * With no URL it uses the first saved server (ENVARC:OpenCode/client.json) or asks in the
 * connect window. SAVE stores a working URL and password as the default server. SECS ends
 * the program after n seconds and PROMPT sends one prompt once connected (for unattended
 * tests); both print a summary line.
 *
 * Main window: sessions on the left; transcript, permission bar, composer and status on the
 * right. The network runs on its own task (oc_net); it signals this task, which folds the
 * news into the store (oc_app_pump) and redraws what changed. */
#include <exec/types.h>
#include <libraries/mui.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oc_app.h"
#include "oc_view.h"
#include "cs.h"
#include "transcript.h"

#define VERSION "0.3.1"
static const char vers[] __attribute__((used)) = "$VER: OpenCode " VERSION " (03.12.2026)";

enum { ID_CONNECT = 1, ID_SELECT, ID_NEW, ID_SEND, ID_ABORT, ID_ONCE, ID_ALWAYS, ID_REJECT, ID_TOOLS,
       ID_PROJECT, ID_AGENT, ID_MODEL, ID_CMD, ID_HIST, ID_SRV };

#define MAX_ROWS 200
#define MAX_ITEMS 96
#define HISTORY_MAX 50

/* A pop-up list: a Text showing the choice, a button, and a list of items. */
typedef struct pick {
    Object *pop, *text, *list;
    oc_view_item items[MAX_ITEMS];
    int n;                       /* entries in the list (items used) */
    int lead;                    /* entries before items[0] ("All projects") */
} pick;

static struct {
    Object *app, *cwin, *curl, *cpw, *csave, *cmsg, *cbtn;
    Object *win, *list, *tr, *prop, *input, *status, *notice, *permgrp, *permtext, *tools;
    struct MUI_CustomClass *trc;
    oc_app *oc;
    char *ids[MAX_ROWS];
    int nids;
    char perm_id[96];
    pick pproj, pagent, pmodel, pcmd, phist, psrv;
    json_t *local;
    unsigned flags;
    BYTE sigbit;
    /* summary for SECS runs */
    int rows_max, transcript_sets, prompt_sent, prompt_seen, reply_seen, notices, agents_max, models_max, commands_max, projects_max;
} G;

/* ---------------------------------------------------------------- small helpers */

static void set_text_utf8(Object *o, const char *utf8)
{
    char *l = cs_to_local(utf8 ? utf8 : "", -1);
    set(o, MUIA_Text_Contents, (IPTR)(l ? l : ""));
    free(l);
}

static oc_store *store(void) { return oc_core_store(oc_app_core(G.oc)); }

static Object *checkmark(BOOL on)
{
    return ImageObject, ImageButtonFrame, MUIA_InputMode, MUIV_InputMode_Toggle, MUIA_Image_Spec, MUII_CheckMark,
        MUIA_Image_FreeVert, TRUE, MUIA_Selected, on, MUIA_Background, MUII_ButtonBack, MUIA_ShowSelState, FALSE,
        MUIA_CycleChain, 1, End;
}

static Object *make_pick(pick *p, ULONG id, const char *initial)
{
    p->pop = PopobjectObject,
        MUIA_Popstring_String, (IPTR)(p->text = TextObject, TextFrame, MUIA_Background, MUII_TextBack,
            MUIA_Text_Contents, (IPTR)initial, End),
        MUIA_Popstring_Button, (IPTR)PopButton(MUII_PopUp),
        MUIA_Popobject_Object, (IPTR)(ListviewObject,
            MUIA_Listview_List, (IPTR)(p->list = ListObject, InputListFrame,
                MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
        End),
    End;
    return p->pop;
}

/* the Listview is the list's parent: notify on it for double clicks */
static void wire_pick(pick *p, ULONG id)
{
    Object *lv = (Object *)XGET(p->list, MUIA_Parent);
    if (!lv) return;
    DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, id);
    DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)p->pop, 2, MUIM_Popstring_Close, TRUE);
}

static void pick_fill(pick *p, const char *lead)
{
    set(p->list, MUIA_List_Quiet, TRUE);
    DoMethod(p->list, MUIM_List_Clear);
    p->lead = 0;
    if (lead) { DoMethod(p->list, MUIM_List_InsertSingle, (IPTR)lead, MUIV_List_Insert_Bottom); p->lead = 1; }
    for (int i = 0; i < p->n; i++) {
        char *l = cs_to_local(p->items[i].label, -1);
        DoMethod(p->list, MUIM_List_InsertSingle, (IPTR)(l ? l : "?"), MUIV_List_Insert_Bottom);
        free(l);
    }
    set(p->list, MUIA_List_Quiet, FALSE);
}

/* the chosen item, or NULL (also for the lead entry) */
static oc_view_item *pick_active(pick *p)
{
    LONG a = XGET(p->list, MUIA_List_Active);
    a -= p->lead;
    return a >= 0 && a < p->n ? &p->items[a] : NULL;
}

static void pick_show(pick *p, const char *id, const char *fallback)
{
    for (int i = 0; i < p->n; i++)
        if (!strcmp(p->items[i].id, id)) { set_text_utf8(p->text, p->items[i].label); return; }
    set_text_utf8(p->text, *id ? id : fallback);
}

/* ---------------------------------------------------------------- refresh */

static void refresh_choice(void)
{
    char agent[64] = "", model[160] = "";
    const char *sel = oc_app_selected(G.oc);
    json_t *s = *sel ? oc_store_session(store(), sel) : NULL;
    if (s) oc_view_session_choice(s, agent, sizeof agent, model, sizeof model);
    pick_show(&G.pagent, agent, "default agent");
    pick_show(&G.pmodel, model, "default model");
}

static void refresh_catalog(void)
{
    int n;
    n = oc_view_projects(store(), G.pproj.items, MAX_ITEMS);
    G.pproj.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    if (n > G.projects_max) G.projects_max = n;
    pick_fill(&G.pproj, "All projects");
    n = oc_view_agents(store(), G.pagent.items, MAX_ITEMS);
    G.pagent.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    if (n > G.agents_max) G.agents_max = n;
    pick_fill(&G.pagent, NULL);
    n = oc_view_models(store(), G.pmodel.items, MAX_ITEMS);
    G.pmodel.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    if (n > G.models_max) G.models_max = n;
    pick_fill(&G.pmodel, NULL);
    n = oc_view_commands(store(), G.pcmd.items, MAX_ITEMS);
    G.pcmd.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    if (n > G.commands_max) G.commands_max = n;
    pick_fill(&G.pcmd, NULL);
    refresh_choice();
}

static void refresh_history(void)
{
    json_t *h = json_object_get(G.local, "history");
    size_t n = json_array_size(h);
    G.phist.n = 0;
    for (size_t i = n; i-- > 0 && G.phist.n < MAX_ITEMS;) {
        const char *t = json_string_value(json_array_get(h, i));
        if (!t) continue;
        oc_view_item *it = &G.phist.items[G.phist.n++];
        snprintf(it->id, sizeof it->id, "%zu", i);
        snprintf(it->label, sizeof it->label, "%s", t);
        for (char *c = it->label; *c; c++) if (*c == '\n') *c = ' ';
    }
    pick_fill(&G.phist, NULL);
}

static void refresh_rows(void)
{
    oc_view_row rows[MAX_ROWS];
    const char *proj = oc_app_project(G.oc);
    int n = oc_view_rows(store(), oc_app_listed(G.oc), *proj ? proj : NULL, rows, MAX_ROWS);
    if (n > MAX_ROWS) n = MAX_ROWS;
    if (n > G.rows_max) G.rows_max = n;
    for (int i = 0; i < G.nids; i++) free(G.ids[i]);
    G.nids = 0;
    set(G.list, MUIA_List_Quiet, TRUE);
    DoMethod(G.list, MUIM_List_Clear);
    LONG active = MUIV_List_Active_Off;
    const char *sel = oc_app_selected(G.oc);
    for (int i = 0; i < n; i++) {
        char line[200];
        snprintf(line, sizeof line, "%s%s", rows[i].running ? "\033b" : "", rows[i].title);
        char *l = cs_to_local(line, -1);
        DoMethod(G.list, MUIM_List_InsertSingle, (IPTR)(l ? l : "?"), MUIV_List_Insert_Bottom);
        free(l);
        G.ids[G.nids++] = strdup(rows[i].id);
        if (*sel && !strcmp(sel, rows[i].id)) active = i;
    }
    nnset(G.list, MUIA_List_Active, active);
    set(G.list, MUIA_List_Quiet, FALSE);
}

static void refresh_transcript(void)
{
    oc_buf b = { 0 };
    const char *sel = oc_app_selected(G.oc);
    json_t *m = *sel ? oc_store_messages(store(), sel) : NULL;
    if (m) oc_view_transcript(m, G.flags, &b);
    else if (*sel) oc_buf_put(&b, "Loading...\n");
    else oc_buf_put(&b, "# OpenCode\n\nPick a session on the left, or type a prompt below to start one.\n");
    DoMethod(G.tr, MUIM_Transcript_Set, (IPTR)b.p, (IPTR)b.len);
    G.transcript_sets++;
    if (b.p && strstr(b.p, "## You\n\n") && G.prompt_sent) G.prompt_seen = 1;
    /* a model reply: an assistant text item after the prompt */
    size_t i;
    json_t *msg;
    if (G.prompt_seen) json_array_foreach(m, i, msg) {
        size_t k;
        json_t *c;
        json_array_foreach(json_object_get(msg, "content"), k, c)
            if (!strcmp(json_string_value(json_object_get(c, "type")) ?: "", "text") &&
                *(json_string_value(json_object_get(c, "text")) ?: "")) G.reply_seen = 1;
    }
    oc_buf_free(&b);
}

static void refresh_status(void)
{
    char line[256], st[96] = "";
    const char *sel = oc_app_selected(G.oc);
    json_t *s = *sel ? oc_store_session(store(), sel) : NULL;
    if (s) oc_view_status(s, oc_store_running(store(), sel), st, sizeof st);
    int busy = oc_app_busy(G.oc);
    snprintf(line, sizeof line, "%s%s%s%s", oc_app_connection(G.oc), busy ? ", sending" : "", *st ? "  |  " : "", st);
    set_text_utf8(G.status, line);
}

static void refresh_perms(void)
{
    const char *sel = oc_app_selected(G.oc);
    json_t *p = *sel ? oc_store_permissions(store(), sel) : NULL;
    json_t *first = json_array_get(p, 0);
    if (!first) { G.perm_id[0] = 0; set(G.permgrp, MUIA_ShowMe, FALSE); return; }
    char line[300], text[260];
    oc_view_permission(first, text, sizeof text);
    size_t more = json_array_size(p) - 1;
    if (more) snprintf(line, sizeof line, "Allow %s  (+%u more)", text, (unsigned)more);
    else snprintf(line, sizeof line, "Allow %s ?", text);
    set_text_utf8(G.permtext, line);
    snprintf(G.perm_id, sizeof G.perm_id, "%s", json_string_value(json_object_get(first, "id")) ?: "");
    set(G.permgrp, MUIA_ShowMe, TRUE);
}

static void pump(void)
{
    unsigned w = oc_app_pump(G.oc);
    if (w & OC_APP_ROWS) refresh_rows();
    else if (w & OC_APP_SELECTED) refresh_rows();
    if (w & OC_APP_TRANSCRIPT) refresh_transcript();
    if (w & OC_APP_PERMS) refresh_perms();
    if (w & (OC_APP_STATUS | OC_APP_ROWS | OC_APP_TRANSCRIPT)) refresh_status();
    if (w & OC_APP_CATALOG) refresh_catalog();
    else if (w & (OC_APP_SELECTED | OC_APP_STATUS)) refresh_choice();
    if (w & OC_APP_NOTICE) { set_text_utf8(G.notice, oc_app_notice(G.oc)); G.notices++; }
}

/* ---------------------------------------------------------------- windows */

static Object *make_connect_window(const char *url)
{
    return WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode - connect",
        MUIA_Window_ID, MAKE_ID('O','C','C','N'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(ColGroup(2),
                Child, (IPTR)Label2("Saved"),
                Child, (IPTR)make_pick(&G.psrv, ID_SRV, "(none)"),
                Child, (IPTR)Label2("Server"),
                Child, (IPTR)(G.curl = StringObject, StringFrame, MUIA_String_Contents, (IPTR)(url ? url : "http://"),
                    MUIA_String_MaxLen, 256, MUIA_CycleChain, 1, End),
                Child, (IPTR)Label2("Password"),
                Child, (IPTR)(G.cpw = StringObject, StringFrame, MUIA_String_Secret, TRUE, MUIA_String_MaxLen, 256,
                    MUIA_CycleChain, 1, End),
                Child, (IPTR)Label1("Remember"),
                Child, (IPTR)(HGroup, Child, (IPTR)(G.csave = checkmark(TRUE)), Child, (IPTR)HSpace(0), End),
            End),
            Child, (IPTR)(G.cmsg = TextObject, MUIA_Text_Contents, (IPTR)"", End),
            Child, (IPTR)(HGroup, Child, (IPTR)HSpace(0),
                Child, (IPTR)(G.cbtn = SimpleButton("_Connect")), End),
        End),
    End;
}

static Object *make_main_window(void)
{
    Object *bnew, *bsend, *babort, *bonce, *balways, *breject;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode",
        MUIA_Window_ID, MAKE_ID('O','C','M','N'),
        WindowContents, (IPTR)(HGroup,
            Child, (IPTR)(VGroup, MUIA_HorizWeight, 30,
                Child, (IPTR)make_pick(&G.pproj, ID_PROJECT, "All projects"),
                Child, (IPTR)(ListviewObject, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.list = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)(bnew = SimpleButton("_New session")),
            End),
            Child, (IPTR)BalanceObject, End,
            Child, (IPTR)(VGroup, MUIA_HorizWeight, 100,
                Child, (IPTR)(HGroup, MUIA_Group_Spacing, 0,
                    Child, (IPTR)(G.tr = NewObject(G.trc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text,
                        MUIA_FillArea, FALSE, TAG_DONE)),
                    Child, (IPTR)(G.prop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                End),
                Child, (IPTR)(G.permgrp = HGroup, MUIA_ShowMe, FALSE, GroupFrame,
                    Child, (IPTR)(G.permtext = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(bonce = SimpleButton("_Once")),
                    Child, (IPTR)(balways = SimpleButton("Al_ways")),
                    Child, (IPTR)(breject = SimpleButton("_Reject")),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)Label1("Agent"),
                    Child, (IPTR)make_pick(&G.pagent, ID_AGENT, "default agent"),
                    Child, (IPTR)Label1("Model"),
                    Child, (IPTR)make_pick(&G.pmodel, ID_MODEL, "default model"),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)(G.input = StringObject, StringFrame, MUIA_String_MaxLen, 4096,
                        MUIA_CycleChain, 1, End),
                    Child, (IPTR)(HGroup, MUIA_HorizWeight, 0,
                        Child, (IPTR)make_pick(&G.pcmd, ID_CMD, "/"),
                    End),
                    Child, (IPTR)(HGroup, MUIA_HorizWeight, 0,
                        Child, (IPTR)make_pick(&G.phist, ID_HIST, "History"),
                    End),
                    Child, (IPTR)(bsend = SimpleButton("_Send")),
                    Child, (IPTR)(babort = SimpleButton("_Abort")),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)(G.status = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(G.tools = checkmark(FALSE)),
                    Child, (IPTR)Label1("Full output"),
                End),
                Child, (IPTR)(G.notice = TextObject, MUIA_Text_Contents, (IPTR)"", End),
            End),
        End),
    End;
    if (!w) return NULL;
    DoMethod(G.tr, MUIM_Transcript_SetProp, (IPTR)G.prop);
    wire_pick(&G.pproj, ID_PROJECT);
    wire_pick(&G.pagent, ID_AGENT);
    wire_pick(&G.pmodel, ID_MODEL);
    wire_pick(&G.pcmd, ID_CMD);
    wire_pick(&G.phist, ID_HIST);
    DoMethod(G.prop, MUIM_Notify, MUIA_Prop_First, MUIV_EveryTime, (IPTR)G.tr, 2,
             MUIM_Transcript_ScrollTo, MUIV_TriggerValue);
    DoMethod(G.list, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SELECT);
    DoMethod(bnew, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_NEW);
    DoMethod(bsend, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SEND);
    DoMethod(G.input, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SEND);
    DoMethod(babort, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_ABORT);
    DoMethod(bonce, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_ONCE);
    DoMethod(balways, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_ALWAYS);
    DoMethod(breject, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_REJECT);
    DoMethod(G.tools, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_TOOLS);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2,
             MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    set(w, MUIA_Window_ActiveObject, (IPTR)G.input);
    return w;
}

/* ---------------------------------------------------------------- connect */

static int start(const char *url, const char *pw)
{
    oc_core_cfg cfg = { .base = url, .password = pw && *pw ? pw : NULL };
    G.oc = oc_app_new(&cfg);
    if (!G.oc) return -1;
    oc_events_signal(oc_app_core(G.oc), FindTask(NULL), G.sigbit);
    if (oc_app_connect(G.oc)) { oc_app_free(G.oc); G.oc = NULL; return -1; }
    return 0;
}

/* url and pw may point into G.local: copy them before the document changes */
static void remember(const char *url, const char *pw)
{
    char *u = strdup(url), *p = strdup(pw ? pw : "");
    if (u && p) {
        oc_local_set_server(G.local, "default", u, "opencode", p);
        if (oc_local_save(G.local)) printf("OpenCode: could not save %s\n", oc_local_path());
    }
    free(u); free(p);
}

static void fill_servers(void)
{
    json_t *list = json_object_get(G.local, "servers");
    size_t i;
    json_t *sv;
    G.psrv.n = 0;
    json_array_foreach(list, i, sv) {
        if (G.psrv.n >= MAX_ITEMS) break;
        oc_view_item *it = &G.psrv.items[G.psrv.n++];
        const char *name = json_string_value(json_object_get(sv, "name"));
        const char *base = json_string_value(json_object_get(sv, "base"));
        snprintf(it->id, sizeof it->id, "%s", name ? name : "");
        snprintf(it->label, sizeof it->label, "%s  %s", name ? name : "", base ? base : "");
    }
    pick_fill(&G.psrv, NULL);
}

static void use_server(void)
{
    oc_view_item *it = pick_active(&G.psrv);
    json_t *sv = it ? oc_local_server(G.local, it->id) : NULL;
    if (!sv) return;
    const char *b = json_string_value(json_object_get(sv, "base")), *p = json_string_value(json_object_get(sv, "password"));
    set(G.curl, MUIA_String_Contents, (IPTR)(b ? b : ""));
    set(G.cpw, MUIA_String_Contents, (IPTR)(p ? p : ""));
    set_text_utf8(G.psrv.text, it->label);
}

/* ---------------------------------------------------------------- main */

static void act(ULONG id)
{
    switch (id) {
    case ID_SELECT: {
        LONG a = XGET(G.list, MUIA_List_Active);
        oc_app_select(G.oc, a >= 0 && a < G.nids ? G.ids[a] : NULL);
        break;
    }
    case ID_NEW: oc_app_new_session(G.oc, NULL); break;
    case ID_SEND: {
        const char *t = (const char *)XGET(G.input, MUIA_String_Contents);
        if (!t || !*t) break;
        char *u = cs_to_utf8(t);
        if (u && oc_app_submit(G.oc, u) == 0) {
            set(G.input, MUIA_String_Contents, (IPTR)"");
            G.prompt_sent = 1;
            oc_view_history_push(G.local, u, HISTORY_MAX);
            oc_local_save(G.local);
            refresh_history();
        }
        free(u);
        break;
    }
    case ID_PROJECT: {
        oc_view_item *it = pick_active(&G.pproj);
        oc_app_set_project(G.oc, it ? it->id : NULL);
        set_text_utf8(G.pproj.text, it ? it->label : "All projects");
        break;
    }
    case ID_AGENT: {
        oc_view_item *it = pick_active(&G.pagent);
        if (it && oc_app_set_agent(G.oc, it->id) == 0) set_text_utf8(G.pagent.text, it->label);
        break;
    }
    case ID_MODEL: {
        oc_view_item *it = pick_active(&G.pmodel);
        if (it && oc_app_set_model(G.oc, it->id) == 0) set_text_utf8(G.pmodel.text, it->label);
        break;
    }
    case ID_CMD: {
        oc_view_item *it = pick_active(&G.pcmd);
        if (!it) break;
        char line[200];
        snprintf(line, sizeof line, "/%s ", it->id);
        char *l = cs_to_local(line, -1);
        set(G.input, MUIA_String_Contents, (IPTR)(l ? l : ""));
        free(l);
        set(G.win, MUIA_Window_ActiveObject, (IPTR)G.input);
        break;
    }
    case ID_HIST: {
        oc_view_item *it = pick_active(&G.phist);
        if (!it) break;
        json_t *h = json_object_get(G.local, "history");
        const char *t = json_string_value(json_array_get(h, (size_t)atol(it->id)));
        char *l = cs_to_local(t ? t : "", -1);
        set(G.input, MUIA_String_Contents, (IPTR)(l ? l : ""));
        free(l);
        set(G.win, MUIA_Window_ActiveObject, (IPTR)G.input);
        break;
    }
    case ID_ABORT: oc_app_abort(G.oc); break;
    case ID_ONCE: case ID_ALWAYS: case ID_REJECT:
        if (*G.perm_id) oc_app_permit(G.oc, G.perm_id, id == ID_ONCE ? "once" : id == ID_ALWAYS ? "always" : "reject");
        break;
    case ID_TOOLS:
        G.flags = XGET(G.tools, MUIA_Selected) ? OC_VIEW_TOOLS_FULL | OC_VIEW_REASONING : 0;
        refresh_transcript();
        break;
    }
}

static ULONG now_s(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return ds.ds_Days * 86400 + ds.ds_Minute * 60 + ds.ds_Tick / 50;
}

int main(void)
{
    IPTR args[5] = { 0 };   /* URL, PASSWORD, SECS, PROMPT, SAVE */
    struct RDArgs *rda = ReadArgs("URL,PASSWORD/K,SECS/K/N,PROMPT/K,SAVE/S", (IPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), "OpenCode"); return 10; }
    const char *url = (const char *)args[0], *pw = (const char *)args[1], *prompt = (const char *)args[3];
    LONG secs = args[2] ? *(LONG *)args[2] : 0;
    int rc = 20;
    G.local = oc_local_load();
    json_t *saved = json_array_get(json_object_get(G.local, "servers"), 0);
    if (!url && saved) {
        url = json_string_value(json_object_get(saved, "base"));
        if (!pw) pw = json_string_value(json_object_get(saved, "password"));
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    cs_open();
    G.sigbit = AllocSignal(-1);
    G.trc = Transcript_Create();
    if (G.sigbit < 0 || !G.trc) { printf("OpenCode: no signal or class\n"); goto out; }

    G.app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"OpenCode",
        MUIA_Application_Version, (IPTR)vers,
        MUIA_Application_Copyright, (IPTR)"MIT",
        MUIA_Application_Description, (IPTR)"OpenCode client for AROS",
        MUIA_Application_Base, (IPTR)"OPENCODE",
    End;
    if (!G.app) { printf("OpenCode: no application object\n"); goto out; }
    G.win = make_main_window();
    if (!G.win) { printf("OpenCode: no main window\n"); goto out; }
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.win);
    refresh_history();

    int connected = 0;
    if (url && *url && start(url, pw) == 0) {
        connected = 1;
        if (args[4]) remember(url, pw ? pw : "");
    } else {
        G.cwin = make_connect_window(url);
        if (!G.cwin) goto out;
        DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.cwin);
        wire_pick(&G.psrv, ID_SRV);
        fill_servers();
        DoMethod(G.cbtn, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_CONNECT);
        DoMethod(G.cwin, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
        DoMethod(G.cpw, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, ID_CONNECT);
        DoMethod(G.curl, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, ID_CONNECT);
        set(G.cwin, MUIA_Window_Open, TRUE);
    }
    if (connected) { set(G.win, MUIA_Window_Open, TRUE); refresh_transcript(); refresh_status(); }

    ULONG t0 = now_s(), sigs = 0;
    int prompted = 0;
    for (;;) {
        ULONG id = DoMethod(G.app, MUIM_Application_NewInput, (IPTR)&sigs);
        if (id == MUIV_Application_ReturnID_Quit) break;
        if (id == ID_SRV && G.cwin) use_server();
        else if (id == ID_CONNECT && G.cwin) {
            const char *u = (const char *)XGET(G.curl, MUIA_String_Contents);
            const char *p = (const char *)XGET(G.cpw, MUIA_String_Contents);
            if (start(u, p) == 0) {
                if (XGET(G.csave, MUIA_Selected)) remember(u, p);
                set(G.cwin, MUIA_Window_Open, FALSE);
                set(G.win, MUIA_Window_Open, TRUE);
                refresh_transcript(); refresh_status();
                connected = 1;
            } else set(G.cmsg, MUIA_Text_Contents, (IPTR)"Could not start the connection.");
        } else if (id && connected) act(id);
        if (connected && prompt && !prompted && !strcmp(oc_app_connection(G.oc), "connected")) {
            char *u = strdup(prompt);
            if (u && oc_app_submit(G.oc, u) == 0) G.prompt_sent = 1;
            free(u);
            prompted = 1;
        }
        if (secs && now_s() - t0 >= (ULONG)secs) break;
        if (sigs) {
            ULONG got = Wait(sigs | (1UL << G.sigbit) | SIGBREAKF_CTRL_C);
            if (got & SIGBREAKF_CTRL_C) break;
            if ((got & (1UL << G.sigbit)) && connected) pump();
            sigs = got & ~(1UL << G.sigbit);
        } else if (connected) pump();
    }
    rc = 0;
    if (secs) {
        LONG draws = 0, len = 0, height = 0;
        DoMethod(G.tr, MUIM_Transcript_Stats, (IPTR)&draws, (IPTR)&len, (IPTR)&height);
        int ok = connected && G.rows_max > 0 && (!prompt || G.prompt_seen) && G.agents_max > 0 && G.models_max > 0;
        printf("%s desktop: %s, %d sessions, %d projects, %d agents, %d models, %d commands, prompt %s, reply %s, "
               "transcript %ld bytes %ld px %ld draws, %d notices%s%s\n",
               ok ? "PASS" : "FAIL", connected ? oc_app_connection(G.oc) : "not connected", G.rows_max,
               G.projects_max, G.agents_max, G.models_max, G.commands_max,
               !prompt ? "not asked" : G.prompt_seen ? "shown" : "missing", G.reply_seen ? "shown" : "none", (long)len, (long)height, (long)draws,
               G.notices, G.notices ? ": " : "", G.notices ? oc_app_notice(G.oc) : "");
        rc = ok ? 0 : 5;
    }
out:
    if (G.app) MUI_DisposeObject(G.app);
    if (G.oc) oc_app_free(G.oc);
    for (int i = 0; i < G.nids; i++) free(G.ids[i]);
    Transcript_Delete(G.trc);
    if (G.sigbit >= 0) FreeSignal(G.sigbit);
    cs_close();
    curl_global_cleanup();
    json_decref(G.local);
    FreeArgs(rda);
    return rc;
}
