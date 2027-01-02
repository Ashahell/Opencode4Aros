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
#include <libraries/iffparse.h>
#include <proto/iffparse.h>
#include <rexx/storage.h>
#include <aros/asmcall.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <libraries/locale.h>
#include <proto/locale.h>
#include <libraries/application.h>
#include <proto/application.h>
#include <proto/graphics.h>
#include <dos/dostags.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oc_app.h"
#include "oc_view.h"
#include "oc_form.h"
#include "cs.h"
#include "transcript.h"
#include "diffview.h"
#include "oc_diff.h"
#include "oc_rexx.h"
#include "strings.h"

/* application.library is optional (notifications): opened by hand, never auto-opened */
struct Library *ApplicationBase;

/* ---------------------------------------------------------------- strings (locale.library) */

static struct Catalog *catalog;

/* the text of a string id in the user's language, else the built-in English */
static const char *T(long id)
{
    const char *def = id >= 1 && id <= OC_STRINGS_COUNT ? oc_strings[id - 1].text : "";
    return catalog ? (const char *)GetCatalogStr(catalog, id, (CONST_STRPTR)def) : def;
}

static void open_catalog(const char *language)
{
    struct TagItem t[] = { { OC_BuiltInLanguage, (IPTR)"english" },
                           { language ? OC_Language : TAG_IGNORE, (IPTR)language }, { TAG_DONE, 0 } };
    catalog = OpenCatalogA(NULL, (CONST_STRPTR)"OpenCode.catalog", t);
}

#include "oc_version.h"
#include "oc_update.h"
#include "oc_sys.h"
#include "update_key.h"
#define VERSION OC_APP_VERSION
static const char vers[] __attribute__((used)) = "$VER: OpenCode " VERSION " (" OC_APP_DATE ")";

enum { ID_CONNECT = 1, ID_SELECT, ID_NEW, ID_SEND, ID_ABORT, ID_ONCE, ID_ALWAYS, ID_REJECT, ID_TOOLS,
       ID_PROJECT, ID_AGENT, ID_MODEL, ID_CMD, ID_HIST, ID_SRV, ID_FIND, ID_FILE,
       ID_FORMCHANGE, ID_FORMOK, ID_FORMCANCEL, ID_TCLICK,
       ID_LOC, ID_LOCTYPE, ID_SEARCH, ID_DIFF, ID_DSRC, ID_DSIDES, ID_DFILE, ID_DREVERT, ID_DUNDO, ID_DKEEP,
       ID_DCLOSE, ID_FILES, ID_FPICK, ID_FUP, ID_FFIND, ID_FCLOSE,
       ID_STATUS, ID_SREFRESH, ID_SCONNECT, ID_SDISCONNECT, ID_SFILE, ID_SCLOSE,
       ID_COPYT, ID_COPYR, ID_POPCLOSE,
       ID_TABCLOSE, ID_TABNEXT, ID_TABPREV, ID_SETKEY, ID_KEYSAVE, ID_KEYCANCEL, ID_REMOVEKEY,
       ID_PLUGCHECK, ID_PLUGUPDATE, ID_WTCREATE, ID_WTREMOVE, ID_WTOPEN, ID_UPDATE,
       ID_TAB0 = 200 };   /* ID_TAB0 + i: the i-th tab */

#define MAX_ROWS 200
#define MAX_ITEMS 96
#define HISTORY_MAX 50

/* A pop-up list: a Text showing the choice, a button, and a list of items. */
typedef struct pick {
    Object *pop, *text, *list;
    Object *wnd;                 /* the pop-up window, once it has opened */
    oc_view_item items[MAX_ITEMS];
    int n;                       /* entries in the list (items used) */
    int lead;                    /* entries before items[0] ("All projects") */
} pick;

static struct {
    Object *app, *cwin, *curl, *cpw, *csave, *cmsg, *cbtn;
    Object *win, *list, *tr, *prop, *input, *status, *notice, *permgrp, *permtext, *tools;
    struct MUI_CustomClass *trc, *dvc;
    Object *locstr, *search;
    /* tabs */
    Object *tabrow, *tabgrp, *tabbtn[OC_APP_TABS_MAX];
    int ntabbtn;
    char tablabels[OC_APP_TABS_MAX][80];
    char tabids[OC_APP_TABS_MAX][96];
    char tabs_saved[OC_APP_TABS_MAX * 100];
    /* notifications */
    ULONG appid;
    struct MsgPort *appport;
    int alerts, notified, notify_all, alert_clicks;
    char last_alert[200];
    /* dropped files */
    int drops;
    char last_drop[200];
    /* status pages: provider keys, plugins, worktrees; the key window */
    Object *sreg, *skeys, *swt, *swtname, *kwin, *kfor, *kkey, *klabel;
    char skey_ids[MAX_ROWS][100], splug_ids[MAX_ROWS][160], swt_ids[MAX_ROWS][400];
    int nskeys, nsplug, nswt;
    char key_for[100];
    int autokey, autowt, autoplug, status_mark_plug;
    char key_result[200], wt_result[300], plug_result[100];
    /* diff window */
    Object *dwin, *dfiles, *dview, *dprop, *dsrc, *dsides, *dstatus;
    /* files window */
    Object *fwin, *fpath, *flist, *fview, *fprop, *ffind, *fname;
    char *fent[MAX_ROWS];          /* path per row of flist; a trailing '/' marks a folder */
    int nfent, ffind_pending;
    /* unattended checks */
    int diff_files, diff_rows, diff_answers, file_rows, file_entries, revert_seen;
    long file_bytes;
    int autodiff, autorevert, autofile;
    /* status window */
    Object *swin, *svcs, *smcp, *sfiles, *sprov, *splug, *susage;
    char smcp_ids[MAX_ROWS][100];
    int nsmcp, status_answers, autostatus, automcp;
    int s_mcp, s_prov, s_plug, s_files;
    char mcp_before[40], mcp_after[40], mcp_name[100];
    int mcp_mark;
    int rexx_calls, copies;
    char model_shown[200];
    char base[512];              /* the server this window talks to (picks are saved per server) */
    pick ploc;
    oc_app *oc;
    char *ids[MAX_ROWS];
    int nids;
    char perm_id[96];
    pick pproj, pagent, pmodel, pcmd, phist, psrv, pfile;
    Object *cpair;
    int forms_shown, forms_answered, files_found, autoform, autofind;
    json_t *local;
    unsigned flags;
    json_t *toggled;             /* tool id -> true: shown the other way from Full output */
    json_t *anchors;             /* [first, end, tool id] per card of the shown transcript */
    int toggles, autotoggle;     /* cards toggled; TOGGLE asked */
    long toggle_before, toggle_after;
    BYTE sigbit;
    /* summary for SECS runs */
    int rows_max, transcript_sets, prompt_sent, prompt_seen, reply_seen, notices, agents_max, models_max, commands_max, projects_max;
} G;

/* ---------------------------------------------------------------- small helpers */

#ifdef OC_BLOOD
/* The @word rule is in Blood under OC_BLOOD (blood/bg.blood +
 * glue_gui.c); the MUI calls stay in C. */
int64_t gui_at_word(const char *t);
#endif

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

/* Every pop-up list, so a click elsewhere can close the open one: Zune closes a Popobject
 * only on a choice, its button or Escape, so one left alone stayed open for good. */
#define MAX_PICKS 16
static pick *all_picks[MAX_PICKS];
static int n_picks;
static struct Hook pick_window_hook;

/* MUIA_Popobject_WindowHook: called with the pop-up window each time it opens; when that
 * window loses the focus the main loop closes it (ID_POPCLOSE) */
AROS_UFH3(IPTR, pick_window_entry,
          AROS_UFHA(struct Hook *, h, A0),
          AROS_UFHA(Object *, list, A2),
          AROS_UFHA(Object *, wnd, A1))
{
    AROS_USERFUNC_INIT
    pick *p = NULL;
    (void)h;
    for (int i = 0; i < n_picks; i++)
        if (all_picks[i]->pop && XGET(all_picks[i]->pop, MUIA_Popobject_Object) == (IPTR)list) p = all_picks[i];
    if (p && p->wnd != wnd) {
        p->wnd = wnd;
        DoMethod(wnd, MUIM_Notify, MUIA_Window_Activate, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_POPCLOSE);
    }
    return 0;
    AROS_USERFUNC_EXIT
}

/* close each pop-up whose window is open but no longer has the focus; a click on a pop-up's
 * own button has already toggled it shut by the time this runs */
static void close_idle_picks(void)
{
    for (int i = 0; i < n_picks; i++) {
        pick *p = all_picks[i];
        if (p->wnd && XGET(p->wnd, MUIA_Window_Open) && !XGET(p->wnd, MUIA_Window_Activate))
            DoMethod(p->pop, MUIM_Popstring_Close, FALSE);
    }
}

static Object *make_pick(pick *p, ULONG id, const char *initial)
{
    pick_window_hook.h_Entry = (HOOKFUNC)pick_window_entry;
    if (n_picks < MAX_PICKS) all_picks[n_picks++] = p;
    p->pop = PopobjectObject,
        MUIA_Popobject_WindowHook, (IPTR)&pick_window_hook,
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

/* fallback is in the system codeset (a catalog string), ids and labels are UTF-8 */
static void pick_show(pick *p, const char *id, const char *fallback)
{
    for (int i = 0; i < p->n; i++)
        if (!strcmp(p->items[i].id, id)) { set_text_utf8(p->text, p->items[i].label); return; }
    if (*id) set_text_utf8(p->text, id);
    else set(p->text, MUIA_Text_Contents, (IPTR)fallback);
}

/* ---------------------------------------------------------------- refresh */

static void refresh_choice(void)
{
    char agent[64] = "", model[160] = "";
    const char *sel = oc_app_selected(G.oc);
    json_t *s = *sel ? oc_store_session(store(), sel) : NULL;
    /* what the session really ran with, else the pick, else what the server will use */
    if (*sel) oc_view_used_choice(s, oc_store_messages(store(), sel), agent, sizeof agent, model, sizeof model);
    /* no session, or one that has not run yet: the pick it will get, not the server default */
    if (!*agent) snprintf(agent, sizeof agent, "%s", oc_app_chosen_agent(G.oc));
    if (!*model) snprintf(model, sizeof model, "%s", oc_app_chosen_model(G.oc));
    const char *dname = NULL, *dmodel = oc_app_default_model(G.oc, &dname);
    char dlabel[200];
    snprintf(dlabel, sizeof dlabel, "%s", T(MSG_DEFAULT_MODEL));
    if (*dmodel) snprintf(dlabel, sizeof dlabel, T(MSG_DEFAULT_FMT), *dname ? dname : dmodel);
    pick_show(&G.pagent, agent, T(MSG_DEFAULT_AGENT));
    pick_show(&G.pmodel, model, dlabel);
    snprintf(G.model_shown, sizeof G.model_shown, "%s", *model ? model : dlabel);
}

static void refresh_catalog(void)
{
    int n;
    n = oc_view_projects(store(), G.pproj.items, MAX_ITEMS);
    G.pproj.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    if (n > G.projects_max) G.projects_max = n;
    pick_fill(&G.pproj, T(MSG_ALL_PROJECTS));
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
    int n = oc_view_rows_at(store(), oc_app_listed(G.oc), *proj ? proj : NULL, oc_app_location(G.oc), rows, MAX_ROWS);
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
    json_decref(G.anchors);
    G.anchors = json_array();
    if (m) {
        oc_view_transcript_tools(m, G.flags, G.toggled, G.anchors, &b);
        oc_view_pending(oc_store_pending(store(), sel), &b);
    }
    else if (*sel) { oc_buf_put(&b, T(MSG_LOADING)); oc_buf_put(&b, "\n"); }
    else {
        char *u = cs_to_utf8(T(MSG_WELCOME));     /* the transcript takes UTF-8 */
        oc_buf_put(&b, u ? u : "");
        free(u);
    }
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

/* A click on transcript line `line`: flips the tool card there. 1 when there was one. */
static int toggle_line(long line)
{
    const char *id = oc_view_anchor_at(G.anchors, line);
    if (!id) return 0;
    if (json_object_get(G.toggled, id)) json_object_del(G.toggled, id);
    else json_object_set_new(G.toggled, id, json_true());
    G.toggles++;
    refresh_transcript();
    return 1;
}

/* TOGGLE: the first finished tool card is "clicked" through the transcript's own layout
 * (line -> y -> line), since injected mouse input does not reach app windows on the lane. */
static void auto_toggle(void)
{
    size_t i;
    json_t *a;
    json_array_foreach(G.anchors, i, a) {
        long first = (long)json_integer_value(json_array_get(a, 0));
        LONG y = (LONG)DoMethod(G.tr, MUIM_Transcript_LineY, first);
        if (y < 0) return;                                  /* not laid out yet */
        if (json_integer_value(json_array_get(a, 1)) - first < 4) continue;   /* no output yet */
        LONG line = (LONG)DoMethod(G.tr, MUIM_Transcript_LineAt, y + 1);
        LONG len = 0;
        DoMethod(G.tr, MUIM_Transcript_Stats, 0, (IPTR)&len, 0, 0, 0, 0);
        G.toggle_before = len;
        if (!toggle_line(line)) return;
        DoMethod(G.tr, MUIM_Transcript_Stats, 0, (IPTR)&len, 0, 0, 0, 0);
        G.toggle_after = len;
        G.autotoggle = 2;
        return;
    }
}

static void refresh_status(void)
{
    char line[256], st[96] = "";
    const char *sel = oc_app_selected(G.oc);
    json_t *s = *sel ? oc_store_session(store(), sel) : NULL;
    if (s) oc_view_status(s, oc_store_running(store(), sel), st, sizeof st);
    int busy = oc_app_busy(G.oc);
    const char *c = oc_app_connection(G.oc);
    const char *cl = T(!strcmp(c, "connected") ? MSG_CONN_CONNECTED : !strcmp(c, "reconnecting") ? MSG_CONN_RECONNECTING
                       : !strcmp(c, "password") ? MSG_CONN_PASSWORD : MSG_CONN_CONNECTING);
    char *lst = cs_to_local(st, -1);
    snprintf(line, sizeof line, "%s%s%s%s", cl, busy ? T(MSG_SENDING) : "", *st ? "  |  " : "", lst ? lst : "");
    free(lst);
    set(G.status, MUIA_Text_Contents, (IPTR)line);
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
    char *lt = cs_to_local(text, -1);
    if (more) snprintf(line, sizeof line, T(MSG_ALLOW_MORE_FMT), lt ? lt : "", (unsigned)more);
    else snprintf(line, sizeof line, T(MSG_ALLOW_FMT), lt ? lt : "");
    free(lt);
    set(G.permtext, MUIA_Text_Contents, (IPTR)line);
    snprintf(G.perm_id, sizeof G.perm_id, "%s", json_string_value(json_object_get(first, "id")) ?: "");
    set(G.permgrp, MUIA_ShowMe, TRUE);
}

static void form_act(ULONG id);
static void use_file(void);

static void act_send(void)
{
    const char *t = (const char *)XGET(G.input, MUIA_String_Contents);
    if (!t || !*t) return;
    char *u = cs_to_utf8(t);
    if (u && oc_app_submit(G.oc, u) == 0) {
        set(G.input, MUIA_String_Contents, (IPTR)"");
        G.prompt_sent = 1;
        oc_view_history_push(G.local, u, HISTORY_MAX);
        oc_local_save(G.local);
        refresh_history();
    }
    free(u);
}

/* ---------------------------------------------------------------- forms */

#define FORM_MAX 32
#define OPT_MAX 16

static struct {
    Object *win, *err;
    Object *row[FORM_MAX], *w[FORM_MAX], *opt[FORM_MAX][OPT_MAX];
    int n;
    json_t *form;               /* our reference to the store's form */
    char id[96];
    char title[160];            /* window titles are not copied */
} F;

static Object *text_local(const char *utf8)
{
    char *l = cs_to_local(utf8 ? utf8 : "", -1);
    Object *o = TextObject, MUIA_Text_Contents, (IPTR)(l ? l : ""), End;
    free(l);
    return o;
}

static const char *fstr(const json_t *o, const char *k)
{
    const char *v = json_string_value(json_object_get(o, k));
    return v ? v : "";
}

static void form_close(void)
{
    if (!F.win) return;
    set(F.win, MUIA_Window_Open, FALSE);
    DoMethod(G.app, OM_REMMEMBER, (IPTR)F.win);
    MUI_DisposeObject(F.win);
    json_decref(F.form);
    memset(&F, 0, sizeof F);
}

/* the answer as the widgets hold it; text that does not parse stays text so the check names it */
static json_t *form_answer(void)
{
    json_t *a = oc_form_defaults(F.form);
    size_t i;
    json_t *f;
    json_array_foreach(json_object_get(F.form, "fields"), i, f) {
        if ((int)i >= F.n || !F.w[i]) continue;
        const char *type = fstr(f, "type"), *key = fstr(f, "key");
        if (!strcmp(type, "boolean")) json_object_set_new(a, key, json_boolean(XGET(F.w[i], MUIA_Selected)));
        else if (!strcmp(type, "multiselect")) {
            json_t *arr = json_array();
            size_t k;
            json_t *o;
            json_array_foreach(json_object_get(f, "options"), k, o)
                if (k < OPT_MAX && F.opt[i][k] && XGET(F.opt[i][k], MUIA_Selected)) json_array_append_new(arr, json_string(fstr(o, "value")));
            json_object_set_new(a, key, arr);
        } else if (strcmp(type, "external")) {
            char *u = cs_to_utf8((const char *)XGET(F.w[i], MUIA_String_Contents));
            int empty;
            json_t *v = oc_form_parse(f, u ? u : "", &empty);
            if (empty) json_object_del(a, key);
            else json_object_set_new(a, key, v ? v : json_string(u));
            free(u);
        }
    }
    return a;
}

static void form_update(void)
{
    json_t *a = form_answer();
    for (int i = 0; i < F.n; i++) if (F.row[i]) set(F.row[i], MUIA_ShowMe, oc_form_shown(F.form, a, (size_t)i));
    json_decref(a);
}

static void form_open(json_t *form)
{
    memset(&F, 0, sizeof F);
    F.form = json_incref(form);
    snprintf(F.id, sizeof F.id, "%s", fstr(form, "id"));
    char *t = *fstr(form, "title") ? cs_to_local(fstr(form, "title"), -1) : strdup(T(MSG_QUESTION));
    snprintf(F.title, sizeof F.title, "OpenCode - %s", t ? t : "");
    free(t);
    Object *grp = ColGroup(2), End;
    Object *ok, *cancel;
    if (!grp) return;
    json_t *defaults = oc_form_defaults(form);
    size_t i;
    json_t *f;
    json_array_foreach(json_object_get(form, "fields"), i, f) {
        if (i >= FORM_MAX) break;
        const char *type = fstr(f, "type"), *title = *fstr(f, "title") ? fstr(f, "title") : fstr(f, "key");
        json_t *d = json_object_get(defaults, fstr(f, "key"));
        Object *w = NULL, *lab = text_local(title);
        if (!strcmp(type, "boolean")) w = checkmark(json_is_true(d));
        else if (!strcmp(type, "multiselect")) {
            w = VGroup, End;
            size_t k;
            json_t *o;
            json_array_foreach(json_object_get(f, "options"), k, o) {
                if (k >= OPT_MAX) break;
                int on = 0;
                size_t m;
                json_t *dv;
                json_array_foreach(d, m, dv) if (!strcmp(json_string_value(dv) ?: "", fstr(o, "value"))) on = 1;
                Object *cm = checkmark(on);
                Object *line = HGroup, Child, (IPTR)cm, Child, (IPTR)text_local(fstr(o, "label")), Child, (IPTR)HSpace(0), End;
                F.opt[i][k] = cm;
                if (line) DoMethod(w, OM_ADDMEMBER, (IPTR)line);
                if (cm) DoMethod(cm, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMCHANGE);
            }
        } else if (!strcmp(type, "external")) {
            char line[400];
            snprintf(line, sizeof line, T(MSG_OPEN_BROWSER_FMT), fstr(f, "url"));
            w = TextObject, MUIA_Text_Contents, (IPTR)line, End;
        } else {
            char init[64] = "";
            if (json_is_string(d)) snprintf(init, sizeof init, "%s", json_string_value(d));
            else if (json_is_integer(d)) snprintf(init, sizeof init, "%lld", (long long)json_integer_value(d));
            else if (json_is_real(d)) snprintf(init, sizeof init, "%g", json_real_value(d));
            char *l = cs_to_local(init, -1);
            w = StringObject, StringFrame, MUIA_String_MaxLen, 1024, MUIA_String_Contents, (IPTR)(l ? l : ""), MUIA_CycleChain, 1, End;
            free(l);
            if (w) DoMethod(w, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMCHANGE);
        }
        if (w && !strcmp(type, "boolean"))
            DoMethod(w, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMCHANGE);
        /* one row per field: label and widget in an HGroup so ShowMe hides both */
        Object *row = HGroup, Child, (IPTR)lab, Child, (IPTR)w, End;
        Object *desc = *fstr(f, "description") ? text_local(fstr(f, "description")) : HSpace(0);
        F.row[i] = row; F.w[i] = w;
        if (row) DoMethod(grp, OM_ADDMEMBER, (IPTR)row);
        if (desc) DoMethod(grp, OM_ADDMEMBER, (IPTR)desc);
        F.n = (int)i + 1;
    }
    json_decref(defaults);
    F.win = WindowObject,
        MUIA_Window_Title, (IPTR)F.title,
        MUIA_Window_ID, MAKE_ID('O','C','F','M'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)grp,
            Child, (IPTR)(F.err = TextObject, MUIA_Text_Contents, (IPTR)"", End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(ok = SimpleButton(T(MSG_SUBMIT))),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(cancel = SimpleButton(T(MSG_CANCEL))),
            End),
        End),
    End;
    if (!F.win) { json_decref(F.form); memset(&F, 0, sizeof F); return; }
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)F.win);
    DoMethod(ok, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMOK);
    DoMethod(cancel, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMCANCEL);
    DoMethod(F.win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FORMCANCEL);
    form_update();
    set(F.win, MUIA_Window_Open, TRUE);
    G.forms_shown++;
}

