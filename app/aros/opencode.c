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

#define VERSION "0.7.0"
static const char vers[] __attribute__((used)) = "$VER: OpenCode " VERSION " (03.12.2026)";

enum { ID_CONNECT = 1, ID_SELECT, ID_NEW, ID_SEND, ID_ABORT, ID_ONCE, ID_ALWAYS, ID_REJECT, ID_TOOLS,
       ID_PROJECT, ID_AGENT, ID_MODEL, ID_CMD, ID_HIST, ID_SRV, ID_FIND, ID_FILE,
       ID_FORMCHANGE, ID_FORMOK, ID_FORMCANCEL, ID_TCLICK,
       ID_LOC, ID_LOCTYPE, ID_SEARCH, ID_DIFF, ID_DSRC, ID_DSIDES, ID_DFILE, ID_DREVERT, ID_DUNDO, ID_DKEEP,
       ID_DCLOSE, ID_FILES, ID_FPICK, ID_FUP, ID_FFIND, ID_FCLOSE,
       ID_STATUS, ID_SREFRESH, ID_SCONNECT, ID_SDISCONNECT, ID_SFILE, ID_SCLOSE,
       ID_COPYT, ID_COPYR, ID_POPCLOSE };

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
    /* what the session really ran with, else the pick, else what the server will use */
    if (*sel) oc_view_used_choice(s, oc_store_messages(store(), sel), agent, sizeof agent, model, sizeof model);
    /* no session, or one that has not run yet: the pick it will get, not the server default */
    if (!*agent) snprintf(agent, sizeof agent, "%s", oc_app_chosen_agent(G.oc));
    if (!*model) snprintf(model, sizeof model, "%s", oc_app_chosen_model(G.oc));
    const char *dname = NULL, *dmodel = oc_app_default_model(G.oc, &dname);
    char dlabel[200] = "default model";
    if (*dmodel) snprintf(dlabel, sizeof dlabel, "default: %s", *dname ? dname : dmodel);
    pick_show(&G.pagent, agent, "default agent");
    pick_show(&G.pmodel, model, dlabel);
    snprintf(G.model_shown, sizeof G.model_shown, "%s", *model ? model : dlabel);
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
    char *t = cs_to_local(*fstr(form, "title") ? fstr(form, "title") : "Question", -1);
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
            snprintf(line, sizeof line, "%s (open in a browser)", fstr(f, "url"));
            w = text_local(line);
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
                Child, (IPTR)(ok = SimpleButton("_Submit")),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(cancel = SimpleButton("_Cancel")),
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
static const char *at_word(const char *t)
{
    const char *at = strrchr(t, '@');
    if (!at || strpbrk(at, " \t")) return NULL;
    if (at > t && at[-1] != ' ' && at[-1] != '\t') return NULL;
    return at;
}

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
    pick_fill(&G.pfile, G.pfile.n ? NULL : "(no files)");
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
    pick_fill(&G.ploc, "Whole project");
    const char *loc = oc_app_location(G.oc);
    if (!*loc) { set_text_utf8(G.ploc.text, "Whole project"); return; }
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
        set_text_utf8(G.notice, "Folder: give a path below the project, or a full path");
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
    if (*r) snprintf(line, sizeof line, "Reverted to before %s: Undo, or Keep to make it final", r);
    else snprintf(line, sizeof line, "%d file(s)", (int)json_array_size(oc_app_diffs(G.oc)));
    set_text_utf8(G.dstatus, line);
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
    set_text_utf8(G.dstatus, "Loading...");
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
    static const char *sources[] = { "Last turn", "Working copy (git)", NULL };
    Object *brev, *bundo, *bkeep, *bclose;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode - changes",
        MUIA_Window_ID, MAKE_ID('O','C','D','F'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(HGroup,
                Child, (IPTR)(G.dsrc = CycleObject, MUIA_Cycle_Entries, (IPTR)sources, MUIA_CycleChain, 1, End),
                Child, (IPTR)(G.dsides = checkmark(FALSE)),
                Child, (IPTR)Label1("Side by side"),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(brev = SimpleButton("_Revert turn")),
                Child, (IPTR)(bundo = SimpleButton("_Undo revert")),
                Child, (IPTR)(bkeep = SimpleButton("_Keep revert")),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(ListviewObject, MUIA_HorizWeight, 30, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.dfiles = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)BalanceObject, End,
                Child, (IPTR)(HGroup, MUIA_HorizWeight, 100, MUIA_Group_Spacing, 0,
                    Child, (IPTR)(G.dview = NewObject(G.dvc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text,
                        MUIA_FillArea, FALSE, TAG_DONE)),
                    Child, (IPTR)(G.dprop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                End),
            End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(G.dstatus = TextObject, MUIA_Text_Contents, (IPTR)"", End),
                Child, (IPTR)(bclose = SimpleButton("_Close")),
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
    set_text_utf8(G.fpath, *dir ? dir : "(top)");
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
        snprintf(note, sizeof note, "(binary file, %lu bytes)", (unsigned long)len);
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
    set_text_utf8(G.fpath, "Search results");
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
        MUIA_Window_Title, (IPTR)"OpenCode - files",
        MUIA_Window_ID, MAKE_ID('O','C','F','L'),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(HGroup,
                Child, (IPTR)(bup = SimpleButton("_Up")),
                Child, (IPTR)(G.fpath = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
                Child, (IPTR)Label2("Find"),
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
                        Child, (IPTR)(G.fview = NewObject(G.dvc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text,
                            MUIA_FillArea, FALSE, TAG_DONE)),
                        Child, (IPTR)(G.fprop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
                    End),
                End),
            End),
            Child, (IPTR)(HGroup, Child, (IPTR)HSpace(0), Child, (IPTR)(bclose = SimpleButton("_Close")), End),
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
        snprintf(it[0].label, sizeof it[0].label, "Error: %s", json_string_value(part));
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
    set_text_utf8(G.susage, json_object_get(in, "usage") ? line : "Usage: ...");

    n = part_items(json_object_get(in, "mcp"), oc_view_mcp, it, MAX_ROWS);
    G.nsmcp = n > 0 ? n : 0;
    for (int i = 0; i < G.nsmcp; i++) snprintf(G.smcp_ids[i], sizeof G.smcp_ids[i], "%s", it[i].id);
    fill_items(G.smcp, it, n < 0 ? 1 : n, json_object_get(in, "mcp") ? "No MCP servers" : "...");
    if (n > G.s_mcp) G.s_mcp = n;
    n = part_items(json_object_get(in, "vcs_status"), oc_view_vcs_files, it, MAX_ROWS);
    fill_items(G.sfiles, it, n < 0 ? 1 : n, json_object_get(in, "vcs_status") ? "No changes" : "...");
    if (n > G.s_files) G.s_files = n;
    n = part_items(json_object_get(in, "provider"), oc_view_providers, it, MAX_ROWS);
    fill_items(G.sprov, it, n < 0 ? 1 : n, json_object_get(in, "provider") ? "No providers" : "...");
    if (n > G.s_prov) G.s_prov = n;
    n = part_items(json_object_get(in, "plugin"), oc_view_plugins, it, MAX_ROWS);
    fill_items(G.splug, it, n < 0 ? 1 : n, json_object_get(in, "plugin") ? "No plugins" : "...");
    if (n > G.s_plug) G.s_plug = n;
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
    Object *bcon, *bdis, *bref, *bclose;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode - status",
        MUIA_Window_ID, MAKE_ID('O','C','S','T'),
        MUIA_Window_Width, MUIV_Window_Width_Visible(60),
        MUIA_Window_Height, MUIV_Window_Height_Visible(55),
        WindowContents, (IPTR)(VGroup,
            Child, (IPTR)(G.svcs = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(VGroup,
                    Child, (IPTR)labelled("MCP servers", G.smcp = string_list()),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(bcon = SimpleButton("C_onnect")),
                        Child, (IPTR)(bdis = SimpleButton("_Disconnect")),
                    End),
                End),
                Child, (IPTR)BalanceObject, End,
                Child, (IPTR)labelled("Changed files (double-click: diff)", G.sfiles = string_list()),
            End),
            Child, (IPTR)BalanceObject, End,
            Child, (IPTR)(HGroup,
                Child, (IPTR)labelled("Providers", G.sprov = string_list()),
                Child, (IPTR)BalanceObject, End,
                Child, (IPTR)labelled("Plugins", G.splug = string_list()),
            End),
            Child, (IPTR)(G.susage = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_Contents, (IPTR)"", End),
            Child, (IPTR)(HGroup,
                Child, (IPTR)(bref = SimpleButton("_Refresh")),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(bclose = SimpleButton("_Close")),
            End),
        End),
    End;
    if (!w) return NULL;
    DoMethod(bcon, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SCONNECT);
    DoMethod(bdis, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SDISCONNECT);
    DoMethod(bref, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SREFRESH);
    DoMethod(bclose, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SCLOSE);
    DoMethod(w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SCLOSE);
    Object *lv = (Object *)XGET(G.sfiles, MUIA_Parent);
    if (lv) DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, (IPTR)G.app, 2, MUIM_Application_ReturnID, ID_SFILE);
    return w;
}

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
                Child, (IPTR)Label2("Pair code"),
                Child, (IPTR)(G.cpair = StringObject, StringFrame, MUIA_String_MaxLen, 64, MUIA_CycleChain, 1, End),
                Child, (IPTR)Label1("Remember"),
                Child, (IPTR)(HGroup, Child, (IPTR)(G.csave = checkmark(TRUE)), Child, (IPTR)HSpace(0), End),
            End),
            Child, (IPTR)(G.cmsg = TextObject, MUIA_Text_Contents, (IPTR)"", End),
            Child, (IPTR)(HGroup, Child, (IPTR)HSpace(0),
                Child, (IPTR)(G.cbtn = SimpleButton("_Connect")), End),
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
    set_text_utf8(G.notice, rc ? "Copy failed." : reply ? "Last reply copied." : "Transcript copied.");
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
    char res[4096] = "";
    int rc;
    if (!G.oc && strcmp(name, "QUIT")) return OC_REXX_ERROR;    /* still in the connect window */
    if (!strcmp(name, "QUIT")) {
        DoMethod(app, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
        return OC_REXX_OK;
    } else if (!strcmp(name, "COPY")) {
        rc = copy_text(args && args[0], res, sizeof res) ? OC_REXX_ERROR : OC_REXX_OK;
    } else {
        char *arg = args && args[0] ? cs_to_utf8((const char *)args[0]) : NULL;
        rc = oc_rexx_run(G.oc, name, arg, res, sizeof res);
        free(arg);
        pump();
    }
    if (rc == OC_REXX_OK) {
        char *l = cs_to_local(res, -1);
        set(app, MUIA_Application_RexxString, (IPTR)(l ? l : ""));
        free(l);
    }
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

/* ---------------------------------------------------------------- menus */

static Object *menu_item(const char *title, const char *key, ULONG id)
{
    return MenuitemObject, MUIA_Menuitem_Title, (IPTR)title, MUIA_Menuitem_Shortcut, (IPTR)key, MUIA_UserData, id, End;
}

static Object *make_menus(void)
{
    return MenustripObject,
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)"Project",
            MUIA_Family_Child, (IPTR)menu_item("New session", "N", ID_NEW),
            MUIA_Family_Child, (IPTR)menu_item("Changes...", "D", ID_DIFF),
            MUIA_Family_Child, (IPTR)menu_item("Files...", "F", ID_FILES),
            MUIA_Family_Child, (IPTR)menu_item("Status...", "T", ID_STATUS),
            MUIA_Family_Child, (IPTR)(MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End),
            MUIA_Family_Child, (IPTR)menu_item("Quit", "Q", MUIV_Application_ReturnID_Quit),
        End),
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)"Edit",
            MUIA_Family_Child, (IPTR)menu_item("Copy transcript", "Y", ID_COPYT),
            MUIA_Family_Child, (IPTR)menu_item("Copy last reply", "L", ID_COPYR),
        End),
        MUIA_Family_Child, (IPTR)(MenuObject, MUIA_Menu_Title, (IPTR)"Session",
            MUIA_Family_Child, (IPTR)menu_item("Abort run", "B", ID_ABORT),
            MUIA_Family_Child, (IPTR)menu_item("Find file (@)...", "@", ID_FIND),
        End),
    End;
}

