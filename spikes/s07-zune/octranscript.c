/* octranscript.c - S0.7: a Zune custom class (Transcript) that renders streamed
 * UTF-8 Markdown: headings, paragraphs with **bold** and `code` spans, bullets,
 * fenced code blocks on a shaded background. Text arrives in small chunks from
 * a timer (as SSE deltas would), may split UTF-8 sequences, and the view
 * follows the tail. UTF-8 -> system codeset via codesets.library; outline fonts
 * via diskfont (freetype2). Usage: octranscript [SECONDS [nocs] [nofont]]  (0 = until closed) */
#include <exec/types.h>
#include <libraries/mui.h>
#include <libraries/codesets.h>
#include <intuition/classes.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <proto/codesets.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *CodesetsBase;
static BOOL g_nofont;   /* "nofont": skip diskfont outline fonts (crash isolation) */

#define MUIM_Transcript_Append 0xfec00001   /* (STRPTR utf8, LONG len) */
#define MUIM_Transcript_Tick   0xfec00002
struct MUIP_Transcript_Append { STACKED ULONG MethodID; STACKED STRPTR text; STACKED LONG len; };

enum { B_PARA, B_H1, B_H2, B_BULLET, B_CODE, B_BLANK };
enum { S_NORM, S_BOLD, S_CODE };

struct Data {
    char *buf; LONG len, cap;               /* raw UTF-8 so far */
    struct TextFont *body, *bold, *mono, *head;
    struct codeset *cs;
    LONG draws;
    struct MUI_InputHandlerNode ihn;
    const char *feed; LONG feedpos, feedlen, chunk;
    BOOL done;
};

/* ---- canned assistant reply, streamed in chunks ---- */
static const char REPLY[] =
    "# Porting notes\n"
    "The **engine** stays on the host; the AROS side is `ocore-c` plus Zune.\n"
    "\n"
    "## Streaming\n"
    "- Deltas arrive over SSE (`message.part.delta`) and are appended live.\n"
    "- UTF-8 is converted per draw: caf\xc3\xa9, na\xc3\xafve, \xc3\xbc" "ber, \xe2\x86\x92 arrow, \xe2\x82\xac euro.\n"
    "- Unmappable glyphs fall back (emoji: \xf0\x9f\x99\x82).\n"
    "\n"
    "```c\n"
    "static void on_delta(oc_event *ev)\n"
    "{\n"
    "    transcript_append(ev->text, ev->len);  /* UI task */\n"
    "}\n"
    "```\n"
    "\n"
    "A long paragraph wraps at the view width so the transcript stays readable on a 640 pixel wide window, "
    "and **bold** or `inline code` spans keep their style across the wrap. Done.\n";

/* ---- UTF-8 -> local codeset ---- */
static char empty_local[1];   /* returned for empty input, never freed */
static STRPTR to_local(struct Data *d, const char *s, LONG n)
{
    /* never hand codesets a split sequence: trim an incomplete tail */
    LONG k = n;
    while (k > 0 && (s[k - 1] & 0xC0) == 0x80) k--;
    if (k > 0) {
        unsigned char c = (unsigned char)s[k - 1];
        LONG need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (n - (k - 1) < need) n = k - 1;
    }
    if (n <= 0) return (STRPTR)empty_local;   /* nothing to convert; free_local() skips it */
    if (!CodesetsBase) {
        STRPTR r = AllocVec(n + 1, MEMF_ANY);
        if (r) { memcpy(r, s, n); r[n] = 0; for (LONG i = 0; i < n; i++) if ((unsigned char)r[i] > 127) r[i] = '?'; }
        return r;
    }
    return CodesetsUTF8ToStr(CSA_Source, (IPTR)s, CSA_SourceLen, n, CSA_DestCodeset, (IPTR)d->cs,
                             CSA_MapForeignChars, TRUE, TAG_DONE);
}
static void free_local(STRPTR s) { if (!s || s == (STRPTR)empty_local) return; if (CodesetsBase) CodesetsFreeA(s, NULL); else FreeVec(s); }

/* ---- layout + draw ---- */
struct ctx {
    struct RastPort *rp; struct Data *d; Object *obj;
    LONG x0, w, y, top, bottom, x, lineh;
    BOOL paint;
};

static struct TextFont *font_for(struct Data *d, int style, int block)
{
    if (block == B_H1 || block == B_H2) return d->head ? d->head : d->bold;
    if (block == B_CODE || style == S_CODE) return d->mono;
    return style == S_BOLD ? d->bold : d->body;
}

static void newline(struct ctx *c) { c->y += c->lineh; c->x = c->x0; }