static json_t *first_pending_form(void)
{
    const char *sel = oc_app_selected(G.oc);
    size_t i;
    json_t *f;
    json_array_foreach(*sel ? oc_store_forms(store(), sel) : NULL, i, f) {
        const char *st = fstr(json_object_get(f, "state"), "status");
        if (!*st || !strcmp(st, "pending")) return f;
    }
    return NULL;
}

static void refresh_forms(void)
{
    json_t *f = first_pending_form();
    if (F.win && (!f || strcmp(F.id, fstr(f, "id")))) form_close();   /* answered elsewhere, or another session */
    if (f && !F.win) {
        form_open(f);
        if (F.win && G.autoform) form_act(ID_FORMOK);   /* unattended: submit what the widgets hold */
    }
}

static void form_act(ULONG id)
{
    if (!F.win) return;
    if (id == ID_FORMCHANGE) { form_update(); set(F.err, MUIA_Text_Contents, (IPTR)""); return; }
    if (id == ID_FORMCANCEL) { oc_app_form_cancel(G.oc, F.id); form_close(); return; }
    json_t *a = form_answer();
    char err[160];
    if (oc_form_check(F.form, a, err, sizeof err)) { set_text_utf8(F.err, err); json_decref(a); return; }
    json_t *r = oc_form_reply(F.form, a);
    if (oc_app_form_reply(G.oc, F.id, r) == 0) G.forms_answered++;
    json_decref(r);
    json_decref(a);
    form_close();
}

/* ---------------------------------------------------------------- @files */

/* the "@word" being typed at the end of the composer, or NULL */
#ifdef OC_BLOOD
static const char *at_word(const char *t)
{
    int64_t i = gui_at_word(t);
    return i < 0 ? NULL : t + i;
}
#else
static const char *at_word(const char *t)
{
    const char *at = strrchr(t, '@');
    if (!at || strpbrk(at, " \t")) return NULL;
    if (at > t && at[-1] != ' ' && at[-1] != '\t') return NULL;
    return at;
}
#endif

static void start_find(void)
{
    const char *t = (const char *)XGET(G.input, MUIA_String_Contents);
    const char *at = t ? at_word(t) : NULL;
    char *u = cs_to_utf8(at ? at + 1 : "");
    oc_app_find(G.oc, u ? u : "");
    free(u);
}

static void show_found(void)
{
    const json_t *found = oc_app_found(G.oc);
    size_t i;
    json_t *e;
    G.pfile.n = 0;
    json_array_foreach(found, i, e) {
        if (G.pfile.n >= MAX_ITEMS) break;
        const char *p = fstr(e, "path");
        oc_view_item *it = &G.pfile.items[G.pfile.n++];
        snprintf(it->id, sizeof it->id, "%s", p);
        snprintf(it->label, sizeof it->label, "%s", p);
    }
    if (G.pfile.n) G.files_found++;
    pick_fill(&G.pfile, G.pfile.n ? NULL : T(MSG_NO_FILES));
    if (G.autofind) {
        /* unattended: take the first match and send the composer */
        G.autofind = 0;
        if (G.pfile.n) { set(G.pfile.list, MUIA_List_Active, 0); use_file(); act_send(); }
        return;
    }
    DoMethod(G.pfile.pop, MUIM_Popstring_Open);
}

static void use_file(void)
{
    oc_view_item *it = pick_active(&G.pfile);
    if (!it) return;
    const char *t = (const char *)XGET(G.input, MUIA_String_Contents);
    char *u = cs_to_utf8(t ? t : "");
    if (!u) return;
    const char *at = at_word(u);
    oc_buf b = { 0 };
    if (at) oc_buf_putn(&b, u, (size_t)(at - u));
    else { oc_buf_put(&b, u); if (*u && u[strlen(u) - 1] != ' ') oc_buf_put(&b, " "); }
    oc_buf_put(&b, "@");
    oc_buf_put(&b, it->id);
    oc_buf_put(&b, " ");
    oc_app_pick_file(G.oc, it->id);
    char *l = cs_to_local(b.p, -1);
    set(G.input, MUIA_String_Contents, (IPTR)(l ? l : ""));
    free(l);
    oc_buf_free(&b);
    free(u);
    set(G.win, MUIA_Window_ActiveObject, (IPTR)G.input);
}

/* the location pop-up: the chosen project's directories */
static void refresh_locations(void)
{
    const char *proj = oc_app_project(G.oc);
    int n = oc_view_locations(store(), oc_app_listed(G.oc), proj, G.ploc.items, MAX_ITEMS);
    G.ploc.n = n < MAX_ITEMS ? n : MAX_ITEMS;
    pick_fill(&G.ploc, T(MSG_WHOLE_PROJECT));
    const char *loc = oc_app_location(G.oc);
    if (!*loc) { set(G.ploc.text, MUIA_Text_Contents, (IPTR)T(MSG_WHOLE_PROJECT)); return; }
    char rel[400];
    const char *root = oc_view_project_dir(store(), proj);
    size_t rl = strlen(root);
    if (rl && !strncmp(loc, root, rl) && loc[rl] == '/') snprintf(rel, sizeof rel, "%s", loc + rl + 1);
    else snprintf(rel, sizeof rel, "%s", loc);
    pick_show(&G.ploc, loc, rel);
}

/* a typed folder: absolute, or below the project (or the server's directory) */
static int use_typed_location(const char *text)
{
    const char *proj = oc_app_project(G.oc);
    const char *root = oc_view_project_dir(store(), proj);
    if (!*root) root = oc_core_directory(oc_app_core(G.oc));
    char dir[400];
    if (!text || !*text) { oc_app_set_location(G.oc, NULL); refresh_locations(); return 0; }
    if (oc_view_location_resolve(root, text, dir, sizeof dir)) {
        set(G.notice, MUIA_Text_Contents, (IPTR)T(MSG_FOLDER_HINT));
        return -1;
    }
    oc_app_set_location(G.oc, dir);
    refresh_locations();
    return 0;
}

/* ---------------------------------------------------------------- diff window */

static void diff_status(void)
{
    if (!G.dstatus) return;
    const char *r = oc_app_reverted(G.oc);
    char line[200];
    if (*r) snprintf(line, sizeof line, T(MSG_REVERTED_FMT), r);
    else snprintf(line, sizeof line, T(MSG_FILES_FMT), (int)json_array_size(oc_app_diffs(G.oc)));
    set(G.dstatus, MUIA_Text_Contents, (IPTR)line);
    if (*r) G.revert_seen = 1;
}

static void show_diff_file(LONG i)
{
    json_t *f = json_array_get(oc_app_diffs(G.oc), i < 0 ? 0 : (size_t)i);
    oc_diff *d = f ? oc_diff_parse(json_string_value(json_object_get(f, "patch"))) : NULL;
    LONG rows = 0;
    DoMethod(G.dview, MUIM_DiffView_Set, (IPTR)d);
    DoMethod(G.dview, MUIM_DiffView_Stats, (IPTR)&rows, 0);
    if (rows > G.diff_rows) G.diff_rows = rows;
}

static void request_diff(void)
{
    LONG src = XGET(G.dsrc, MUIA_Cycle_Active);
    if (src == 0) oc_app_diff_turn(G.oc, NULL);
    else oc_app_diff_working(G.oc);
    set(G.dstatus, MUIA_Text_Contents, (IPTR)T(MSG_LOADING));
}

static void show_diffs(void)
{
    const json_t *a = oc_app_diffs(G.oc);
    set(G.dfiles, MUIA_List_Quiet, TRUE);
    DoMethod(G.dfiles, MUIM_List_Clear);
    size_t i;
    json_t *f;
    json_array_foreach(a, i, f) {
        const char *st = json_string_value(json_object_get(f, "status"));
        char line[600];
        snprintf(line, sizeof line, "%c +%d -%d  %s", st ? (char)(st[0] - 32) : '?',
                 (int)json_integer_value(json_object_get(f, "additions")),
                 (int)json_integer_value(json_object_get(f, "deletions")),
                 json_string_value(json_object_get(f, "file")) ?: "?");
        char *l = cs_to_local(line, -1);
        DoMethod(G.dfiles, MUIM_List_InsertSingle, (IPTR)(l ? l : "?"), MUIV_List_Insert_Bottom);
        free(l);
    }
    set(G.dfiles, MUIA_List_Quiet, FALSE);
    G.diff_answers++;
    if ((int)json_array_size(a) > G.diff_files) G.diff_files = (int)json_array_size(a);
    if (json_array_size(a)) nnset(G.dfiles, MUIA_List_Active, 0);
    show_diff_file(0);
    diff_status();
}