static Object *make_main_window(void)
{
    Object *bnew, *bsend, *babort, *bonce, *balways, *breject, *bdiff, *bfiles, *bstat;
    Object *w = WindowObject,
        MUIA_Window_Title, (IPTR)"OpenCode",
        MUIA_Window_ID, MAKE_ID('O','C','M','N'),
        MUIA_Window_Menustrip, (IPTR)make_menus(),
        WindowContents, (IPTR)(HGroup,
            Child, (IPTR)(VGroup, MUIA_HorizWeight, 30,
                Child, (IPTR)(HGroup,
                    Child, (IPTR)Label2("Search"),
                    Child, (IPTR)(G.search = StringObject, StringFrame, MUIA_String_MaxLen, 120, MUIA_CycleChain, 1, End),
                End),
                Child, (IPTR)make_pick(&G.pproj, ID_PROJECT, "All projects"),
                Child, (IPTR)make_pick(&G.ploc, ID_LOC, "Whole project"),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)Label2("Folder"),
                    Child, (IPTR)(G.locstr = StringObject, StringFrame, MUIA_String_MaxLen, 380, MUIA_CycleChain, 1, End),
                End),
                Child, (IPTR)(ListviewObject, MUIA_CycleChain, 1,
                    MUIA_Listview_List, (IPTR)(G.list = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End),
                End),
                Child, (IPTR)(HGroup,
                    Child, (IPTR)(bnew = SimpleButton("_New session")),
                    Child, (IPTR)(bdiff = SimpleButton("_Changes")),
                    Child, (IPTR)(bfiles = SimpleButton("_Files")),
                    Child, (IPTR)(bstat = SimpleButton("S_tatus")),
                End),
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
                /* the composer: framed and titled so it is plain where a prompt goes */
                Child, (IPTR)(VGroup, GroupFrameT("Ask OpenCode"),
                    Child, (IPTR)(HGroup,
                        Child, (IPTR)(TextObject, MUIA_Text_Contents, (IPTR)"\33bPrompt", MUIA_HorizWeight, 0, End),
                        Child, (IPTR)(G.input = StringObject, StringFrame, MUIA_String_MaxLen, 4096,
                            MUIA_CycleChain, 1, MUIA_HorizWeight, 500, End),
                        Child, (IPTR)(bsend = SimpleButton("_Send")),
                        Child, (IPTR)(babort = SimpleButton("_Abort")),
                    End),
                    Child, (IPTR)(HGroup,
                        /* widths follow the values: an agent name is one word, a model
                         * id is long, and a pop-up list is only as wide as its button, so
                         * commands, files and history get room for their entries */
                        Child, (IPTR)Label1("Agent"),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 12,
                            Child, (IPTR)make_pick(&G.pagent, ID_AGENT, "default agent"),
                        End),
                        Child, (IPTR)Label1("Model"),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 100,
                            Child, (IPTR)make_pick(&G.pmodel, ID_MODEL, "default model"),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 45,
                            Child, (IPTR)make_pick(&G.pcmd, ID_CMD, "/"),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 45,
                            Child, (IPTR)make_pick(&G.pfile, ID_FILE, "@"),
                        End),
                        Child, (IPTR)(HGroup, MUIA_HorizWeight, 60,
                            Child, (IPTR)make_pick(&G.phist, ID_HIST, "History"),
                        End),
                    End),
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
    ChangeWindowBox(w, 0, top, scr->Width, scr->Height - top);
}