static void put_word(struct ctx *c, const char *w, LONG n, int style, int block)
{
    struct TextFont *f = font_for(c->d, style, block);
    SetFont(c->rp, f);
    LONG tw = TextLength(c->rp, (STRPTR)w, n);
    if (c->x > c->x0 && c->x + tw > c->x0 + c->w) {
        newline(c);
        if (n && w[0] == ' ') { w++; n--; tw = TextLength(c->rp, (STRPTR)w, n); }
    }
    if (c->paint && c->y + c->lineh > c->top && c->y < c->bottom) {
        LONG pen = (block == B_H1 || block == B_H2) ? _pens(c->obj)[MPEN_MARK] : _pens(c->obj)[MPEN_TEXT];
        if (style == S_CODE) {
            SetAPen(c->rp, _pens(c->obj)[MPEN_HALFSHINE]);
            RectFill(c->rp, c->x, c->y, c->x + tw, c->y + c->lineh - 2);
        }
        SetAPen(c->rp, pen);
        SetDrMd(c->rp, JAM1);
        Move(c->rp, c->x, c->y + f->tf_Baseline + 1);
        Text(c->rp, (STRPTR)w, n);
    }
    c->x += tw;
}

/* lays out one non-code block of local-charset text with **bold** and `code` spans */
static void flow(struct ctx *c, const char *s, int block)
{
    int style = S_NORM;
    LONG i = 0, n = strlen(s), start = 0;
    while (i <= n) {
        BOOL toggle_b = (i + 1 < n && s[i] == '*' && s[i + 1] == '*' && style != S_CODE);
        BOOL toggle_c = (i < n && s[i] == '`');
        BOOL brk = (i == n) || s[i] == ' ' || toggle_b || toggle_c;
        if (brk) {
            if (i > start) put_word(c, s + start, i - start, style, block);
            if (i == n) break;
            if (toggle_b) { style = style == S_BOLD ? S_NORM : S_BOLD; i += 2; start = i; continue; }
            if (toggle_c) { style = style == S_CODE ? S_NORM : S_CODE; i++; start = i; continue; }
            start = i;          /* the space leads the next word */
            i++;
            continue;
        }
        i++;
    }
}

static LONG layout(struct ctx *c)
{
    struct Data *d = c->d;
    BOOL incode = FALSE;
    LONG p = 0;
    while (p < d->len) {
        LONG e = p;
        while (e < d->len && d->buf[e] != '\n') e++;
        const char *ln = d->buf + p; LONG n = e - p;
        p = e + 1;
        if (n >= 3 && !strncmp(ln, "```", 3)) { incode = !incode; c->y += 4; continue; }
        STRPTR loc;
        int block;
        if (incode) {
            loc = to_local(d, ln, n); block = B_CODE;
            if (!loc) continue;
            SetFont(c->rp, d->mono);
            c->lineh = d->mono->tf_YSize + 3;   /* room for underscores below the baseline */
            if (c->paint && c->y + c->lineh > c->top && c->y < c->bottom) {
                SetAPen(c->rp, _pens(c->obj)[MPEN_HALFSHINE]);
                RectFill(c->rp, c->x0, c->y, c->x0 + c->w - 1, c->y + c->lineh - 1);
                SetAPen(c->rp, _pens(c->obj)[MPEN_TEXT]);
                SetDrMd(c->rp, JAM1);
                Move(c->rp, c->x0 + 6, c->y + d->mono->tf_Baseline + 1);
                struct TextExtent te;
                LONG fit = TextFit(c->rp, loc, strlen((char *)loc), &te, NULL, 1, c->w - 12, c->lineh);
                Text(c->rp, loc, fit);
            }
            c->y += c->lineh; c->x = c->x0;
            free_local(loc);
            continue;
        }
        if (n == 0) { c->y += d->body->tf_YSize / 2; continue; }
        block = B_PARA;
        if (n >= 2 && !strncmp(ln, "# ", 2)) { block = B_H1; ln += 2; n -= 2; }
        else if (n >= 3 && !strncmp(ln, "## ", 3)) { block = B_H2; ln += 3; n -= 3; }
        else if (n >= 2 && (!strncmp(ln, "- ", 2) || !strncmp(ln, "* ", 2))) { block = B_BULLET; ln += 2; n -= 2; }
        loc = to_local(d, ln, n);
        if (!loc) continue;
        struct TextFont *f = font_for(d, S_NORM, block);
        c->lineh = (block == B_H1 || block == B_H2 ? f->tf_YSize : d->body->tf_YSize > d->mono->tf_YSize ? d->body->tf_YSize : d->mono->tf_YSize) + 2;
        LONG indent = block == B_BULLET ? 16 : 0;
        LONG saved_x0 = c->x0, saved_w = c->w;
        if (block == B_BULLET && c->paint && c->y + c->lineh > c->top && c->y < c->bottom) {
            SetAPen(c->rp, _pens(c->obj)[MPEN_TEXT]);
            RectFill(c->rp, c->x0 + 5, c->y + c->lineh / 2 - 2, c->x0 + 8, c->y + c->lineh / 2 + 1);
        }
        c->x0 += indent; c->w -= indent; c->x = c->x0;
        if (block == B_H1) c->y += 4;
        flow(c, (const char *)loc, block);
        c->y += c->lineh; c->x0 = saved_x0; c->w = saved_w; c->x = c->x0;
        if (block == B_H1 || block == B_H2) c->y += 3;
        free_local(loc);
    }
    return c->y;
}