static Object *make_diff_window(void)
{
    static const char *sources[3];
    sources[0] = T(MSG_LAST_TURN);
    sources[1] = T(MSG_WORKING_COPY);
    Object *brev, *bundo, *bkeep, *bclose;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)T(MSG_DIFF_TITLE),
        MUIA_Window_ID, MAKE_ID('O','C','D','F'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(HGroup,
                Child, (IPTR)(G.dsrc = CycleObject, MUIA_Cycle_Entries, (IPTR)sources, MUIA_CycleChain, 1, End),
                Child, (IPTR)(G.dsides = checkmark(FALSE)),
                Child, (IPTR)Label1(T(MSG_SIDE_BY_SIDE)),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(brev = SimpleButton(T(MSG_REVERT_TURN))),
                Child, (IPTR)(bundo = SimpleButton(T(MSG_UNDO_REVERT))),
                Child, (IPTR)(bkeep = SimpleButton(T(MSG_KEEP_REVERT))),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(ListviewObject, MUIA_HorizWeight, 30, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.dfiles = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)BalanceObject, End,
                Child, (IPTR)(HGroup, MUIA_HorizWeight, 100, MUIA_Group_Spacing, 0,
                    Child, (IPTR)(G.dview = NewObject(G.dvc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text, MUIA_Background, MUII_ReadListBack,
                        MUIA_FillArea, FALSE, TAG_DONE)),
                    Child, (IPTR)(G.dprop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                End),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(G.dstatus = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                Child, (IPTR)(bclose = SimpleButton(T(MSG_CLOSE))),
            End),
        End),
    End;
    if (!w) return NULL;
    DoMethod(G.dview, MUIM_DiffView_SetProp, (IPTR)G.dprop);
    DoMethod(G.dprop, MUIM_Notify, MUIA_Prop_First, MUIV_EveryTime, (IPTR)G.dview, 2, MUIM_DiffView_ScrollTo, MUIV_TriggerValue);
    DoMethod(G.dsrc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DSRC);
    DoMethod(G.dsides, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DSIDES);
    DoMethod(G.dfiles, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DFILE);
    DoMethod(brev, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DREVERT);
    DoMethod(bundo, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DUNDO);
    DoMethod(bkeep, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DKEEP);
    DoMethod(bclose, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DCLOSE);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DCLOSE);
    return w;
}

/* ---------------------------------------------------------------- files window */

static void flist_clear(void)
{
    for (int i = 0; i < G.nfent; i++) free(G.fent[i]);
    G.nfent = 0;
    set(G.flist, MUIA_List_Quiet, TRUE);
    DoMethod(G.flist, MUIM_List_Clear);
}

static void flist_add(const char *path, const char *label)
{
    if (G.nfent >= MAX_ROWS) return;
    G.fent[G.nfent++] = strdup(path);
    char *l = cs_to_local(label, -1);
    DoMethod(G.flist, MUIM_List_InsertSingle, (IPTR)(l ? l : "?"), MUIV_List_Insert_Bottom);
    free(l);
}

static void show_dir(void)
{
    const char *dir = oc_app_dir_path(G.oc);
    if (*dir) set_text_utf8(G.fpath, dir);
    else set(G.fpath, MUIA_Text_Contents, (IPTR)T(MSG_TOP));
    flist_clear();
    if (*dir) flist_add("..", "../");
    for (int pass = 0; pass < 2; pass++) {
        size_t i;
        json_t *e;
        json_array_foreach(oc_app_entries(G.oc), i, e) {
            const char *p = json_string_value(json_object_get(e, "path"));
            const char *t = json_string_value(json_object_get(e, "type"));
            if (!p || !t || (!strcmp(t, "directory")) != (pass == 0)) continue;
            const char *base = p;
            size_t pl = strlen(p);
            for (const char *c = p; *c; c++) if (*c == '/' && c[1]) base = c + 1;   /* last part */
            char label[400], path[512];
            snprintf(path, sizeof path, "%.*s%s", (int)(pl && p[pl - 1] == '/' ? pl - 1 : pl), p, pass == 0 ? "/" : "");
            snprintf(label, sizeof label, "%s", base);
            flist_add(path, label);
        }
    }
    set(G.flist, MUIA_List_Quiet, FALSE);
    if (G.nfent > G.file_entries) G.file_entries = G.nfent;
}

static void show_file(void)
{
    const char *path = NULL;
    size_t len = 0;
    const char *b = oc_app_file(G.oc, &path, &len);
    set_text_utf8(G.fname, path ? path : "");
    if (!b) return;
    int binary = memchr(b, 0, len < 8192 ? len : 8192) != NULL;
    oc_diff *d;
    if (binary) {
        char note[96];
        snprintf(note, sizeof note, T(MSG_BINARY_FMT), (unsigned long)len);
        d = oc_diff_text(note, strlen(note));
    } else d = oc_diff_text(b, len);
    DoMethod(G.fview, MUIM_DiffView_Set, (IPTR)d);
    LONG rows = 0;
    DoMethod(G.fview, MUIM_DiffView_Stats, (IPTR)&rows, 0);
    G.file_rows = rows;
    G.file_bytes = (long)len;
}

static void show_found_files(void)
{
    G.ffind_pending = 0;
    set(G.fpath, MUIA_Text_Contents, (IPTR)T(MSG_SEARCH_RESULTS));
    flist_clear();
    size_t i;
    json_t *e;
    json_array_foreach(oc_app_found(G.oc), i, e) {
        const char *p = json_string_value(json_object_get(e, "path"));
        if (p) flist_add(p, p);
    }
    set(G.flist, MUIA_List_Quiet, FALSE);
}

/* a double click: a folder opens, a file shows */
static void pick_entry(void)
{
    LONG a = XGET(G.flist, MUIA_List_Active);
    if (a < 0 || a >= G.nfent) return;
    char path[512];
    snprintf(path, sizeof path, "%s", G.fent[a]);
    size_t pl = strlen(path);
    if (!strcmp(path, "..")) {
        char up[512];
        snprintf(up, sizeof up, "%s", oc_app_dir_path(G.oc));
        char *s = strrchr(up, '/');
        if (s) *s = 0; else up[0] = 0;
        oc_app_list_dir(G.oc, up);
    } else if (pl && path[pl - 1] == '/') {
        path[pl - 1] = 0;
        oc_app_list_dir(G.oc, path);
    } else oc_app_read_file(G.oc, path);
}

static Object *make_files_window(void)
{
    Object *bup, *bclose;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)T(MSG_FILES_TITLE),
        MUIA_Window_ID, MAKE_ID('O','C','F','L'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(HGroup,
                Child, (IPTR)(bup = SimpleButton(T(MSG_UP))),
                Child, (IPTR)(G.fpath = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
                Child, (IPTR)Label2(T(MSG_FIND)),
                Child, (IPTR)(G.ffind = StringObject, StringFrame, MUIA_String_MaxLen, 200, MUIA_CycleChain, 1,
                    MUIA_HorizWeight, 40, End),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(ListviewObject, MUIA_HorizWeight, 30, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.flist = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)BalanceObject, End,
                Child, (IPTR)(VGroup, MUIA_HorizWeight, 100,
                    Child, (IPTR)(G.fname = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(HGroup, MUIA_Group_Spacing, 0,
                        Child, (IPTR)(G.fview = NewObject(G.dvc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text, MUIA_Background, MUII_ReadListBack,
                            MUIA_FillArea, FALSE, TAG_DONE)),
                        Child, (IPTR)(G.fprop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                    End),
                End),
            End),
            Child, (IPTR)(HGroup, Child, (IPTR)HSpace(0), Child, (IPTR)(bclose = SimpleButton(T(MSG_CLOSE))), End),
        End),
    End;
    if (!w) return NULL;
    DoMethod(G.fview, MUIM_DiffView_SetProp, (IPTR)G.fprop);
    DoMethod(G.fprop, MUIM_Notify, MUIA_Prop_First, MUIV_EveryTime, (IPTR)G.fview, 2, MUIM_DiffView_ScrollTo, MUIV_TriggerValue);
    Object *lv = (Object *)XGET(G.flist, MUIA_Parent);
    if (lv) DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FPICK);
    DoMethod(bup, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FUP);
    DoMethod(G.ffind, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FFIND);
    DoMethod(bclose, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FCLOSE);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FCLOSE);
    return w;
}

/* ---------------------------------------------------------------- status window */

static void fill_items(Object *list, const oc_view_item *it, int n, const char *none)
{
    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    for (int i = 0; i < n; i++) {
        char *l = cs_to_local(it[i].label, -1);
        DoMethod(list, MUIM_List_InsertSingle, (IPTR)(l ? l : "?"), MUIV_List_Insert_Bottom);
        free(l);
    }
    if (!n && none) DoMethod(list, MUIM_List_InsertSingle, (IPTR)none, MUIV_List_Insert_Bottom);
    set(list, MUIA_List_Quiet, FALSE);
}

/* a part that failed arrives as a string: show it in the list */
static int part_items(const json_t *part, int (*fmt)(const json_t *, oc_view_item *, int), oc_view_item *it, int max)
{
    if (json_is_string(part)) {
        snprintf(it[0].id, sizeof it[0].id, "%s", "");
        char *l = cs_to_utf8(T(MSG_ERROR_FMT));   /* labels are UTF-8 */
        snprintf(it[0].label, sizeof it[0].label, l ? l : "%s", json_string_value(part));
        free(l);
        return -1;
    }
    return fmt(part, it, max);
}

static const char *mcp_state(const char *name)
{
    size_t i;
    json_t *v;
    json_array_foreach(json_object_get(oc_app_info(G.oc), "mcp"), i, v)
        if (!strcmp(json_string_value(json_object_get(v, "name")) ?: "", name))
            return json_string_value(json_object_get(json_object_get(v, "status"), "status")) ?: "?";
    return NULL;
}

static void show_status(void)
{
    const json_t *in = oc_app_info(G.oc);
    static oc_view_item it[MAX_ROWS];
    char line[400];
    int n;
    oc_view_vcs(json_object_get(in, "vcs"), json_object_get(in, "vcs_status"), json_object_get(in, "branches"), line, sizeof line);
    set_text_utf8(G.svcs, line);
    oc_view_usage(json_object_get(in, "usage"), line, sizeof line);
    if (json_object_get(in, "usage")) set_text_utf8(G.susage, line);
    else set(G.susage, MUIA_Text_Contents, (IPTR)T(MSG_USAGE_WAIT));

    n = part_items(json_object_get(in, "mcp"), oc_view_mcp, it, MAX_ROWS);
    G.nsmcp = n > 0 ? n : 0;
    for (int i = 0; i < G.nsmcp; i++) snprintf(G.smcp_ids[i], sizeof G.smcp_ids[i], "%s", it[i].id);
    fill_items(G.smcp, it, n < 0 ? 1 : n, json_object_get(in, "mcp") ? T(MSG_NO_MCP) : "...");
    if (n > G.s_mcp) G.s_mcp = n;
    n = part_items(json_object_get(in, "vcs_status"), oc_view_vcs_files, it, MAX_ROWS);
    fill_items(G.sfiles, it, n < 0 ? 1 : n, json_object_get(in, "vcs_status") ? T(MSG_NO_CHANGES) : "...");
    if (n > G.s_files) G.s_files = n;
    n = part_items(json_object_get(in, "provider"), oc_view_providers, it, MAX_ROWS);
    fill_items(G.sprov, it, n < 0 ? 1 : n, json_object_get(in, "provider") ? T(MSG_NO_PROVIDERS) : "...");
    if (n > G.s_prov) G.s_prov = n;
    n = part_items(json_object_get(in, "plugin"), oc_view_plugins, it, MAX_ROWS);
    G.nsplug = n > 0 ? n : 0;
    for (int i = 0; i < G.nsplug; i++) snprintf(G.splug_ids[i], sizeof G.splug_ids[i], "%s", it[i].id);
    fill_items(G.splug, it, n < 0 ? 1 : n, json_object_get(in, "plugin") ? T(MSG_NO_PLUGINS) : "...");
    if (n > G.s_plug) G.s_plug = n;
    n = part_items(json_object_get(in, "integration"), oc_view_integrations, it, MAX_ROWS);
    G.nskeys = n > 0 ? n : 0;
    for (int i = 0; i < G.nskeys; i++) snprintf(G.skey_ids[i], sizeof G.skey_ids[i], "%s", it[i].id);
    fill_items(G.skeys, it, n < 0 ? 1 : n, json_object_get(in, "integration") ? T(MSG_NO_PROVIDERS) : "...");
    n = part_items(json_object_get(in, "worktree"), oc_view_worktrees, it, MAX_ROWS);
    G.nswt = n > 0 ? n : 0;
    for (int i = 0; i < G.nswt; i++) snprintf(G.swt_ids[i], sizeof G.swt_ids[i], "%s", it[i].id);
    fill_items(G.swt, it, n < 0 ? 1 : n, json_object_get(in, "worktree") ? T(MSG_NO_WORKTREES) : "...");
    G.status_answers++;
    if (G.automcp == 1 && G.status_answers > G.mcp_mark) {
        /* the MCP list fetched again after the unattended connect or disconnect */
        const char *st = mcp_state(G.mcp_name);
        snprintf(G.mcp_after, sizeof G.mcp_after, "%s", st ? st : "gone");
        G.automcp = 2;
    }
}

static void mcp_act(int connect)
{
    LONG i = XGET(G.smcp, MUIA_List_Active);
    if (i < 0 || i >= G.nsmcp) return;
    oc_app_mcp(G.oc, G.smcp_ids[i], connect);
}

static Object *labelled(const char *title, Object *list)
{
    return VGroup,
        Child, (IPTR)(TextObject, MUIA_Text_Contents, (IPTR)title, MUIA_Text_PreParse, (IPTR)"\33b", End),
        Child, (IPTR)(ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, (IPTR)list, End),
    End;
}

static Object *string_list(void)
{
    return ListObject, InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End;
}

static Object *make_status_window(void)
{
    static const char *pages[5];
    pages[0] = T(MSG_PAGE_OVERVIEW);
    pages[1] = T(MSG_PAGE_PROVIDERS);
    pages[2] = T(MSG_PAGE_PLUGINS);
    pages[3] = T(MSG_PAGE_WORKTREES);
    Object *bcon, *bdis, *bref, *bclose, *bkey, *bunkey, *bcheck, *bupd, *bwtc, *bwtr, *bwto;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)T(MSG_STATUS_TITLE),
        MUIA_Window_ID, MAKE_ID('O','C','S','T'),
        MUIA_Window_Width, MUIV_Window_Width_Visible(60),
        MUIA_Window_Height, MUIV_Window_Height_Visible(55),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(G.sreg = RegisterGroup(pages), MUIA_CycleChain, 1,
                /* overview: git, MCP, changed files, providers in use, usage */
                Child, (IPTR)(VGroup,
                    Child, (IPTR)(G.svcs = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(VGroup,
                            Child, (IPTR)labelled(T(MSG_MCP_SERVERS), G.smcp = string_list()),
                            Child, (IPTR)(HGroup,
                                Child, (IPTR)(bcon = SimpleButton(T(MSG_CONNECT_BTN))),
                                Child, (IPTR)(bdis = SimpleButton(T(MSG_DISCONNECT))),
                            End),
                        End),
                        Child, (IPTR)BalanceObject, End,
                        Child, (IPTR)labelled(T(MSG_CHANGED_FILES), G.sfiles = string_list()),
                    End),
                    Child, (IPTR)labelled(T(MSG_PROVIDERS), G.sprov = string_list()),
                    Child, (IPTR)(G.susage = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
                End),
                /* providers: keys stored on the server */
                Child, (IPTR)(VGroup,
                    Child, (IPTR)labelled(T(MSG_KEYS), G.skeys = string_list()),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(bkey = SimpleButton(T(MSG_SET_KEY))),
                        Child, (IPTR)(bunkey = SimpleButton(T(MSG_REMOVE_KEY))),
                        Child, (IPTR)HSpace(0),
                    End),
                End),
                /* plugins */
                Child, (IPTR)(VGroup,
                    Child, (IPTR)labelled(T(MSG_PLUGINS), G.splug = string_list()),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(bcheck = SimpleButton(T(MSG_CHECK_UPDATES))),
                        Child, (IPTR)(bupd = SimpleButton(T(MSG_UPDATE_PLUGIN))),
                        Child, (IPTR)HSpace(0),
                    End),
                End),
                /* worktrees */
                Child, (IPTR)(VGroup,
                    Child, (IPTR)labelled(T(MSG_WORKTREES), G.swt = string_list()),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)Label2(T(MSG_WT_NAME)),
                        Child, (IPTR)(G.swtname = StringObject, StringFrame, MUIA_String_MaxLen, 100, MUIA_CycleChain, 1, End),
                        Child, (IPTR)(bwtc = SimpleButton(T(MSG_WT_CREATE))),
                    End),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(bwto = SimpleButton(T(MSG_WT_OPEN))),
                        Child, (IPTR)(bwtr = SimpleButton(T(MSG_WT_REMOVE))),
                        Child, (IPTR)HSpace(0),
                    End),
                End),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(bref = SimpleButton(T(MSG_REFRESH))),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(bclose = SimpleButton(T(MSG_CLOSE))),
            End),
        End),
    End;
    if (!w) return NULL;
    struct { Object *o; ULONG id; } b[] = { { bcon, ID_SCONNECT }, { bdis, ID_SDISCONNECT }, { bref, ID_SREFRESH },
        { bclose, ID_SCLOSE }, { bkey, ID_SETKEY }, { bunkey, ID_REMOVEKEY }, { bcheck, ID_PLUGCHECK },
        { bupd, ID_PLUGUPDATE }, { bwtc, ID_WTCREATE }, { bwtr, ID_WTREMOVE }, { bwto, ID_WTOPEN } };
    for (size_t i = 0; i < sizeof b / sizeof b[0]; i++)
        DoMethod(b[i].o, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, b[i].id);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SCLOSE);
    Object *lv = (Object *)XGET(G.sfiles, MUIA_Parent);
    if (lv) DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SFILE);
    lv = (Object *)XGET(G.skeys, MUIA_Parent);
    if (lv) DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SETKEY);
    return w;
}