/* ---------------------------------------------------------------- connect */

static int start(const char *url, const char *pw)
{
    oc_core_cfg cfg = { .base = url, .password = pw && *pw ? pw : NULL };
    G.oc = oc_app_new(&cfg);
    if (!G.oc) return -1;
    /* the last picks for this server, for every new session */
    snprintf(G.base, sizeof G.base, "%s", url);
    if (*oc_local_pick(G.local, G.base, "agent")) oc_app_set_agent(G.oc, oc_local_pick(G.local, G.base, "agent"));
    if (*oc_local_pick(G.local, G.base, "model")) oc_app_set_model(G.oc, oc_local_pick(G.local, G.base, "model"));
    oc_events_signal(oc_app_core(G.oc), FindTask(NULL), G.sigbit);
    if (oc_app_connect(G.oc)) { oc_app_free(G.oc); G.oc = NULL; return -1; }
    return 0;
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
        LONG a = XGET(G.list, MUIA_List_Active);
        oc_app_select(G.oc, a >= 0 && a < G.nids ? G.ids[a] : NULL);
        break;
    }
    case ID_NEW: oc_app_new_session(G.oc, NULL); break;
    case ID_SEND: act_send(); break;
    case ID_PROJECT: {
        oc_view_item *it = pick_active(&G.pproj);
        oc_app_set_project(G.oc, it ? it->id : NULL);
        set_text_utf8(G.pproj.text, it ? it->label : "All projects");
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
    IPTR args[15] = { 0 };  /* URL, PASSWORD, SECS, PROMPT, SAVE, AUTOFORM, FIND, TOGGLE, FOLDER, DIFF, REVERT, FILE, SEARCH, STATUS, MCP */
    struct RDArgs *rda = ReadArgs("URL,PASSWORD/K,SECS/K/N,PROMPT/K,SAVE/S,AUTOFORM/S,FIND/K,TOGGLE/S,FOLDER/K,DIFF/K,REVERT/S,FILE/K,SEARCH/K,STATUS/S,MCP/K",
                                  (IPTR *)args, NULL);
    if (!rda) { PrintFault(IoErr(), "OpenCode"); return 10; }
    const char *url = (const char *)args[0], *pw = (const char *)args[1], *prompt = (const char *)args[3];
    LONG secs = args[2] ? *(LONG *)args[2] : 0;
    const char *find = (const char *)args[6];
    G.autoform = args[5] != 0;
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
    if (!G.dwin || !G.fwin || !G.swin) { printf("OpenCode: no diff, files or status window\n"); goto out; }
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.dwin);
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.fwin);
    DoMethod(G.app, OM_ADDMEMBER, (IPTR)G.swin);
    refresh_history();

    int connected = 0, folder_done = 0;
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
    if (connected) { set(G.win, MUIA_Window_Open, TRUE); maximize(G.win); refresh_transcript(); refresh_status(); }

    ULONG t0 = now_s(), sigs = 0;
    int prompted = 0;
    for (;;) {
        ULONG id = DoMethod(G.app, MUIM_Application_NewInput, (IPTR)&sigs);
        if (id == MUIV_Application_ReturnID_Quit) break;
        if (id == ID_SRV && G.cwin) use_server();
        else if (id == ID_CONNECT && G.cwin) {
            const char *u = (const char *)XGET(G.curl, MUIA_String_Contents);
            const char *p = (const char *)XGET(G.cpw, MUIA_String_Contents);
            const char *code = (const char *)XGET(G.cpair, MUIA_String_Contents);
            char *token = NULL;
            if (code && *code) {
                /* a pair code from the host's UI: the token it gives is the password from now on */
                char err[CURL_ERROR_SIZE + 64];
                token = oc_pair(u, code, NULL, err, sizeof err);
                if (!token) { set_text_utf8(G.cmsg, *err ? err : "Pairing failed."); continue; }
                set(G.cpw, MUIA_String_Contents, (IPTR)token);
                set(G.cpair, MUIA_String_Contents, (IPTR)"");
                p = (const char *)XGET(G.cpw, MUIA_String_Contents);
                free(token);
            }
            if (start(u, p) == 0) {
                if (XGET(G.csave, MUIA_Selected)) remember(u, p);
                set(G.cwin, MUIA_Window_Open, FALSE);
                set(G.win, MUIA_Window_Open, TRUE);
                maximize(G.win);
                refresh_transcript(); refresh_status();
                connected = 1;
            } else set(G.cmsg, MUIA_Text_Contents, (IPTR)"Could not start the connection.");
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
        if (live && (args[13] || args[14]) && !G.autostatus && oc_core_directory(oc_app_core(G.oc))
            && (!folder || folder_done)) {
            set(G.swin, MUIA_Window_Open, TRUE);
            oc_app_info_refresh(G.oc);
            G.autostatus = 1;
        }
        if (live && args[14] && !G.automcp && json_object_size(oc_app_info(G.oc)) == 7 && oc_app_busy(G.oc) == 0) {
            /* MCP=name: flip that server, connected -> disconnect, anything else -> connect */
            char *u = cs_to_utf8((const char *)args[14]);
            snprintf(G.mcp_name, sizeof G.mcp_name, "%s", u ? u : "");
            free(u);
            const char *st = mcp_state(G.mcp_name);
            snprintf(G.mcp_before, sizeof G.mcp_before, "%s", st ? st : "missing");
            G.mcp_mark = G.status_answers;
            G.automcp = st && oc_app_mcp(G.oc, G.mcp_name, strcmp(st, "connected") != 0) == 0 ? 1 : 3;
        }
        if (connected && prompt && !prompted && (!folder || folder_done) && !strcmp(oc_app_connection(G.oc), "connected")) {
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
            ULONG got = Wait(sigs | (1UL << G.sigbit) | SIGBREAKF_CTRL_C);
            if (got & SIGBREAKF_CTRL_C) break;
            if ((got & (1UL << G.sigbit)) && connected) pump();
            sigs = got & ~(1UL << G.sigbit);
        } else if (connected) pump();
    }
    rc = 0;
    if (secs) {
        LONG draws = 0, len = 0, height = 0, laid = 0, measures = 0, lines = 0;
        DoMethod(G.tr, MUIM_Transcript_Stats, (IPTR)&draws, (IPTR)&len, (IPTR)&height, (IPTR)&laid,
                 (IPTR)&measures, (IPTR)&lines);
        int ok = connected && G.rows_max > 0 && (!prompt || G.prompt_seen) && G.agents_max > 0 && G.models_max > 0
                 && (!args[7] || G.autotoggle == 2)
                 && (!args[9] || (G.diff_answers && (strncmp((const char *)args[9], "turn", 4) || G.diff_files > 0)))
                 && (!args[10] || G.revert_seen) && (!args[11] || (G.file_bytes > 0 && G.file_rows > 0)) && (!args[8] || *oc_app_location(G.oc))
                 && (!args[13] || json_object_size(oc_app_info(G.oc)) == 7) && (!args[14] || G.automcp == 2);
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
    cs_close();
    curl_global_cleanup();
    json_decref(G.local);
    FreeArgs(rda);
    return rc;
}