/* ---- class ---- */
static struct TextFont *open_font(const char *name, UWORD size)
{
    if (g_nofont) return NULL;
    struct TextAttr ta = { (STRPTR)name, size, 0, 0 };
    return OpenDiskFont(&ta);
}

static IPTR mDraw(struct IClass *cl, Object *obj, struct MUIP_Draw *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    DoSuperMethodA(cl, obj, (Msg)msg);
    if (!(msg->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
    struct RastPort *rp = _rp(obj);
    APTR clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj));
    /* measure, then paint tail-anchored (auto-follow) */
    struct ctx c = { rp, d, obj, _mleft(obj) + 4, _mwidth(obj) - 8, 0, 0, 0, 0, 0, FALSE };
    LONG total = layout(&c);
    LONG shift = total > _mheight(obj) - 4 ? total - (_mheight(obj) - 4) : 0;
    SetAPen(rp, _pens(obj)[MPEN_SHINE]);
    RectFill(rp, _mleft(obj), _mtop(obj), _mright(obj), _mbottom(obj));
    struct ctx p = { rp, d, obj, _mleft(obj) + 4, _mwidth(obj) - 8, _mtop(obj) + 2 - shift,
                     _mtop(obj), _mbottom(obj) + 1, 0, 0, TRUE };
    p.x = p.x0;
    layout(&p);
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
    d->draws++;
    return 0;
}

static IPTR mAppend(struct IClass *cl, Object *obj, struct MUIP_Transcript_Append *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    if (d->len + msg->len + 1 > d->cap) {
        LONG cap = (d->cap ? d->cap * 2 : 4096);
        while (cap < d->len + msg->len + 1) cap *= 2;
        char *nb = AllocVec(cap, MEMF_ANY);
        if (!nb) return FALSE;
        if (d->buf) { memcpy(nb, d->buf, d->len); FreeVec(d->buf); }
        d->buf = nb; d->cap = cap;
    }
    memcpy(d->buf + d->len, msg->text, msg->len);
    d->len += msg->len; d->buf[d->len] = 0;
    MUI_Redraw(obj, MADF_DRAWOBJECT);
    return TRUE;
}

static IPTR mTick(struct IClass *cl, Object *obj)
{
    struct Data *d = INST_DATA(cl, obj);
    if (d->feedpos >= d->feedlen) {
        if (!d->done) { d->done = TRUE; DoMethod(_app(obj), MUIM_Application_RemInputHandler, (IPTR)&d->ihn); }
        return 0;
    }
    LONG n = d->chunk;
    if (d->feedpos + n > d->feedlen) n = d->feedlen - d->feedpos;
    DoMethod(obj, MUIM_Transcript_Append, (IPTR)(d->feed + d->feedpos), n);
    d->feedpos += n;
    return 0;
}