/* the key window: one secret field; the key goes to the server and is cleared here at once */
static Object *make_key_window(void)
{
    Object *bsave, *bcancel;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)T(MSG_KEY_TITLE),
        MUIA_Window_ID, MAKE_ID('O','C','K','Y'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(G.kfor = TextObject, MUIA_Text_Contents, (IPTR)"", MUIA_Text_PreParse, (IPTR)"\33b", End),
            Child, (IPTR)(ColGroup(2),
                Child, (IPTR)Label2(T(MSG_KEY)),
                Child, (IPTR)(G.kkey = StringObject, StringFrame, MUIA_String_Secret, TRUE, MUIA_String_MaxLen, 512,
                    MUIA_CycleChain, 1, End),
                Child, (IPTR)Label2(T(MSG_KEY_LABEL)),
                Child, (IPTR)(G.klabel = StringObject, StringFrame, MUIA_String_MaxLen, 100, MUIA_CycleChain, 1, End),
            End),
            Child, (IPTR)(TextObject, MUIA_Text_Contents, (IPTR)T(MSG_KEY_NOTE), End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(bsave = SimpleButton(T(MSG_SAVE))),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(bcancel = SimpleButton(T(MSG_CANCEL))),
            End),
        End),
    End;
    if (!w) return NULL;
    DoMethod(bsave, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_KEYSAVE);
    DoMethod(G.kkey, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_KEYSAVE);
    DoMethod(bcancel, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_KEYCANCEL);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_KEYCANCEL);
    return w;
}

static void key_close(void)
{
    set(G.kkey, MUIA_String_Contents, (IPTR)"");
    set(G.klabel, MUIA_String_Contents, (IPTR)"");
    set(G.kwin, MUIA_Window_Open, FALSE);
}

static const char *active_id(Object *list, char ids[][100], int n)
{
    LONG i = XGET(list, MUIA_List_Active);
    return i >= 0 && i < n ? ids[i] : NULL;
}

static void status_act(ULONG id)
{
    const json_t *ig = json_object_get(oc_app_info(G.oc), "integration");
    char line[300];
    switch (id) {
    case ID_SETKEY: {
        const char *k = active_id(G.skeys, G.skey_ids, G.nskeys);
        if (!k) break;
        if (!oc_view_integration_takes_key(ig, k)) {
            snprintf(line, sizeof line, T(MSG_NO_KEY_METHOD), k);
            set(G.notice, MUIA_Text_Contents, (IPTR)line);
            break;
        }
        snprintf(G.key_for, sizeof G.key_for, "%s", k);
        snprintf(line, sizeof line, T(MSG_KEY_FOR_FMT), k);
        set(G.kfor, MUIA_Text_Contents, (IPTR)line);
        set(G.kwin, MUIA_Window_Open, TRUE);
        set(G.kwin, MUIA_Window_ActiveObject, (IPTR)G.kkey);
        break;
    }
    case ID_KEYSAVE: {
        char *key = cs_to_utf8((const char *)XGET(G.kkey, MUIA_String_Contents));
        char *lab = cs_to_utf8((const char *)XGET(G.klabel, MUIA_String_Contents));
        if (key && *key && *G.key_for) oc_app_set_key(G.oc, G.key_for, key, lab && *lab ? lab : "AROS");
        if (key) memset(key, 0, strlen(key));
        free(key);
        free(lab);
        key_close();
        break;
    }
    case ID_KEYCANCEL: key_close(); break;
    case ID_REMOVEKEY: {
        const char *k = active_id(G.skeys, G.skey_ids, G.nskeys);
        const char *cred = k ? oc_view_integration_credential(ig, k) : NULL;
        if (cred) oc_app_remove_key(G.oc, cred);
        else if (k) {
            snprintf(line, sizeof line, T(MSG_NO_KEY_STORED), k);
            set(G.notice, MUIA_Text_Contents, (IPTR)line);
        }
        break;
    }
    case ID_PLUGCHECK: oc_app_plugin_check(G.oc); break;
    case ID_PLUGUPDATE: {
        LONG i = XGET(G.splug, MUIA_List_Active);
        if (i >= 0 && i < G.nsplug && *G.splug_ids[i]) {
            const char *t = G.splug_ids[i];
            oc_app_plugin_update(G.oc, &t, 1);
        }
        break;
    }
    case ID_WTCREATE: {
        char *name = cs_to_utf8((const char *)XGET(G.swtname, MUIA_String_Contents));
        oc_app_worktree_create(G.oc, name && *name ? name : NULL, NULL);
        free(name);
        break;
    }
    case ID_WTREMOVE: case ID_WTOPEN: {
        LONG i = XGET(G.swt, MUIA_List_Active);
        if (i < 0 || i >= G.nswt) break;
        if (id == ID_WTREMOVE) oc_app_worktree_remove(G.oc, G.swt_ids[i]);
        else { oc_app_set_location(G.oc, G.swt_ids[i]); refresh_locations(); refresh_rows(); }
        break;
    }
    }
}

static void refresh_tabs(void);
static void show_alerts(void);
static void host_check(void);

static void pump(void)
{
    unsigned w = oc_app_pump(G.oc);
    if (w & (OC_APP_ROWS | OC_APP_CATALOG)) refresh_locations();
    if (w & OC_APP_ROWS) refresh_rows();
    else if (w & OC_APP_SELECTED) refresh_rows();
    if (w & OC_APP_TRANSCRIPT) refresh_transcript();
    if (w & OC_APP_PERMS) refresh_perms();
    if (w & (OC_APP_STATUS | OC_APP_ROWS | OC_APP_TRANSCRIPT)) refresh_status();
    if (w & OC_APP_FORMS) refresh_forms();
    if (w & OC_APP_FOUND) { if (G.ffind_pending) show_found_files(); else show_found(); }
    if (w & OC_APP_DIFF) show_diffs();
    if (w & OC_APP_DIR) show_dir();
    if (w & OC_APP_FILE) show_file();
    if (w & OC_APP_INFO) show_status();
    if (w & (OC_APP_ROWS | OC_APP_TRANSCRIPT | OC_APP_STATUS)) diff_status();
    if (w & OC_APP_CATALOG) refresh_catalog();
    else if (w & (OC_APP_SELECTED | OC_APP_STATUS | OC_APP_TRANSCRIPT)) refresh_choice();
    if (w & OC_APP_NOTICE) { set_text_utf8(G.notice, oc_app_notice(G.oc)); G.notices++; }
    if (w & (OC_APP_TABS | OC_APP_SELECTED | OC_APP_ROWS)) refresh_tabs();
    if (w & OC_APP_ALERT) show_alerts();
    if (w & OC_APP_STATUS) host_check();
}

/* ---------------------------------------------------------------- windows */

static Object *make_connect_window(const char *url)
{
    return WindowObject,
        MUIA_Window_Title, (IPTR)T(MSG_CONNECT_TITLE),
        MUIA_Window_ID, MAKE_ID('O','C','C','N'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(ColGroup(2),
                Child, (IPTR)Label2(T(MSG_SAVED)),
                Child, (IPTR)make_pick(&G.psrv, ID_SRV, T(MSG_NONE)),
                Child, (IPTR)Label2(T(MSG_SERVER)),
                Child, (IPTR)(G.curl = StringObject, StringFrame, MUIA_String_Contents, (IPTR)(url ? url : "http://"),
                    MUIA_String_MaxLen, 256, MUIA_CycleChain, 1, End),
                Child, (IPTR)Label2(T(MSG_PASSWORD)),
                Child, (IPTR)(G.cpw = StringObject, StringFrame, MUIA_String_Secret, TRUE, MUIA_String_MaxLen, 256,
                    MUIA_CycleChain, 1, End),
                Child, (IPTR)Label2(T(MSG_PAIR_CODE)),
                Child, (IPTR)(G.cpair = StringObject, StringFrame, MUIA_String_MaxLen, 64, MUIA_CycleChain, 1, End),
                Child, (IPTR)Label1(T(MSG_REMEMBER)),
                Child, (IPTR)(HGroup, Child, (IPTR)(G.csave = checkmark(TRUE)), Child, (IPTR)HSpace(0), End),
            End),
            /* two lines kept for the reason a connection failed */
            Child, (IPTR)(G.cmsg = TextObject, MUIA_Text_Contents, (IPTR)"\n", End),
            /* keeps the window wide enough to read a whole address and that reason */
            Child, (IPTR)(HGroup, Child, (IPTR)(RectangleObject, MUIA_FixHeight, 1, MUIA_FixWidthTxt,
                (IPTR)"http://a-long-server-name.example.net:4096 and room to spare", End), Child, (IPTR)HSpace(0), End),
            Child, (IPTR)(HGroup, Child, (IPTR)HSpace(0),
                Child, (IPTR)(G.cbtn = SimpleButton(T(MSG_CONNECT))), End),
        End),
    End;
}

/* ---------------------------------------------------------------- clipboard */

#define ID_FTXT MAKE_ID('F','T','X','T')
#define ID_CHRS MAKE_ID('C','H','R','S')

/* Text in the system codeset to clipboard unit 0 as FTXT. 0, or -1. */
static int clip_write(const char *text, long len)
{
    struct IFFHandle *iff = AllocIFF();
    int rc = -1;
    if (!iff) return -1;
    if ((iff->iff_Stream = (IPTR)OpenClipboard(0))) {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_WRITE)) {
            if (!PushChunk(iff, ID_FTXT, ID_FORM, IFFSIZE_UNKNOWN) && !PushChunk(iff, 0, ID_CHRS, IFFSIZE_UNKNOWN)
                && WriteChunkBytes(iff, (APTR)text, len) == len && !PopChunk(iff) && !PopChunk(iff)) rc = 0;
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    return rc;
}

/* The first CHRS chunk on clipboard unit 0 (AllocVec'd copy in *out), its length, or -1. */
static long clip_read(char **out)
{
    struct IFFHandle *iff = AllocIFF();
    long got = -1;
    *out = NULL;
    if (!iff) return -1;
    if ((iff->iff_Stream = (IPTR)OpenClipboard(0))) {
        InitIFFasClip(iff);
        if (!OpenIFF(iff, IFFF_READ)) {
            if (!StopChunk(iff, ID_FTXT, ID_CHRS) && !ParseIFF(iff, IFFPARSE_SCAN)) {
                struct ContextNode *cn = CurrentChunk(iff);
                long size = cn ? cn->cn_Size : 0;
                *out = AllocVec(size + 1, MEMF_ANY);
                if (*out) {
                    got = ReadChunkBytes(iff, *out, size);
                    (*out)[got > 0 ? got : 0] = 0;
                }
            }
            CloseIFF(iff);
        }
        CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    }
    FreeIFF(iff);
    return got;
}

/* The transcript (Markdown) or the last reply of the selected session to the clipboard;
 * "N bytes, read back M" in res. 0, or -1. */
static int copy_text(int reply, char *res, size_t n)
{
    const char *sel = oc_app_selected(G.oc);
    json_t *m = *sel ? oc_store_messages(store(), sel) : NULL;
    oc_buf b = { 0 };
    if (reply) oc_view_last_reply(m, &b);
    else oc_view_transcript(m, G.flags, &b);
    if (!b.p || !b.len) { oc_buf_free(&b); snprintf(res, n, "nothing to copy"); return -1; }
    char *l = cs_to_local(b.p, (long)b.len);
    oc_buf_free(&b);
    if (!l) return -1;
    long len = (long)strlen(l);
    int rc = clip_write(l, len);
    char *back = NULL;
    long got = rc ? -1 : clip_read(&back);
    snprintf(res, n, "%ld bytes, read back %ld%s", len, got, got == len && back && !memcmp(back, l, len) ? "" : ", differs");
    if (back) FreeVec(back);
    free(l);
    if (!rc) G.copies++;
    set(G.notice, MUIA_Text_Contents, (IPTR)T(rc ? MSG_COPY_FAILED : reply ? MSG_REPLY_COPIED : MSG_TRANSCRIPT_COPIED));
    return rc;
}

/* ---------------------------------------------------------------- ARexx port */

static void pump(void);

/* Our commands plus two of the window's own: COPY [REPLY/S] and QUIT. */
#define N_REXX 9
static struct Hook rexx_hooks[N_REXX];
static struct MUI_Command rexx_cmds[N_REXX + 1];

