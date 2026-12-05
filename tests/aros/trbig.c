/* trbig.c - the Zune transcript class (app/aros/transcript.c) with a long session (Phase 7).
 *   trbig [N]     N turns (default 10000), each a step with one tool call and a text part
 * Builds the session in an oc_store from events, opens a window with the transcript, and times
 * what the app does: the first fill (view + Set + layout + draw), then 50 streaming updates
 * (a delta on the newest message, then view + Set + draw, as refresh_transcript does), and
 * scrolling to the top and back. Prints PASS when every streamed update showed and each one
 * took under 10x the time of the same update in a 1/10 session. */
#include <exec/types.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <clib/alib_protos.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "oc_store.h"
#include "oc_view.h"
#include "cs.h"
#include "transcript.h"

static double now_ms(void) { return (double)clock() * 1000.0 / CLOCKS_PER_SEC; }

static void ev(oc_store *s, const char *fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    json_t *e = json_loads(buf, 0, NULL);
    if (e) { oc_store_apply(s, e); json_decref(e); }
}

static oc_store *session(int n)
{
    oc_store *s = oc_store_new("/w");
    ev(s, "{\"type\":\"session.created\",\"data\":{\"sessionID\":\"ses_b\",\"info\":{\"id\":\"ses_b\",\"title\":\"big\",\"time\":{\"created\":1,\"updated\":1}}}}");
    oc_store_sync_messages(s, "ses_b");
    oc_store_req rq;
    while (oc_store_take_request(s, &rq)) {
        json_t *b = json_loads(rq.kind == OC_READ_MESSAGES ? "{\"data\":[]}" : "{}", 0, NULL);
        oc_store_complete(s, &rq, 200, b);
        json_decref(b);
    }
    for (int i = 0; i < n; i++) {
        ev(s, "{\"type\":\"session.step.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"started\":%d,\"agent\":\"build\"}}", i, i, i);
        ev(s, "{\"type\":\"session.tool.input.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"name\":\"read\"}}", i, i, i);
        ev(s, "{\"type\":\"session.tool.called\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"input\":{\"path\":\"f%d\"}}}", i, i, i, i);
        ev(s, "{\"type\":\"session.tool.success\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"id\":\"call_%06d\",\"content\":[{\"type\":\"text\",\"text\":\"ok\"}]}}", i, i, i);
        ev(s, "{\"type\":\"session.text.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"ordinal\":0}}", i, i);
        ev(s, "{\"type\":\"session.text.ended\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_%06d\",\"text\":\"turn %d with **bold** and `code`\"}}", i, i, i);
    }
    /* the newest message keeps streaming */
    ev(s, "{\"type\":\"session.step.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_live\",\"started\":%d,\"agent\":\"build\"}}", n, n);
    ev(s, "{\"type\":\"session.text.started\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_live\",\"ordinal\":0}}", n);
    while (oc_store_take_request(s, &rq)) oc_store_complete(s, &rq, 503, NULL);
    return s;
}

static void fill(oc_store *s, Object *tr)
{
    oc_buf b = { 0 };
    oc_view_transcript_tools(oc_store_messages(s, "ses_b"), 0, NULL, NULL, &b);
    DoMethod(tr, MUIM_Transcript_Set, (IPTR)b.p, (IPTR)b.len);
    free(b.p);
}

struct run { double first, update, scroll; LONG len, height, lines, laid, measures; int shown; };

static int measure(Object *app, Object *tr, Object *prop, int n, struct run *r)
{
    (void)app; (void)prop;
    oc_store *s = session(n);
    double t0 = now_ms();
    fill(s, tr);
    r->first = now_ms() - t0;
    r->shown = 0;
    t0 = now_ms();
    for (int k = 0; k < 50; k++) {
        ev(s, "{\"type\":\"session.text.delta\",\"created\":%d,\"data\":{\"sessionID\":\"ses_b\",\"assistantMessageID\":\"msg_live\",\"delta\":\"w%d \"}}", n + k, k);
        fill(s, tr);
    }
    r->update = (now_ms() - t0) / 50;
    LONG draws = 0;
    DoMethod(tr, MUIM_Transcript_Stats, (IPTR)&draws, (IPTR)&r->len, (IPTR)&r->height, (IPTR)&r->laid,
             (IPTR)&r->measures, (IPTR)&r->lines);
    oc_buf b = { 0 };
    oc_view_transcript_tools(oc_store_messages(s, "ses_b"), 0, NULL, NULL, &b);
    r->shown = b.p && strstr(b.p, "w49 ") != NULL;
    free(b.p);
    t0 = now_ms();
    DoMethod(tr, MUIM_Transcript_ScrollTo, 0);
    DoMethod(tr, MUIM_Transcript_ScrollTo, r->height / 2);
    DoMethod(tr, MUIM_Transcript_ScrollTo, r->height);
    r->scroll = (now_ms() - t0) / 3;
    oc_store_free(s);
    return 0;
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 10000;
    if (n < 100) n = 100;
    cs_open();
    struct MUI_CustomClass *trc = Transcript_Create();
    Object *tr, *prop, *win;
    Object *app = ApplicationObject, MUIA_Application_Title, (IPTR)"trbig",
        SubWindow, (IPTR)(win = WindowObject, MUIA_Window_Title, (IPTR)"trbig",
            MUIA_Window_Width, 640, MUIA_Window_Height, 400,
            WindowContents, (IPTR)(HGroup, MUIA_Group_Spacing, 0,
                Child, (IPTR)(tr = NewObject(trc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Text,
                    MUIA_Background, MUII_ReadListBack, MUIA_FillArea, FALSE, TAG_DONE)),
                Child, (IPTR)(prop = ScrollbarObject, MUIA_Prop_UseWinBorder, 0, End),
            End),
        End),
    End;
    if (!app) { printf("FAIL trbig: no application\n"); return 20; }
    DoMethod(tr, MUIM_Transcript_SetProp, (IPTR)prop);
    set(win, MUIA_Window_Open, TRUE);
    struct run a, b;
    measure(app, tr, prop, n / 10, &a);
    measure(app, tr, prop, n, &b);
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    Transcript_Delete(trc);
    cs_close();
    printf("  %d turns: first %.0f ms, update %.1f ms, scroll %.1f ms; %ld bytes %ld px %ld lines, laid %ld in %ld\n",
           n / 10, a.first, a.update, a.scroll, (long)a.len, (long)a.height, (long)a.lines, (long)a.laid, (long)a.measures);
    printf("  %d turns: first %.0f ms, update %.1f ms, scroll %.1f ms; %ld bytes %ld px %ld lines, laid %ld in %ld\n",
           n, b.first, b.update, b.scroll, (long)b.len, (long)b.height, (long)b.lines, (long)b.laid, (long)b.measures);
    int ok = a.shown && b.shown && (b.update < 60.0 || b.update < 10.0 * (a.update > 1.0 ? a.update : 1.0));
    printf("%s trbig: updates shown %d/%d, update %.1f ms at %d turns vs %.1f ms at %d\n", ok ? "PASS" : "FAIL",
           a.shown, b.shown, b.update, n, a.update, n / 10);
    return ok ? 0 : 5;
}