BOOPSI_DISPATCHER(IPTR, Transcript_Dispatcher, cl, obj, msg)
{
    struct Data *d;
    switch (msg->MethodID) {
    case OM_NEW: {
        Object *o = (Object *)DoSuperMethodA(cl, obj, msg);
        if (!o) return 0;
        d = INST_DATA(cl, o);
        memset(d, 0, sizeof *d);
        d->feed = REPLY; d->feedlen = sizeof REPLY - 1; d->chunk = 5;   /* 5 bytes: splits UTF-8 on purpose */
        return (IPTR)o;
    }
    case OM_DISPOSE:
        d = INST_DATA(cl, obj);
        if (d->buf) FreeVec(d->buf);
        break;
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj);
        d->body = open_font("Vera Sans.font", 14);
        d->bold = open_font("Vera Sans Bold.font", 14);
        d->mono = open_font("Vera Mono.font", 13);
        d->head = open_font("Vera Sans Bold.font", 20);
        if (!d->body) d->body = _font(obj);
        if (!d->bold) d->bold = d->body;
        if (!d->mono) d->mono = d->body;
        if (CodesetsBase) d->cs = CodesetsFindA(NULL, NULL);   /* the system's default */
        d->ihn.ihn_Object = obj; d->ihn.ihn_Millis = 40; d->ihn.ihn_Flags = MUIIHNF_TIMER;
        d->ihn.ihn_Method = MUIM_Transcript_Tick;
        if (!d->done) DoMethod(_app(obj), MUIM_Application_AddInputHandler, (IPTR)&d->ihn);
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj);
        if (!d->done) DoMethod(_app(obj), MUIM_Application_RemInputHandler, (IPTR)&d->ihn);
        if (d->head && d->head != d->bold) CloseFont(d->head);
        if (d->mono && d->mono != d->body) CloseFont(d->mono);
        if (d->bold && d->bold != d->body) CloseFont(d->bold);
        if (d->body && d->body != _font(obj)) CloseFont(d->body);
        d->head = d->bold = d->mono = d->body = NULL;
        break;
    case MUIM_AskMinMax: {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        mm->MinWidth += 200; mm->DefWidth += 600; mm->MaxWidth += MUI_MAXMAX;
        mm->MinHeight += 100; mm->DefHeight += 420; mm->MaxHeight += MUI_MAXMAX;
        return 0;
    }
    case MUIM_Draw: return mDraw(cl, obj, (struct MUIP_Draw *)msg);
    case MUIM_Transcript_Append: return mAppend(cl, obj, (struct MUIP_Transcript_Append *)msg);
    case MUIM_Transcript_Tick: return mTick(cl, obj);
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

int main(int argc, char **argv)
{
    LONG secs = argc > 1 ? atol(argv[1]) : 0;
    FILE *log = fopen("RAM:zt.log", "w");
#define MARK(m) do { if (log) { fprintf(log, "mark %s\n", m); fflush(log); } } while (0)
    MARK("main");
    /* "nocs": skip codesets.library, non-ASCII drawn as '?' (crash isolation) */
    BOOL nocs = FALSE;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "nocs")) nocs = TRUE;
        if (!strcmp(argv[i], "nofont")) g_nofont = TRUE;
    }
    if (!nocs) CodesetsBase = OpenLibrary("codesets.library", 6);
    MARK("codesets");
    struct MUI_CustomClass *mcc = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct Data),
                                                        (APTR)Transcript_Dispatcher);
    MARK("mcc");
    if (!mcc) { if (log) fprintf(log, "FAIL MUI_CreateCustomClass\n"); return 20; }
    Object *tr, *win;
    Object *app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"OCTranscript",
        MUIA_Application_Base, (IPTR)"OCTRANSCRIPT",
        SubWindow, (IPTR)(win = WindowObject,
            MUIA_Window_Title, (IPTR)"OpenCode - transcript spike",
            MUIA_Window_ID, MAKE_ID('O','C','T','R'),
            WindowContents, (IPTR)(VGroup,
                Child, (IPTR)(tr = NewObject(mcc->mcc_Class, NULL,
                    MUIA_Frame, MUIV_Frame_Text, MUIA_FillArea, FALSE, TAG_DONE)),
            End),
        End),
    End;
    if (!app) { if (log) fprintf(log, "FAIL ApplicationObject\n"); MUI_DeleteCustomClass(mcc); return 20; }
    MARK("app");
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)app, 2,
             MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    set(win, MUIA_Window_Open, TRUE);
    MARK("open");

    ULONG sigs = 0, start = 0;
    struct DateStamp ds; DateStamp(&ds); start = ds.ds_Days * 86400 + ds.ds_Minute * 60 + ds.ds_Tick / 50;
    while (DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs) != MUIV_Application_ReturnID_Quit) {
        if (sigs) {
            sigs = Wait(sigs | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
        }
        if (secs) {
            DateStamp(&ds);
            if ((ULONG)(ds.ds_Days * 86400 + ds.ds_Minute * 60 + ds.ds_Tick / 50) - start >= (ULONG)secs) break;
        }
    }
    struct Data *d = INST_DATA(mcc->mcc_Class, tr);
    if (log) {
        fprintf(log, "%s transcript: %ld/%ld bytes streamed in %ld-byte chunks, %ld draws, codesets=%s(%s), fonts body=%s mono=%s\n",
                d->feedpos == d->feedlen ? "PASS" : "FAIL", (long)d->feedpos, (long)d->feedlen, (long)d->chunk,
                (long)d->draws, CodesetsBase ? "yes" : "no", d->cs ? (char *)d->cs->name : "-",
                d->body ? "ok" : "-", d->mono ? "ok" : "-");
        fclose(log);
    }
    MUI_DisposeObject(app);
    MUI_DeleteCustomClass(mcc);
    if (CodesetsBase) CloseLibrary(CodesetsBase);
    return 0;
}