static IPTR rexx_call(int k, Object *app, IPTR *args)
{
    const char *name = rexx_cmds[k].mc_Name;
    /* Zune picks a command by the first word's length, so "P" reaches PROMPT: insist on the
     * whole name */
    struct RexxMsg *rm = (struct RexxMsg *)XGET(app, MUIA_Application_RexxMsg);
    const char *line = rm ? (const char *)rm->rm_Args[0] : "";
    size_t len = strlen(name);
    set(app, MUIA_Application_RexxString, (IPTR)NULL);
    G.rexx_calls++;
    if (Strnicmp((CONST_STRPTR)line, (CONST_STRPTR)name, len) || (line[len] && line[len] != ' ')) return OC_REXX_UNKNOWN;
    int rc;
    if (!G.oc && strcmp(name, "QUIT")) return OC_REXX_ERROR;    /* still in the connect window */
    if (!strcmp(name, "QUIT")) {
        DoMethod(app, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
        return OC_REXX_OK;
    }
    oc_buf b = { 0 };
    if (!strcmp(name, "COPY")) {
        char res[96];
        rc = copy_text(args && args[0], res, sizeof res) ? OC_REXX_ERROR : OC_REXX_OK;
        if (rc == OC_REXX_OK) oc_buf_put(&b, res);
    } else {
        char *arg = args && args[0] ? cs_to_utf8((const char *)args[0]) : NULL;
        rc = oc_rexx_run(G.oc, name, arg, &b);
        free(arg);
        pump();
    }
    if (rc == OC_REXX_OK) {
        /* the one place the ARexx string limit is applied, on the converted text: a result too
         * long for one ARexx string fails (10) with an empty RESULT instead of being cut;
         * COPY REPLY still copies the whole reply whatever its length */
        char *l = cs_to_local(b.p ? b.p : "", -1);
        if (l && oc_rexx_fits(strlen(l))) set(app, MUIA_Application_RexxString, (IPTR)l);
        else rc = OC_REXX_ERROR;    /* too long, or no memory for the converted text */
        free(l);
    }
    oc_buf_free(&b);
    return rc;
}

AROS_UFH3(IPTR, rexx_entry,
          AROS_UFHA(struct Hook *, h, A0),
          AROS_UFHA(Object *, app, A2),
          AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    return rexx_call((int)(IPTR)h->h_Data, app, args);
    AROS_USERFUNC_EXIT
}

static struct MUI_Command *rexx_commands(void)
{
    int k = 0;
    for (; oc_rexx_cmds[k].name && k < N_REXX - 2; k++) {
        rexx_cmds[k].mc_Name = (char *)oc_rexx_cmds[k].name;
        rexx_cmds[k].mc_Template = *oc_rexx_cmds[k].template_ ? (char *)oc_rexx_cmds[k].template_ : NULL;
    }
    rexx_cmds[k].mc_Name = "COPY";
    rexx_cmds[k++].mc_Template = "REPLY/S";
    rexx_cmds[k].mc_Name = "QUIT";
    rexx_cmds[k++].mc_Template = NULL;
    for (int i = 0; i < k; i++) {
        rexx_cmds[i].mc_Parameters = rexx_cmds[i].mc_Template ? 1 : 0;
        rexx_hooks[i].h_Entry = (HOOKFUNC)rexx_entry;
        rexx_hooks[i].h_Data = (APTR)(IPTR)i;
        rexx_cmds[i].mc_Hook = &rexx_hooks[i];
    }
    rexx_cmds[k].mc_Name = NULL;
    return rexx_cmds;
}

/* ---------------------------------------------------------------- tabs */

static void act(ULONG id);

/* the open sessions as a row of buttons above the transcript; rebuilt only when a label,
 * the order or the selection changed */
static void refresh_tabs(void)
{
    if (!G.oc || !G.tabgrp) return;
    const json_t *tabs = oc_app_tabs(G.oc);
    int n = (int)json_array_size(tabs);
    if (n > OC_APP_TABS_MAX) n = OC_APP_TABS_MAX;
    const char *sel = oc_app_selected(G.oc);
    char labels[OC_APP_TABS_MAX][80], ids[OC_APP_TABS_MAX][96];
    int same = n == G.ntabbtn;
    for (int i = 0; i < n; i++) {
        const char *id = json_string_value(json_array_get(tabs, (size_t)i));
        char lab[160];
        char *untitled = cs_to_utf8(T(MSG_UNTITLED));
        oc_view_tab_label(store(), oc_app_listed(G.oc), id, untitled, 22, lab, sizeof lab);
        free(untitled);
        char *l = cs_to_local(lab, -1);
        snprintf(labels[i], sizeof labels[i], "%s%s", !strcmp(id, sel) ? "\33b" : "", l ? l : "?");
        free(l);
        snprintf(ids[i], sizeof ids[i], "%s", id);
        if (same && (strcmp(labels[i], G.tablabels[i]) || strcmp(ids[i], G.tabids[i]))) same = 0;
    }
    if (same) return;
    DoMethod(G.tabgrp, MUIM_Group_InitChange);
    struct List *kids = (struct List *)XGET(G.tabgrp, MUIA_Group_ChildList);
    Object *o, *state = kids ? (Object *)kids->lh_Head : NULL;
    Object *old[OC_APP_TABS_MAX + 2];
    int nold = 0;
    while (state && (o = NextObject(&state)) && nold < OC_APP_TABS_MAX + 2) old[nold++] = o;
    for (int i = 0; i < nold; i++) { DoMethod(G.tabgrp, OM_REMMEMBER, (IPTR)old[i]); MUI_DisposeObject(old[i]); }
    G.ntabbtn = 0;
    for (int i = 0; i < n; i++) {
        int on = !strcmp(ids[i], sel);
        Object *b = TextObject, ButtonFrame, MUIA_Font, MUIV_Font_Button, MUIA_Text_PreParse, (IPTR)"\33c",
            MUIA_Text_Contents, (IPTR)labels[i], MUIA_InputMode, MUIV_InputMode_RelVerify,
            MUIA_Background, on ? MUII_SelectedBack : MUII_ButtonBack, MUIA_CycleChain, 1, End;
        if (!b) continue;
        DoMethod(G.tabgrp, OM_ADDMEMBER, (IPTR)b);
        DoMethod(b, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_TAB0 + i);
        G.tabbtn[G.ntabbtn] = b;
        snprintf(G.tablabels[G.ntabbtn], sizeof G.tablabels[0], "%s", labels[i]);
        snprintf(G.tabids[G.ntabbtn], sizeof G.tabids[0], "%s", ids[i]);
        G.ntabbtn++;
    }
    Object *sp = HSpace(0);
    if (sp) DoMethod(G.tabgrp, OM_ADDMEMBER, (IPTR)sp);
    DoMethod(G.tabgrp, MUIM_Group_ExitChange);
    set(G.tabrow, MUIA_ShowMe, n > 0);
    /* the open tabs are kept per server, so they come back after a restart */
    char line[sizeof G.tabs_saved] = "";
    for (int i = 0; i < n; i++) snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", i ? " " : "", ids[i]);
    if (*G.base && strcmp(line, G.tabs_saved)) {
        snprintf(G.tabs_saved, sizeof G.tabs_saved, "%s", line);
        char *v = strdup(line);
        if (v) { oc_local_set_pick(G.local, G.base, "tabs", v); oc_local_save(G.local); free(v); }
    }
}

static void restore_tabs(void)
{
    const char *saved = oc_local_pick(G.local, G.base, "tabs");
    snprintf(G.tabs_saved, sizeof G.tabs_saved, "%s", saved);
    json_t *ids = json_array();
    char buf[sizeof G.tabs_saved];
    snprintf(buf, sizeof buf, "%s", saved);
    for (char *t = strtok(buf, " "); t; t = strtok(NULL, " ")) json_array_append_new(ids, json_string(t));
    oc_app_open_tabs(G.oc, ids);
    json_decref(ids);
}

/* ---------------------------------------------------------------- notifications */

/* application.library, when the system has it: a pop-up for a session that finished or asks
 * for something while its window is not in front; double-clicking it opens the session */
static void app_register(void)
{
    ApplicationBase = OpenLibrary((CONST_STRPTR)"application.library", 0);
    if (!ApplicationBase) return;
    struct TagItem t[] = { { REGAPP_Description, (IPTR)"OpenCode client" }, { TAG_DONE, 0 } };
    G.appid = RegisterApplicationA((CONST_STRPTR)"OpenCode", t);
    if (!G.appid) return;
    struct TagItem g[] = { { APPATTR_Port, (IPTR)&G.appport }, { TAG_DONE, 0 } };
    GetApplicationAttrsA(G.appid, g);
}

static void app_unregister(void)
{
    if (G.appid) UnregisterApplicationA(G.appid, NULL);
    if (ApplicationBase) CloseLibrary(ApplicationBase);
    G.appid = 0;
    G.appport = NULL;
    ApplicationBase = NULL;
}

static void to_front(void)
{
    set(G.win, MUIA_Window_Open, TRUE);
    DoMethod(G.win, MUIM_Window_ToFront);
    set(G.win, MUIA_Window_Activate, TRUE);
}

/* 1 when the user asked to quit through the application */
static int app_messages(void)
{
    int quit = 0;
    struct ApplicationMsg *m;
    while (G.appport && (m = (struct ApplicationMsg *)GetMsg(G.appport))) {
        if (m->type == APPLIBMT_CustomMsg) {
            const char *sid = ((struct ApplicationCustomMsg *)m)->customMsg;
            if (sid && *sid && G.oc) { oc_app_select(G.oc, sid); G.alert_clicks++; }
            to_front();
        } else if (m->type == APPLIBMT_ToFront || m->type == APPLIBMT_Unhide) to_front();
        else if (m->type == APPLIBMT_Quit || m->type == APPLIBMT_ForceQuit) quit = 1;
        ReplyMsg(&m->msg);
    }
    return quit;
}

static void show_alerts(void)
{
    json_t *x;
    while ((x = oc_app_take_alert(G.oc))) {
        const char *sid = json_string_value(json_object_get(x, "session")) ?: "";
        const char *kind = json_string_value(json_object_get(x, "kind")) ?: "";
        G.alerts++;
        int watching = XGET(G.win, MUIA_Window_Activate) && !strcmp(sid, oc_app_selected(G.oc));
        if (watching && !G.notify_all) { json_decref(x); continue; }
        const char *text = T(!strcmp(kind, "finished") ? MSG_ALERT_FINISHED :
                             !strcmp(kind, "permission") ? MSG_ALERT_PERMISSION : MSG_ALERT_QUESTION);
        char *title = cs_to_local(json_string_value(json_object_get(x, "title")) ?: "OpenCode", -1);
        char t64[APPNOTIFY_TITLE_MAX], t160[APPNOTIFY_TEXT_MAX];
        snprintf(t64, sizeof t64, "%s", title ? title : "OpenCode");
        snprintf(t160, sizeof t160, "%s", text);
        ULONG rc = 1;
        if (G.appid) {
            struct TagItem t[] = { { APPNOTIFY_Title, (IPTR)t64 }, { APPNOTIFY_Text, (IPTR)t160 },
                                   { APPNOTIFY_PubScreenName, (IPTR)"FRONT" }, { APPNOTIFY_BackMsg, (IPTR)sid },
                                   { APPNOTIFY_CloseOnDC, TRUE }, { TAG_DONE, 0 } };
            rc = NotifyA(G.appid, t);
        }
        char line[300];
        snprintf(line, sizeof line, T(MSG_ALERT_FMT), t64, t160);
        if (rc != APPNOTIFY_OK_MSGQUEUED) set(G.notice, MUIA_Text_Contents, (IPTR)line);   /* no pop-up: the notice line */
        G.notified++;
        snprintf(G.last_alert, sizeof G.last_alert, "%s %s", kind, G.appid ? (rc == 0 ? "pop-up" : "refused") : "notice");
        free(title);
        json_decref(x);
    }
}

/* ---------------------------------------------------------------- dropped files */

static struct Hook drop_hook;

/* a file from this machine, dropped on the window: attached inline to the next prompt that
 * names it, and named in the composer */
static void drop_path(const char *path)
{
    const char *name = (const char *)FilePart((CONST_STRPTR)path);
    char line[300];
    BPTR lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    int dir = lock && fib && Examine(lock, fib) && fib->fib_DirEntryType > 0;
    if (fib) FreeDosObject(DOS_FIB, fib);
    if (lock) UnLock(lock);
    if (dir || !*name) {
        snprintf(line, sizeof line, T(MSG_DROP_FOLDER_FMT), path);
        set(G.notice, MUIA_Text_Contents, (IPTR)line);
        return;
    }
    BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
    size_t cap = 65536, len = 0;
    char *buf = fh ? malloc(cap) : NULL;
    int too_big = 0;
    while (buf) {
        if (len == cap) {
            if (cap > (size_t)OC_APP_ATTACH_MAX) { too_big = 1; break; }
            char *nb = realloc(buf, cap * 2);
            if (!nb) { free(buf); buf = NULL; break; }
            buf = nb;
            cap *= 2;
        }
        LONG got = Read(fh, buf + len, (LONG)(cap - len));
        if (got <= 0) break;
        len += (size_t)got;
    }
    if (fh) Close(fh);
    char *uname = cs_to_utf8(name);
    int rc = buf && !too_big && len <= (size_t)OC_APP_ATTACH_MAX && uname ? oc_app_attach(G.oc, uname, NULL, buf, len) : -1;
    free(buf);
    free(uname);
    if (rc) {
        snprintf(line, sizeof line, T(too_big || len > (size_t)OC_APP_ATTACH_MAX ? MSG_DROP_TOO_BIG_FMT : MSG_DROP_UNREADABLE_FMT), name);
        set(G.notice, MUIA_Text_Contents, (IPTR)line);
        return;
    }
    /* "@name " at the end of the composer */
    const char *t = (const char *)XGET(G.input, MUIA_String_Contents);
    char *c = malloc(strlen(t ? t : "") + strlen(name) + 4);
    if (c) {
        size_t tl = strlen(t ? t : "");
        sprintf(c, "%s%s@%s ", t ? t : "", tl && t[tl - 1] != ' ' ? " " : "", name);
        set(G.input, MUIA_String_Contents, (IPTR)c);
        free(c);
    }
    snprintf(line, sizeof line, T(MSG_DROPPED_FMT), name);
    set(G.notice, MUIA_Text_Contents, (IPTR)line);
    snprintf(G.last_drop, sizeof G.last_drop, "%s %lu bytes", name, (unsigned long)len);
    G.drops++;
    set(G.win, MUIA_Window_ActiveObject, (IPTR)G.input);
}

AROS_UFH3(IPTR, drop_entry,
          AROS_UFHA(struct Hook *, h, A0),
          AROS_UFHA(Object *, obj, A2),
          AROS_UFHA(IPTR *, params, A1))
{
    AROS_USERFUNC_INIT
    (void)h; (void)obj;
    struct AppMessage *am = (struct AppMessage *)params[0];
    for (LONG i = 0; am && G.oc && i < am->am_NumArgs; i++) {
        struct WBArg *wa = &am->am_ArgList[i];
        char path[1024];
        if (!NameFromLock(wa->wa_Lock, (STRPTR)path, sizeof path)) continue;
        if (wa->wa_Name && *wa->wa_Name) AddPart((STRPTR)path, wa->wa_Name, sizeof path);
        drop_path(path);
    }
    return 0;
    AROS_USERFUNC_EXIT
}

/* ---------------------------------------------------------------- menus */

static Object *menu_item(const char *title, const char *key, ULONG id)
{
    return MenuitemObject, MUIA_Menuitem_Title, (IPTR)title, MUIA_Menuitem_Shortcut, (IPTR)key, MUIA_UserData, id, End;
}

static Object *make_menus(void)
{
    return MenustripObject,
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)T(MSG_MENU_PROJECT),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_NEW), "N", ID_NEW),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_CHANGES), "D", ID_DIFF),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_FILES), "F", ID_FILES),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_STATUS), "T", ID_STATUS),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_UPDATE), NULL, ID_UPDATE),
            MUIA_Family_Child, (IPTR)(MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_QUIT), "Q", MUIV_Application_ReturnID_Quit),
        End),
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)T(MSG_MENU_EDIT),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_COPYT), "Y", ID_COPYT),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_COPYR), "L", ID_COPYR),
        End),
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)T(MSG_MENU_SESSION),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_ABORT), "B", ID_ABORT),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_FIND), "@", ID_FIND),
            MUIA_Family_Child, (IPTR)(MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_NEXTTAB), ".", ID_TABNEXT),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_PREVTAB), ",", ID_TABPREV),
            MUIA_Family_Child, (IPTR)menu_item(T(MSG_MENU_CLOSETAB), "W", ID_TABCLOSE),
        End),
    End;
}

static Object *make_main_window(void)
{
    Object *bnew, *bsend, *babort, *bonce, *balways, *breject, *bdiff, *bfiles, *bstat, *bclosetab;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode",
        /* no MUIA_Window_ID: the main window always opens filling the screen below its title
         * bar, so Zune knows its size from the start (a ChangeWindowBox after opening raced
         * with the first relayout and was undone) */
        MUIA_Window_LeftEdge, 0,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Delta(0),
        MUIA_Window_Width, MUIV_Window_Width_Screen(100),
        MUIA_Window_Height, MUIV_Window_Height_Screen(100),
        MUIA_Window_Menustrip, (IPTR)make_menus(),
        MUIA_Window_AppWindow, TRUE,          /* files dropped from Wanderer are attached */
        WindowContents, (IPTR)(HGroup,
            Child, (IPTR)(VGroup, MUIA_HorizWeight, 30,
                Child, (IPTR)(HGroup,
                    Child, (IPTR)Label2(T(MSG_SEARCH)),
                    Child, (IPTR)(G.search = StringObject, StringFrame, MUIA_String_MaxLen, 120, MUIA_CycleChain, 1, End),
                End),
                Child, (IPTR)make_pick(&G.pproj, ID_PROJECT, T(MSG_ALL_PROJECTS)),
                Child, (IPTR)make_pick(&G.ploc, ID_LOC, T(MSG_WHOLE_PROJECT)),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)Label2(T(MSG_FOLDER)),
                    Child, (IPTR)(G.locstr = StringObject, StringFrame, MUIA_String_MaxLen, 380, MUIA_CycleChain, 1, End),
                End),
                Child, (IPTR)(ListviewObject, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.list = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)(bnew = SimpleButton(T(MSG_NEW_SESSION_BTN))),
                    Child, (IPTR)(bdiff = SimpleButton(T(MSG_CHANGES_BTN))),
                    Child, (IPTR)(bfiles = SimpleButton(T(MSG_FILES_BTN))),
                    Child, (IPTR)(bstat = SimpleButton(T(MSG_STATUS_BTN))),
                End),
            End),
            Child, (IPTR)BalanceObject, End,
            Child, (IPTR)(VGroup, MUIA_HorizWeight, 100,
                /* tabs: the open sessions, rebuilt by refresh_tabs() */
                Child, (IPTR)(G.tabrow = HGroup, MUIA_ShowMe, FALSE,
                    Child, (IPTR)(G.tabgrp = HGroup, MUIA_Group_Spacing, 2, MUIA_HorizWeight, 1000,
                        Child, (IPTR)HSpace(0), End),
                    Child, (IPTR)(bclosetab = SimpleButton(T(MSG_CLOSE_TAB_BTN))),
                End),
                Child, (IPTR)(HGroup, MUIA_Group_Spacing, 0,
                    Child, (IPTR)(G.tr = NewObject(G.trc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text,
                        MUIA_Background, MUII_ReadListBack, MUIA_FillArea, FALSE, TAG_DONE)),
                    Child, (IPTR)(G.prop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                End),
                Child, (IPTR)(G.permgrp = HGroup, MUIA_ShowMe, FALSE, GroupFrame,
                    Child, (IPTR)(G.permtext = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(bonce = SimpleButton(T(MSG_ONCE))),
                    Child, (IPTR)(balways = SimpleButton(T(MSG_ALWAYS))),
                    Child, (IPTR)(breject = SimpleButton(T(MSG_REJECT))),
                End),
                /* the composer: framed and titled so it is plain where a prompt goes */
                Child, (IPTR)(VGroup, GroupFrameT(T(MSG_ASK_TITLE)),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(TextObject, MUIA_Text_Contents, (IPTR)T(MSG_PROMPT), MUIA_HorizWeight, 0, End),
                        Child, (IPTR)(G.input = StringObject, StringFrame, MUIA_String_MaxLen, 4096,
                            MUIA_CycleChain, 1, MUIA_HorizWeight, 500, End),
                        Child, (IPTR)(bsend = SimpleButton(T(MSG_SEND))),
                        Child, (IPTR)(babort = SimpleButton(T(MSG_ABORT))),
                    End),
                    Child, (IPTR)(HGroup,
                        /* widths follow the values: an agent name is one word, a model
                         * id is long, and a pop-up list is only as wide as its button, so
                         * commands, files and history get room for their entries */
                        Child, (IPTR)Label1(T(MSG_AGENT)),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 12,
                            Child, (IPTR)make_pick(&G.pagent, ID_AGENT, T(MSG_DEFAULT_AGENT)),
                        End),
                        Child, (IPTR)Label1(T(MSG_MODEL)),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 100,
                            Child, (IPTR)make_pick(&G.pmodel, ID_MODEL, T(MSG_DEFAULT_MODEL)),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 45,
                            Child, (IPTR)make_pick(&G.pcmd, ID_CMD, "/"),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 45,
                            Child, (IPTR)make_pick(&G.pfile, ID_FILE, "@"),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 60,
                            Child, (IPTR)make_pick(&G.phist, ID_HIST, T(MSG_HISTORY)),
                        End),
                    End),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)(G.status = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                    Child, (IPTR)(G.tools = checkmark(FALSE)),
                    Child, (IPTR)Label1(T(MSG_FULL_OUTPUT)),
                End),
                Child, (IPTR)(G.notice = TextObject, MUIA_Text_Contents, (IPTR)"", End),
            End),
        End),
    End;
    if (!w) return NULL;
    set(w, MUIA_Window_ActiveObject, (IPTR)G.input);
    DoMethod(G.tr, MUIM_Transcript_SetProp, (IPTR)G.prop);
    wire_pick(&G.pproj, ID_PROJECT);
    wire_pick(&G.ploc, ID_LOC);
    DoMethod(G.search, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SEARCH);
    DoMethod(bdiff, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_DIFF);
    DoMethod(bfiles, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FILES);
    DoMethod(bstat, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_STATUS);
    DoMethod(G.locstr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_LOCTYPE);
    wire_pick(&G.pagent, ID_AGENT);
    wire_pick(&G.pmodel, ID_MODEL);
    wire_pick(&G.pcmd, ID_CMD);
    wire_pick(&G.phist, ID_HIST);
    wire_pick(&G.pfile, ID_FILE);
    /* the @ pop-up's button searches first; the list opens when the answer arrives */
    Object *fbtn = (Object *)XGET(G.pfile.pop, MUIA_Popstring_Button);
    if (fbtn) {
        set(G.pfile.pop, MUIA_Popstring_Toggle, FALSE);
        DoMethod(fbtn, MUIM_KillNotify, MUIA_Pressed);
        DoMethod(fbtn, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_FIND);
    }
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
    DoMethod(G.tr, MUIM_Notify, MUIA_Transcript_Clicked, MUIV_EveryTime, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_TCLICK);
    DoMethod(bclosetab, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_TABCLOSE);
    /* a file dropped on the prompt, the transcript or the session list */
    drop_hook.h_Entry = (HOOKFUNC)drop_entry;
    Object *targets[] = { G.input, G.tr, G.list };
    for (int i = 0; i < 3; i++)
        DoMethod(targets[i], MUIM_Notify, MUIA_AppMessage, MUIV_EveryTime, (IPTR)targets[i], 3, MUIM_CallHook,
                 (IPTR)&drop_hook, MUIV_TriggerValue);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2,
             MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    set(w, MUIA_Window_ActiveObject, (IPTR)G.input);
    return w;
}

/* the main window always opens filling the screen below its title bar, whatever size was
 * saved for it last time */
static void maximize(Object *win)
{
    struct Window *w = (struct Window *)XGET(win, MUIA_Window_Window);
    if (!w || !w->WScreen) return;
    struct Screen *scr = w->WScreen;
    WORD top = scr->BarHeight + 1;
    if (w->LeftEdge == 0 && w->TopEdge == top && w->Width == scr->Width && w->Height == scr->Height - top) return;
    ChangeWindowBox(w, 0, top, scr->Width, scr->Height - top);
    /* Intuition applies the box later; let Zune see the new size before anything relayouts,
     * or its next relayout sizes the window back */
    for (int i = 0; i < 50 && !(w->TopEdge == top && w->Height == scr->Height - top); i++) Delay(1);
    DoMethod(G.app, MUIM_Application_InputBuffered);
}

/* ---------------------------------------------------------------- connect */

/* 0, or why it failed (enum oc_why) */
static int start(const char *url, const char *pw)
{
    oc_core_cfg cfg = { .base = url, .password = pw && *pw ? pw : NULL };
    G.oc = oc_app_new(&cfg);
    if (!G.oc) return OC_WHY_START;
    /* the last picks for this server, for every new session */
    snprintf(G.base, sizeof G.base, "%s", url);
    if (*oc_local_pick(G.local, G.base, "agent")) oc_app_set_agent(G.oc, oc_local_pick(G.local, G.base, "agent"));
    if (*oc_local_pick(G.local, G.base, "model")) oc_app_set_model(G.oc, oc_local_pick(G.local, G.base, "model"));
    restore_tabs();
    oc_events_signal(oc_app_core(G.oc), FindTask(NULL), G.sigbit);
    if (oc_app_connect(G.oc)) {
        int why = oc_connect_why(oc_app_core(G.oc));
        oc_app_free(G.oc);
        G.oc = NULL;
        return why ? why : OC_WHY_START;
    }
    return 0;
}

static const char *why_text(int why)
{
    switch (why) {
    case OC_WHY_NO_STACK: return T(MSG_WHY_NO_STACK);
    case OC_WHY_ADDRESS: return T(MSG_WHY_ADDRESS);
    case OC_WHY_NO_HOST: return T(MSG_WHY_NO_HOST);
    case OC_WHY_NO_SERVER: return T(MSG_WHY_NO_SERVER);
    case OC_WHY_PASSWORD: return T(MSG_WHY_PASSWORD);
    case OC_WHY_SERVER: return T(MSG_WHY_SERVER);
    case OC_WHY_NOT_OPENCODE: return T(MSG_WHY_NOT_OPENCODE);
    default: return T(MSG_CANT_START);
    }
}

/* a pick is saved per server, so it also holds after a restart */
static void keep_pick(const char *kind, const char *id)
{
    if (!*G.base) return;
    char *v = strdup(id);
    if (!v) return;
    oc_local_set_pick(G.local, G.base, kind, v);
    if (oc_local_save(G.local)) printf("OpenCode: could not save %s\n", oc_local_path());
    free(v);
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
        /* a refresh clears the list, which sends this with no row active: not a choice */
        LONG a = XGET(G.list, MUIA_List_Active);
        if (a >= 0 && a < G.nids && strcmp(G.ids[a], oc_app_selected(G.oc))) oc_app_select(G.oc, G.ids[a]);
        break;
    }
    case ID_NEW: oc_app_new_session(G.oc, NULL); break;
    case ID_SEND: act_send(); break;
    case ID_PROJECT: {
        oc_view_item *it = pick_active(&G.pproj);
        oc_app_set_project(G.oc, it ? it->id : NULL);
        if (it) set_text_utf8(G.pproj.text, it->label);
        else set(G.pproj.text, MUIA_Text_Contents, (IPTR)T(MSG_ALL_PROJECTS));
        refresh_locations();
        break;
    }
    case ID_AGENT: {
        oc_view_item *it = pick_active(&G.pagent);
        if (it && oc_app_set_agent(G.oc, it->id) == 0) { set_text_utf8(G.pagent.text, it->label); keep_pick("agent", it->id); }
        break;
    }
    case ID_MODEL: {
        oc_view_item *it = pick_active(&G.pmodel);
        if (it && oc_app_set_model(G.oc, it->id) == 0) { set_text_utf8(G.pmodel.text, it->label); keep_pick("model", it->id); }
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
    case ID_FIND: start_find(); break;
    case ID_FILE: use_file(); break;
    case ID_FORMCHANGE: case ID_FORMOK: case ID_FORMCANCEL: form_act(id); break;
    case ID_POPCLOSE:
        close_idle_picks();
        break;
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
    case ID_LOC: {
        oc_view_item *it = pick_active(&G.ploc);
        oc_app_set_location(G.oc, it ? it->id : NULL);
        set(G.locstr, MUIA_String_Contents, (IPTR)"");
        refresh_locations();
        refresh_rows();
        break;
    }
    case ID_LOCTYPE: {
        char *u = cs_to_utf8((const char *)XGET(G.locstr, MUIA_String_Contents));
        if (u && use_typed_location(u) == 0) refresh_rows();
        free(u);
        break;
    }
    case ID_SEARCH: {
        char *u = cs_to_utf8((const char *)XGET(G.search, MUIA_String_Contents));
        oc_app_set_search(G.oc, u);
        free(u);
        break;
    }
    case ID_DIFF: set(G.dwin, MUIA_Window_Open, TRUE); request_diff(); break;
    case ID_DSRC: request_diff(); break;
    case ID_DSIDES: DoMethod(G.dview, MUIM_DiffView_Sides, XGET(G.dsides, MUIA_Selected)); break;
    case ID_DFILE: show_diff_file(XGET(G.dfiles, MUIA_List_Active)); break;
    case ID_DREVERT: {
        const char *t = oc_app_last_turn(G.oc);
        if (t) oc_app_revert(G.oc, t);
        break;
    }
    case ID_DUNDO: oc_app_unrevert(G.oc); break;
    case ID_DKEEP: oc_app_revert_commit(G.oc); break;
    case ID_DCLOSE: set(G.dwin, MUIA_Window_Open, FALSE); break;
    case ID_FILES:
        set(G.fwin, MUIA_Window_Open, TRUE);
        oc_app_list_dir(G.oc, oc_app_dir_path(G.oc));
        break;
    case ID_FPICK: pick_entry(); break;
    case ID_FUP: {
        char up[512];
        snprintf(up, sizeof up, "%s", oc_app_dir_path(G.oc));
        char *s = strrchr(up, '/');
        if (s) *s = 0; else up[0] = 0;
        oc_app_list_dir(G.oc, up);
        break;
    }
    case ID_FFIND: {
        char *u = cs_to_utf8((const char *)XGET(G.ffind, MUIA_String_Contents));
        if (u && *u && oc_app_find(G.oc, u) == 0) G.ffind_pending = 1;
        free(u);
        break;
    }
    case ID_FCLOSE: set(G.fwin, MUIA_Window_Open, FALSE); break;
    case ID_STATUS: set(G.swin, MUIA_Window_Open, TRUE); oc_app_info_refresh(G.oc); break;
    case ID_SREFRESH: oc_app_info_refresh(G.oc); break;
    case ID_SCONNECT: case ID_SDISCONNECT: mcp_act(id == ID_SCONNECT); break;
    case ID_SFILE:
        /* the working copy in the Changes window */
        nnset(G.dsrc, MUIA_Cycle_Active, 1);
        set(G.dwin, MUIA_Window_Open, TRUE);
        request_diff();
        break;
    case ID_SCLOSE: set(G.swin, MUIA_Window_Open, FALSE); break;
    case ID_COPYT: case ID_COPYR: { char r[96]; copy_text(id == ID_COPYR, r, sizeof r); break; }
    case ID_TCLICK: toggle_line((long)XGET(G.tr, MUIA_Transcript_Clicked)); break;
    case ID_TOOLS:
        G.flags = XGET(G.tools, MUIA_Selected) ? OC_VIEW_TOOLS_FULL | OC_VIEW_REASONING : 0;
        refresh_transcript();
        break;
    case ID_TABCLOSE: oc_app_close_tab(G.oc, oc_app_selected(G.oc)); break;
    case ID_TABNEXT: case ID_TABPREV: {
        const char *n = oc_app_tab_next(G.oc, id == ID_TABNEXT ? 1 : -1);
        if (n) { char k[96]; snprintf(k, sizeof k, "%s", n); oc_app_select(G.oc, k); }
        break;
    }
    case ID_SETKEY: case ID_KEYSAVE: case ID_KEYCANCEL: case ID_REMOVEKEY: case ID_PLUGCHECK: case ID_PLUGUPDATE:
    case ID_WTCREATE: case ID_WTREMOVE: case ID_WTOPEN:
        status_act(id);
        break;
    default:
        if (id >= ID_TAB0 && id < ID_TAB0 + OC_APP_TABS_MAX && (int)(id - ID_TAB0) < G.ntabbtn) {
            char k[96];
            snprintf(k, sizeof k, "%s", G.tabids[id - ID_TAB0]);
            oc_app_select(G.oc, k);
        }
        break;
    }
}

static ULONG now_s(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return ds.ds_Days * 86400 + ds.ds_Minute * 60 + ds.ds_Tick / 50;
}

/* ---------------------------------------------------------------- self-update (oc_update.h)
 * The check and the download run on their own task (curl blocks); when it ends it signals the
 * main loop through G.sigbit and upd_poll() asks the user. Installing is OCUpdate's job: it runs
 * after this program has ended (APPLY WAIT RUN) and starts the new version. */
#ifndef OC_UPDATE_TARGET
#define OC_UPDATE_TARGET "aros-x86_64"
#endif
static char UPD_DIR[512] = "PROGDIR:";   /* the program's folder by name (main), for OCUpdate */
#define UPD_EVERY (24 * 60 * 60)

static struct {
    oc_update_cfg cfg;
    oc_task *task;
    struct Task *main;
    volatile int done;
    int stage;                  /* 1 check, 2 download */
    int manual, autotest;       /* asked from the menu; UPDATE/S answers the requesters itself */
    int rc;
    oc_update u;
    char err[512];
    ULONG last;
    char result[160];
    int quiet;                  /* SECS runs: no host requester */
    int held;                   /* a found update waits for the server's version (upd_poll) */
    char host_seen[32];         /* the server version last checked against OC_HOST_MIN/MAX */
    char host_result[80];
} U;

static LONG upd_ask(const char *gadgets, const char *fmt, ...);

/* the server's version against this build's range (oc_version.h), once per version seen */
static void host_check(void)
{
    const char *v = oc_app_server_version(G.oc);
    if (!*v || !strcmp(v, U.host_seen)) return;
    snprintf(U.host_seen, sizeof U.host_seen, "%s", v);
    int r = oc_update_host_check(OC_HOST_MIN, OC_HOST_MAX, v);
    snprintf(U.host_result, sizeof U.host_result, "server %s %s", v, r < 0 ? "too old" : r > 0 ? "too new" : "in range");
    if (r && !U.quiet && !U.autotest)
        upd_ask(T(MSG_UPDATE_OK), T(r < 0 ? MSG_HOST_OLD : MSG_HOST_NEW), v, r < 0 ? OC_HOST_MIN : OC_HOST_MAX);
}

static void upd_run(oc_task *self, void *arg)
{
    (void)arg;
    oc_task_ready(self);
    char url[1024], ca[600];
    const char *cafile = oc_update_cafile(&U.cfg, UPD_DIR, ca, sizeof ca);
    if (U.stage == 1) {
        oc_update_feed_url(&U.cfg, OC_UPDATE_TARGET, url, sizeof url);
        U.rc = oc_update_check(url, cafile, oc_update_pubkey, U.cfg.channel, OC_UPDATE_TARGET, OC_APP_VERSION,
                               &U.u, U.err, sizeof U.err);
    } else {
        U.rc = oc_update_fetch(&U.u, cafile, UPD_DIR, U.err, sizeof U.err);
    }
    U.done = 1;
    Signal(U.main, 1UL << G.sigbit);
}

static void upd_start(int stage)
{
    if (U.task || U.held) return;
    U.stage = stage;
    U.done = 0;
    U.err[0] = 0;
    U.task = oc_task_start("OpenCode update", upd_run, NULL);
    if (!U.task) { U.rc = -1; snprintf(U.err, sizeof U.err, "no task"); U.done = 1; }
}

static LONG upd_ask(const char *gadgets, const char *fmt, ...)
{
    if (U.autotest) return 1;
    char text[2400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    Object *w = XGET(G.win, MUIA_Window_Open) ? G.win : NULL;
    return MUI_RequestA(G.app, w, 0, (STRPTR)T(MSG_UPDATE_TITLE), (STRPTR)gadgets, (STRPTR)"%s", (APTR)&(IPTR){ (IPTR)text });
}

/* start OCUpdate to install the ready update once this program has ended */
static int upd_install(void)
{
    char exe[600], cmd[1300];
    snprintf(exe, sizeof exe, "%s", UPD_DIR);
    AddPart((STRPTR)exe, (CONST_STRPTR)"OCUpdate", sizeof exe);
    snprintf(cmd, sizeof cmd, "\"%s\" APPLY WAIT RUN \"DIR=%s\"", exe, UPD_DIR);
    BPTR in = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE), out = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    LONG r = SystemTags((CONST_STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Asynch, TRUE, TAG_END);
    if (r == -1) { Close(in); Close(out); return -1; }
    return 0;
}

/* a newer version was found: ask (or refuse when the server is too old for it) */
static void upd_offer(void)
{
    char notes[1500];
    snprintf(notes, sizeof notes, "%s", U.u.notes ? U.u.notes : "");
    const char *sv = G.oc ? oc_app_server_version(G.oc) : "";
    snprintf(U.result, sizeof U.result, "found %s", U.u.version);
    if (oc_update_host_check(U.u.host_min, "", sv) < 0) {
        snprintf(U.result, sizeof U.result, "found %s, needs server %s", U.u.version, U.u.host_min);
        upd_ask(T(MSG_UPDATE_OK), T(MSG_UPDATE_HOST), U.u.version, U.u.host_min, sv);
        oc_update_clear(&U.u);
    } else if (upd_ask(T(MSG_UPDATE_GET), T(MSG_UPDATE_AVAILABLE), U.u.version, OC_APP_VERSION, notes) == 1) upd_start(2);
    else oc_update_clear(&U.u);
}

/* after a G.sigbit wake: 1 when the program should end (the user chose to restart) */
static int upd_poll(void)
{
    if (U.held) {
        /* the offer waits (up to 30 s) for the server's version, to check the update's host_min */
        if (!G.oc || *oc_app_server_version(G.oc) || now_s() - U.last >= 30) { U.held = 0; upd_offer(); }
        return 0;
    }
    if (!U.task || !U.done) return 0;
    oc_task_join(U.task);
    U.task = NULL;
    U.last = now_s();
    if (U.stage == 1) {
        if (U.rc == 1) {
            if (*U.u.host_min && G.oc && !*oc_app_server_version(G.oc)) U.held = 1;
            else upd_offer();
        } else {
            if (U.rc == 0) snprintf(U.result, sizeof U.result, "up to date");
            else snprintf(U.result, sizeof U.result, "check failed: %.120s", U.err);
            if (U.manual && U.rc == 0) upd_ask(T(MSG_UPDATE_OK), T(MSG_UPDATE_NONE), OC_APP_VERSION, U.cfg.channel);
            else if (U.manual) upd_ask(T(MSG_UPDATE_OK), T(MSG_UPDATE_FAILED), U.err);
            U.manual = 0;
        }
        return 0;
    }
    char ver[32];
    snprintf(ver, sizeof ver, "%s", U.u.version);
    oc_update_clear(&U.u);
    U.manual = 0;
    if (U.rc) {
        snprintf(U.result, sizeof U.result, "download failed: %.120s", U.err);
        upd_ask(T(MSG_UPDATE_OK), T(MSG_UPDATE_FAILED), U.err);
        return 0;
    }
    snprintf(U.result, sizeof U.result, "%s ready", ver);
    if (upd_ask(T(MSG_UPDATE_RESTART), T(MSG_UPDATE_READY), ver) == 1 && upd_install() == 0) {
        snprintf(U.result, sizeof U.result, "%s ready, restarting", ver);
        return 1;
    }
    return 0;
}

int main(void)
{
    oc_crash_install("OpenCode", VERSION);
    /* URL, PASSWORD, SECS, PROMPT, SAVE, AUTOFORM, FIND, TOGGLE, FOLDER, DIFF, REVERT, FILE, SEARCH, STATUS, MCP,
     * LANG (15), DROP (16), ALERTS (17), KEYTEST (18), WORKTREE (19), PLUGINS (20), TABS (21), UPDATE (22) */
    IPTR args[23] = { 0 };
    struct RDArgs *rda = ReadArgs("URL,PASSWORD/K,SECS/K/N,PROMPT/K,SAVE/S,AUTOFORM/S,FIND/K,TOGGLE/S,FOLDER/K,DIFF/K,REVERT/S,FILE/K,SEARCH/K,STATUS/S,MCP/K,"
                                  "LANG/K,DROP/K,ALERTS/S,KEYTEST/K,WORKTREE/K,PLUGINS/S,TABS/S,UPDATE/S",
                                  (IPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), "OpenCode"); return 10; }
    const char *url = (const char *)args[0], *pw = (const char *)args[1], *prompt = (const char *)args[3];
    LONG secs = args[2] ? *(LONG *)args[2] : 0;
    const char *find = (const char *)args[6];
    G.autoform = args[5] != 0;
    G.notify_all = args[17] != 0;
    const char *drop = (const char *)args[16], *keytest = (const char *)args[18], *wtname = (const char *)args[19];
    int statusish = args[13] || args[14] || keytest || wtname || args[20];
    /* a downloaded update is installed before anything opens: OCUpdate applies it and starts
     * the new version (without this run's arguments) */
    if (!NameFromLock(GetProgramDir(), (STRPTR)UPD_DIR, sizeof UPD_DIR)) snprintf(UPD_DIR, sizeof UPD_DIR, "PROGDIR:");
    char ready[64];
    if (!secs && oc_update_ready(UPD_DIR, ready, sizeof ready) && upd_install() == 0) {
        printf("OpenCode: installing %s\n", ready);
        FreeArgs(rda);
        return 0;
    }
    open_catalog((const char *)args[15]);
    G.autotoggle = args[7] != 0;
    G.toggled = json_object();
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
    G.dvc = DiffView_Create();
    if (G.sigbit < 0 || !G.trc || !G.dvc) { printf("OpenCode: no signal or class\n"); goto out; }

    G.app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"OpenCode",
        MUIA_Application_Version, (IPTR)vers,
        MUIA_Application_Copyright, (IPTR)"MIT",
        MUIA_Application_Description, (IPTR)"OpenCode client for AROS",
        MUIA_Application_Base, (IPTR)"OPENCODE",
        MUIA_Application_Commands, (IPTR)rexx_commands(),
    End;
    if (!G.app) { printf("OpenCode: no application object\n"); goto out; }
    G.win = make_main_window();
    if (!G.win) { printf("OpenCode: no main window\n"); goto out; }
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.win);
    G.dwin = make_diff_window();
    G.fwin = make_files_window();
    G.swin = make_status_window();
    G.kwin = make_key_window();
    if (!G.dwin || !G.fwin || !G.swin || !G.kwin) { printf("OpenCode: no diff, files, status or key window\n"); goto out; }
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.kwin);
    app_register();
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.dwin);
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.fwin);
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.swin);
    refresh_history();
    U.main = FindTask(NULL);
    oc_update_cfg_load(&U.cfg);
    U.autotest = args[22] != 0;
    U.quiet = secs != 0;
    if ((U.cfg.check && !secs) || U.autotest) upd_start(1);

    int connected = 0, folder_done = 0, why = 0;
    if (url && *url && (why = start(url, pw)) == 0) {
        connected = 1;
        if (args[4]) remember(url, pw ? pw : "");
    } else {
        G.cwin = make_connect_window(url);
        if (!G.cwin) goto out;
        DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.cwin);
        wire_pick(&G.psrv, ID_SRV);
        fill_servers();
        if (why) set(G.cmsg, MUIA_Text_Contents, (IPTR)why_text(why));
        DoMethod(G.cbtn, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_CONNECT);
        DoMethod(G.cwin, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
        DoMethod(G.cpw, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, ID_CONNECT);
        DoMethod(G.curl, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, (IPTR)G.app, 2,
                 MUIM_Application_ReturnID, ID_CONNECT);
        set(G.cwin, MUIA_Window_Open, TRUE);
    }
    if (connected) { set(G.win, MUIA_Window_Open, TRUE); maximize(G.win); refresh_transcript(); refresh_status(); }

    ULONG t0 = now_s(), sigs = 0;
    int prompted = 0, tabstage = 0, tabprev_ok = 0, tabs_after = -1, drop_seen = 0;
    char tabfirst[96] = "", key_cred[96] = "", wt_made[512] = "";
    for (;;) {
        ULONG id = DoMethod(G.app, MUIM_Application_NewInput, (IPTR)&sigs);
        if (id == MUIV_Application_ReturnID_Quit) break;
        if (upd_poll()) break;
        if (U.cfg.check && !secs && !U.task && U.last && now_s() - U.last >= UPD_EVERY) upd_start(1);
        if (id == ID_UPDATE) { U.manual = 1; upd_start(1); }
        else if (id == ID_SRV && G.cwin) use_server();
        else if (id == ID_CONNECT && G.cwin) {
            const char *u = (const char *)XGET(G.curl, MUIA_String_Contents);
            const char *p = (const char *)XGET(G.cpw, MUIA_String_Contents);
            const char *code = (const char *)XGET(G.cpair, MUIA_String_Contents);
            char *token = NULL;
            if (code && *code) {
                /* a pair code from the host's UI: the token it gives is the password from now on */
                char err[CURL_ERROR_SIZE + 64];
                token = oc_pair(u, code, NULL, err, sizeof err);
                if (!token) { if (*err) set_text_utf8(G.cmsg, err); else set(G.cmsg, MUIA_Text_Contents, (IPTR)T(MSG_PAIR_FAILED)); continue; }
                set(G.cpw, MUIA_String_Contents, (IPTR)token);
                set(G.cpair, MUIA_String_Contents, (IPTR)"");
                p = (const char *)XGET(G.cpw, MUIA_String_Contents);
                free(token);
            }
            if ((why = start(u, p)) == 0) {
                if (XGET(G.csave, MUIA_Selected)) remember(u, p);
                set(G.cwin, MUIA_Window_Open, FALSE);
                set(G.win, MUIA_Window_Open, TRUE);
                maximize(G.win);
                refresh_transcript(); refresh_status();
                connected = 1;
            } else set(G.cmsg, MUIA_Text_Contents, (IPTR)why_text(why));
        } else if (id && connected) act(id);
        const char *folder = (const char *)args[8];
        if (connected && folder && !folder_done && !strcmp(oc_app_connection(G.oc), "connected")
            && oc_core_directory(oc_app_core(G.oc))) {
            char *u = cs_to_utf8(folder);
            if (u) use_typed_location(u);
            free(u);
            folder_done = 1;
        }
        const char *diffmode = (const char *)args[9], *onefile = (const char *)args[11], *search = (const char *)args[12];
        int live = connected && !strcmp(oc_app_connection(G.oc), "connected");
        if (live && diffmode && !G.autodiff) {
            int turn = !strncmp(diffmode, "turn", 4);
            if (strstr(diffmode, "sides")) {
                set(G.dsides, MUIA_Selected, TRUE);
                DoMethod(G.dview, MUIM_DiffView_Sides, TRUE);
            }
            const char *sel = oc_app_selected(G.oc);
            if (!turn || (G.reply_seen && *sel && !oc_store_running(store(), sel))) {
                nnset(G.dsrc, MUIA_Cycle_Active, turn ? 0 : 1);
                set(G.dwin, MUIA_Window_Open, TRUE);
                request_diff();
                G.autodiff = 1;
            }
        }
        if (live && args[10] && G.diff_answers && G.diff_files > 0 && !G.autorevert) {
            const char *t = oc_app_last_turn(G.oc);
            if (t) oc_app_revert(G.oc, t);
            G.autorevert = 1;
        }
        if (live && onefile && !G.autofile && oc_core_directory(oc_app_core(G.oc))) {
            char *u = cs_to_utf8(onefile), up[512] = "";
            if (u) {
                const char *s = strrchr(u, '/');
                if (s) snprintf(up, sizeof up, "%.*s", (int)(s - u), u);
                set(G.fwin, MUIA_Window_Open, TRUE);
                oc_app_list_dir(G.oc, up);
                oc_app_read_file(G.oc, u);
            }
            free(u);
            G.autofile = 1;
        }
        if (live && search && !*oc_app_search(G.oc)) {
            set(G.search, MUIA_String_Contents, (IPTR)search);
            char *u = cs_to_utf8(search);
            oc_app_set_search(G.oc, u);
            free(u);
        }
        if (live && statusish && !G.autostatus && oc_core_directory(oc_app_core(G.oc))
            && (!folder || folder_done)) {
            set(G.swin, MUIA_Window_Open, TRUE);
            oc_app_info_refresh(G.oc);
            G.autostatus = 1;
        }
        int info_full = live && json_object_size(oc_app_info(G.oc)) == 9 && oc_app_busy(G.oc) == 0;
        if (live && args[14] && !G.automcp && info_full) {
            /* MCP=name: flip that server, connected -> disconnect, anything else -> connect */
            char *u = cs_to_utf8((const char *)args[14]);
            snprintf(G.mcp_name, sizeof G.mcp_name, "%s", u ? u : "");
            free(u);
            const char *st = mcp_state(G.mcp_name);
            snprintf(G.mcp_before, sizeof G.mcp_before, "%s", st ? st : "missing");
            G.mcp_mark = G.status_answers;
            G.automcp = st && oc_app_mcp(G.oc, G.mcp_name, strcmp(st, "connected") != 0) == 0 ? 1 : 3;
        }
        /* KEYTEST=integration: a test key is stored, shows as a connection, and is removed */
        if (live && keytest && G.autostatus && info_full) {
            const json_t *ig = json_object_get(oc_app_info(G.oc), "integration");
            const char *cred = oc_view_integration_credential(ig, keytest);
            if (G.autokey == 0) {
                G.autokey = oc_app_set_key(G.oc, keytest, "test-not-a-real-key", "aros test") == 0 ? 1 : 9;
                snprintf(G.key_result, sizeof G.key_result, "%s", cred ? "had one -> " : "");
            } else if (G.autokey == 1 && cred) {
                snprintf(key_cred, sizeof key_cred, "%s", cred);
                strcat(G.key_result, "stored -> ");
                G.autokey = oc_app_remove_key(G.oc, key_cred) == 0 ? 2 : 9;
            } else if (G.autokey == 2 && !cred) {
                strcat(G.key_result, "removed");
                G.autokey = 3;
            }
        }
        /* WORKTREE=name (with FOLDER= a git repository): made, listed, removed */
        if (live && wtname && G.autostatus && info_full && json_is_array(json_object_get(oc_app_info(G.oc), "worktree"))) {
            int listed = 0;
            for (int i = 0; i < G.nswt; i++) listed |= *wt_made && !strcmp(G.swt_ids[i], wt_made);
            if (G.autowt == 0) G.autowt = oc_app_worktree_create(G.oc, wtname, NULL) == 0 ? 1 : 9;
            else if (G.autowt == 1 && *oc_app_worktree_made(G.oc)) {
                snprintf(wt_made, sizeof wt_made, "%s", oc_app_worktree_made(G.oc));
                G.autowt = 2;
            } else if (G.autowt == 2 && listed) {
                snprintf(G.wt_result, sizeof G.wt_result, "made %s, listed", wt_made);
                G.autowt = oc_app_worktree_remove(G.oc, wt_made) == 0 ? 3 : 9;
            } else if (G.autowt == 3 && !listed) {
                strcat(G.wt_result, ", removed");
                G.autowt = 4;
            }
        }
        /* PLUGINS: the update check answers */
        if (live && args[20] && G.autostatus && info_full && G.autoplug < 2) {
            if (G.autoplug == 0) { G.autoplug = oc_app_plugin_check(G.oc) == 0 ? 1 : 9; G.status_mark_plug = G.status_answers; }
            else if (G.status_answers > G.status_mark_plug) {
                snprintf(G.plug_result, sizeof G.plug_result, "checked, %d listed", G.nsplug);
                G.autoplug = 2;
            }
        }
        /* DROP=path: as if the file had been dropped on the window, before PROMPT */
        if (live && drop && !G.drops && !*G.last_drop) {
            drop_path(drop);
            if (!G.drops) snprintf(G.last_drop, sizeof G.last_drop, "failed");
        }
        if (drop && G.prompt_seen && !drop_seen) {
            json_t *m = oc_store_messages(store(), oc_app_selected(G.oc));
            json_t *q = oc_store_pending(store(), oc_app_selected(G.oc));
            char *d = json_dumps(m, 0), *e = json_dumps(q, 0);
            const char *nm = (const char *)FilePart((CONST_STRPTR)drop);
            char want[200];
            snprintf(want, sizeof want, "\"%s\"", nm);
            drop_seen = (d && strstr(d, want) && strstr(d, "\"mime\"")) || (e && strstr(e, want) && strstr(e, "\"mime\""));
            free(d);
            free(e);
        }
        /* TABS: select a session, make a second one, step back with the previous-tab key, close */
        if (live && args[21]) {
            const json_t *tb = oc_app_tabs(G.oc);
            const char *sel = oc_app_selected(G.oc);
            if (tabstage == 0 && G.nids > 0 && (!prompt || G.reply_seen) && (!drop || drop_seen)) {
                snprintf(tabfirst, sizeof tabfirst, "%s", *sel ? sel : G.ids[0]);
                oc_app_select(G.oc, tabfirst);
                tabstage = 1;
            } else if (tabstage == 1 && !strcmp(sel, tabfirst) && json_array_size(tb) >= 1) {
                oc_app_new_session(G.oc, NULL);
                tabstage = 2;
            } else if (tabstage == 2 && *sel && strcmp(sel, tabfirst) && G.ntabbtn >= 2) {
                snprintf(tabfirst, sizeof tabfirst, "%s", oc_app_tab_next(G.oc, -1));   /* the tab to its left */
                act(ID_TABPREV);
                tabstage = 3;
            } else if (tabstage == 3 && !strcmp(sel, tabfirst)) {
                tabprev_ok = 1;
                tabs_after = (int)json_array_size(tb);
                act(ID_TABNEXT);            /* back to the new one, then close it */
                tabstage = 4;
            } else if (tabstage == 4 && strcmp(sel, tabfirst)) {
                act(ID_TABCLOSE);
                tabstage = 5;
            } else if (tabstage == 5) {
                tabs_after = G.ntabbtn * 100 + tabs_after;
                tabstage = 6;
            }
        }
        if (connected && prompt && !prompted && (!folder || folder_done) && (!drop || G.drops || *G.last_drop)
            && !strcmp(oc_app_connection(G.oc), "connected")) {
            char *u = strdup(prompt);
            if (u && oc_app_submit(G.oc, u) == 0) G.prompt_sent = 1;
            free(u);
            prompted = 1;
        }
        if (connected && G.autotoggle == 1 && G.reply_seen) auto_toggle();
        if (connected && find && !G.autofind && !G.files_found && !strcmp(oc_app_connection(G.oc), "connected")
            && (!prompt || *oc_app_selected(G.oc))) {
            char line[200];
            snprintf(line, sizeof line, "What is in @%s", find);
            set(G.input, MUIA_String_Contents, (IPTR)line);
            G.autofind = 1;
            start_find();
            find = NULL;
        }
        if (secs && now_s() - t0 >= (ULONG)secs) break;
        if (sigs) {
            ULONG appsig = G.appport ? 1UL << G.appport->mp_SigBit : 0;
            ULONG got = Wait(sigs | (1UL << G.sigbit) | SIGBREAKF_CTRL_C | appsig);
            if (got & SIGBREAKF_CTRL_C) break;
            if ((got & appsig) && app_messages()) break;
            got &= ~appsig;
            if ((got & (1UL << G.sigbit)) && connected) pump();
            sigs = got & ~(1UL << G.sigbit);
        } else if (connected) pump();
    }
    rc = 0;
    if (secs) {
        LONG draws = 0, len = 0, height = 0, laid = 0, measures = 0, lines = 0;
        DoMethod(G.tr, MUIM_Transcript_Stats, (IPTR)&draws, (IPTR)&len, (IPTR)&height, (IPTR)&laid,
                 (IPTR)&measures, (IPTR)&lines);
        int ok = connected && (G.rows_max > 0 || args[8]) && (!prompt || G.prompt_seen) && G.agents_max > 0 && G.models_max > 0
                 && (!args[7] || G.autotoggle == 2)
                 && (!args[9] || (G.diff_answers && (strncmp((const char *)args[9], "turn", 4) || G.diff_files > 0)))
                 && (!args[10] || G.revert_seen) && (!args[11] || (G.file_bytes > 0 && G.file_rows > 0)) && (!args[8] || *oc_app_location(G.oc))
                 && (!args[13] || json_object_size(oc_app_info(G.oc)) == 9) && (!args[14] || G.automcp == 2)
                 && (!keytest || G.autokey == 3) && (!wtname || G.autowt == 4) && (!args[20] || G.autoplug == 2)
                 && (!drop || (G.drops && drop_seen)) && (!args[21] || (tabstage == 6 && tabprev_ok))
                 && (!args[17] || G.notified > 0) && (!U.autotest || strstr(U.result, "ready"));
        char tog[1000] = "";
        if (args[7]) snprintf(tog, sizeof tog, ", toggles %d (%ld -> %ld bytes)", G.toggles, G.toggle_before, G.toggle_after);
        if (args[9]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", changes %d files %d rows",
                              G.diff_files, G.diff_rows);
        if (args[10]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", revert %s",
                               G.revert_seen ? "staged" : "missing");
        if (args[11]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", file %ld bytes %d lines, folder %d entries",
                               G.file_bytes, G.file_rows, G.file_entries);
        if (args[12]) {
            oc_view_row rr[MAX_ROWS];
            int ns = oc_view_rows(store(), oc_app_listed(G.oc), NULL, rr, MAX_ROWS), match = 0;
            for (int i = 0; i < ns && i < MAX_ROWS; i++) if (strstr(rr[i].title, (const char *)args[12])) match++;
            snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", search %d listed %d titled", (int)json_object_size(oc_app_listed(G.oc)), match);
        }
        if (args[13] || args[14]) {
            char vb[200];
            const json_t *in = oc_app_info(G.oc);
            oc_view_vcs(json_object_get(in, "vcs"), json_object_get(in, "vcs_status"), json_object_get(in, "branches"), vb, sizeof vb);
            snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", status %d parts mcp %d providers %d plugins %d files %d (%s)",
                     (int)json_object_size(in), G.s_mcp, G.s_prov, G.s_plug, G.s_files, vb);
        }
        if (args[14])
            snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", mcp %s: %s -> %s", G.mcp_name, G.mcp_before,
                     *G.mcp_after ? G.mcp_after : "no answer");
        if (keytest) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", key %s: %s (%d providers)", keytest,
                              *G.key_result ? G.key_result : "not tried", G.nskeys);
        if (wtname) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", worktree %s (stage %d)",
                             *G.wt_result ? G.wt_result : "none", G.autowt);
        if (args[20]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", plugins %s", *G.plug_result ? G.plug_result : "no answer");
        if (drop) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", drop %s, %s", *G.last_drop ? G.last_drop : "none",
                           drop_seen ? "sent inline" : "not in the session");
        if (drop && !drop_seen) {
            json_t *m = oc_store_messages(store(), oc_app_selected(G.oc));
            char *d = json_dumps(json_array_get(m, json_array_size(m) ? json_array_size(m) - 1 : 0), 0);
            printf("drop check: session %s, %d messages, last %.400s\n", oc_app_selected(G.oc), (int)json_array_size(m), d ? d : "-");
            free(d);
            if (json_array_size(m) > 1) { d = json_dumps(json_array_get(m, 0), 0); printf("drop check: first %.400s\n", d ? d : "-"); free(d); }
        }
        if (args[21]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", tabs stage %d, previous-tab %s, %d buttons after close (%d tabs before), now %d tabs %d buttons",
                               tabstage, tabprev_ok ? "ok" : "missing", tabs_after >= 0 ? tabs_after / 100 : -1, tabs_after >= 0 ? tabs_after % 100 : -1,
                               (int)json_array_size(oc_app_tabs(G.oc)), G.ntabbtn);
        if (args[17]) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", alerts %d shown %d (%s, %s)", G.alerts, G.notified,
                               ApplicationBase ? "application.library" : "no application.library", *G.last_alert ? G.last_alert : "none");
        if (U.autotest) snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", update %s", *U.result ? U.result : "no answer");
        snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", %s", *U.host_result ? U.host_result : "server version unknown");
        if (args[15] || catalog)      /* the catalog opened, from LANG or from Locale prefs */
            snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", lang %s: %s",
                     catalog ? (catalog->cat_Language ? (const char *)catalog->cat_Language : "?") : "built-in", T(MSG_NEW_SESSION_BTN));
        if (args[8]) {
            oc_view_row rr[MAX_ROWS];
            const char *pj = oc_app_project(G.oc);
            int here = oc_view_rows_at(store(), oc_app_listed(G.oc), *pj ? pj : NULL, oc_app_location(G.oc), rr, MAX_ROWS);
            const char *sel = oc_app_selected(G.oc);
            json_t *ss = *sel ? oc_store_session(store(), sel) : NULL;
            const char *sd = json_string_value(json_object_get(json_object_get(ss, "location"), "directory"));
            snprintf(tog + strlen(tog), sizeof tog - strlen(tog), ", folder %d sessions, session %s",
                     here, sd && !strcmp(sd, oc_app_location(G.oc)) ? "there" : "elsewhere");
        }
        printf("%s desktop: %s, %d sessions, %d projects, %d agents, %d models, %d commands, prompt %s, reply %s, "
               "forms %d/%d, files %d, transcript %ld bytes %ld px %ld draws %ld lines, laid %ld in %ld layouts%s, "
               "%d notices%s%s, rexx %d, copies %d, model %s\n",
               ok ? "PASS" : "FAIL", connected ? oc_app_connection(G.oc) : "not connected", G.rows_max,
               G.projects_max, G.agents_max, G.models_max, G.commands_max,
               !prompt ? "not asked" : G.prompt_seen ? "shown" : "missing", G.reply_seen ? "shown" : "none",
               G.forms_answered, G.forms_shown, G.files_found, (long)len, (long)height, (long)draws, (long)lines,
               (long)laid, (long)measures, tog, G.notices, G.notices ? ": " : "", G.notices ? oc_app_notice(G.oc) : "", G.rexx_calls, G.copies, G.model_shown);
        rc = ok ? 0 : 5;
    }
out:
    if (U.task) oc_task_join(U.task);
    oc_update_clear(&U.u);
    app_unregister();
    json_decref(F.form);
    json_decref(G.toggled);
    json_decref(G.anchors);
    if (G.app) MUI_DisposeObject(G.app);
    if (G.oc) oc_app_free(G.oc);
    for (int i = 0; i < G.nids; i++) free(G.ids[i]);
    Transcript_Delete(G.trc);
    DiffView_Delete(G.dvc);
    for (int i = 0; i < G.nfent; i++) free(G.fent[i]);
    if (G.sigbit >= 0) FreeSignal(G.sigbit);
    if (catalog) CloseCatalog(catalog);
    cs_close();
    curl_global_cleanup();
    json_decref(G.local);
    FreeArgs(rda);
    return rc;
}
