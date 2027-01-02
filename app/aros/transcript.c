/* transcript.c - see transcript.h. Layout and drawing come from spikes/s07-zune; the text is
 * converted to the system codeset once per Set, not per draw. */
#include "transcript.h"
#include "cs.h"
#include <intuition/classes.h>
#include <graphics/rastport.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <clib/alib_protos.h>
#include <stdlib.h>
#include <string.h>

#ifndef NM_WHEEL_UP
#define NM_WHEEL_UP   0x7a
#define NM_WHEEL_DOWN 0x7b
#endif

enum { B_PARA, B_H1, B_H2, B_BULLET, B_CODE };
enum { S_NORM, S_BOLD, S_CODE };

#ifdef OC_BLOOD
/* The block classification and word-wrap rule are in Blood under
 * OC_BLOOD (blood/bg.blood + glue_gui.c); fonts stay in C. */
int64_t gui_block_of(const char *s, size_t n);
int gui_wrap_word(long x, long tw, long x0, long w);
#endif

struct Data {
    char *buf; LONG len;                     /* local-codeset text */
    struct TextFont *body, *bold, *mono, *head;
    Object *prop;
    LONG total, width;                       /* laid-out height at width */
    LONG first;                              /* top pixel shown */
    BOOL follow;                             /* keep the tail in view */
    LONG draws;
    struct MUI_EventHandlerNode ehn;
    /* line cache: per source line its byte offset, top y (from 0) and whether it is inside
     * a ``` block. Lines before `keep` are still right after a Set; layout restarts there. */
    LONG *lo, *ly; UBYTE *lc; LONG nl, cap, keep;
    BOOL dirty;
    LONG laid, measures;                     /* lines laid out by measure(), measure() runs */
    LONG clicked;                            /* line of the last click */
};

struct ctx {
    struct RastPort *rp; struct Data *d; Object *obj;
    LONG x0, w, y, top, bottom, x, lineh;
    BOOL paint, record;
};

static BOOL grow(struct Data *d, LONG n)
{
    if (n <= d->cap) return TRUE;
    LONG cap = d->cap ? d->cap * 2 : 256;
    while (cap < n) cap *= 2;
    LONG *lo = realloc(d->lo, cap * sizeof *lo);
    if (lo) d->lo = lo;
    LONG *ly = realloc(d->ly, cap * sizeof *ly);
    if (ly) d->ly = ly;
    UBYTE *lc = realloc(d->lc, cap);
    if (lc) d->lc = lc;
    if (!lo || !ly || !lc) return FALSE;
    d->cap = cap;
    return TRUE;
}

/* The last cached line whose top is at or above y (content coordinates). */
static LONG line_at(struct Data *d, LONG y)
{
    LONG lo = 0, hi = d->nl - 1;
    if (hi < 0) return 0;
    while (lo < hi) {
        LONG mid = (lo + hi + 1) / 2;
        if (d->ly[mid] <= y) lo = mid; else hi = mid - 1;
    }
    return lo;
}

static struct TextFont *font_for(struct Data *d, int style, int block)
{
    if (block == B_H1 || block == B_H2) return d->head ? d->head : d->bold;
    if (block == B_CODE || style == S_CODE) return d->mono;
    return style == S_BOLD ? d->bold : d->body;
}

static BOOL visible(struct ctx *c) { return c->paint && c->y + c->lineh > c->top && c->y < c->bottom; }

static void put_word(struct ctx *c, const char *w, LONG n, int style, int block)
{
    struct TextFont *f = font_for(c->d, style, block);
    SetFont(c->rp, f);
    LONG tw = TextLength(c->rp, (STRPTR)w, n);
#ifdef OC_BLOOD
    if (gui_wrap_word(c->x, tw, c->x0, c->w)) {
#else
    if (c->x > c->x0 && c->x + tw > c->x0 + c->w) {
#endif
        c->y += c->lineh; c->x = c->x0;
        if (n && w[0] == ' ') { w++; n--; tw = TextLength(c->rp, (STRPTR)w, n); }
    }
    if (visible(c)) {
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

static void flow(struct ctx *c, const char *s, LONG n, int block)
{
    int style = S_NORM;
    LONG i = 0, start = 0;
    while (i <= n) {
        BOOL toggle_b = (i + 1 < n && s[i] == '*' && s[i + 1] == '*' && style != S_CODE);
        BOOL toggle_c = (i < n && s[i] == '`');
        BOOL brk = (i == n) || s[i] == ' ' || toggle_b || toggle_c;
        if (brk) {
            if (i > start) put_word(c, s + start, i - start, style, block);
            if (i == n) break;
            if (toggle_b) { style = style == S_BOLD ? S_NORM : S_BOLD; i += 2; start = i; continue; }
            if (toggle_c) { style = style == S_CODE ? S_NORM : S_CODE; i++; start = i; continue; }
            start = i;
            i++;
            continue;
        }
        i++;
    }
}

/* Lays out from cached line `start` (0: the top). With c->record, fills the cache on the way. */
static LONG layout(struct ctx *c, LONG start)
{
    struct Data *d = c->d;
    LONG base = c->y;
    if (start >= d->nl) start = 0;
    BOOL incode = start ? d->lc[start] : FALSE;
    LONG p = start ? d->lo[start] : 0, idx = start;
    if (start) c->y += d->ly[start];
    while (p < d->len) {
        if (c->record) {
            if (grow(d, idx + 1)) { d->lo[idx] = p; d->ly[idx] = c->y - base; d->lc[idx] = incode; }
            else c->record = FALSE;
        }
        idx++;
        LONG e = p;
        while (e < d->len && d->buf[e] != '\n') e++;
        const char *ln = d->buf + p; LONG n = e - p;
        p = e + 1;
        if (c->paint && c->y > c->bottom) break;            /* below the view: done */
        if (n >= 3 && !strncmp(ln, "```", 3)) { incode = !incode; c->y += 4; continue; }
        if (incode) {
            SetFont(c->rp, d->mono);
            c->lineh = d->mono->tf_YSize + 3;
            if (visible(c)) {
                SetAPen(c->rp, _pens(c->obj)[MPEN_HALFSHINE]);
                RectFill(c->rp, c->x0, c->y, c->x0 + c->w - 1, c->y + c->lineh - 1);
                SetAPen(c->rp, _pens(c->obj)[MPEN_TEXT]);
                SetDrMd(c->rp, JAM1);
                Move(c->rp, c->x0 + 6, c->y + d->mono->tf_Baseline + 1);
                struct TextExtent te;
                LONG fit = TextFit(c->rp, (STRPTR)ln, n, &te, NULL, 1, c->w - 12, c->lineh);
                Text(c->rp, (STRPTR)ln, fit);
            }
            c->y += c->lineh; c->x = c->x0;
            continue;
        }
        if (n == 0) { c->y += d->body->tf_YSize / 2; continue; }
#ifdef OC_BLOOD
        int64_t bo = gui_block_of(ln, n);
        int block = bo < 0 ? B_PARA : (int)(bo & 255);
        if (bo >= 0) { LONG skip = (bo >> 8) & 255; ln += skip; n -= skip; }
#else
        int block = B_PARA;
        if (n >= 2 && !strncmp(ln, "# ", 2)) { block = B_H1; ln += 2; n -= 2; }
        else if (n >= 3 && !strncmp(ln, "## ", 3)) { block = B_H2; ln += 3; n -= 3; }
        else if (n >= 2 && (!strncmp(ln, "- ", 2) || !strncmp(ln, "* ", 2))) { block = B_BULLET; ln += 2; n -= 2; }
#endif
        struct TextFont *f = font_for(d, S_NORM, block);
        c->lineh = (block == B_H1 || block == B_H2 ? f->tf_YSize
                    : d->body->tf_YSize > d->mono->tf_YSize ? d->body->tf_YSize : d->mono->tf_YSize) + 2;
        LONG indent = block == B_BULLET ? 16 : 0;
        LONG saved_x0 = c->x0, saved_w = c->w;
        if (block == B_BULLET && visible(c)) {
            SetAPen(c->rp, _pens(c->obj)[MPEN_TEXT]);
            RectFill(c->rp, c->x0 + 5, c->y + c->lineh / 2 - 2, c->x0 + 8, c->y + c->lineh / 2 + 1);
        }
        if (block == B_H2 && visible(c) && c->y > c->top + 4) {
            SetAPen(c->rp, _pens(c->obj)[MPEN_HALFSHADOW]);
            RectFill(c->rp, c->x0, c->y, c->x0 + c->w - 1, c->y);
        }
        if (block == B_H2) c->y += 3;
        c->x0 += indent; c->w -= indent; c->x = c->x0;
        if (block == B_H1) c->y += 4;
        flow(c, ln, n, block);
        c->y += c->lineh; c->x0 = saved_x0; c->w = saved_w; c->x = c->x0;
        if (block == B_H1 || block == B_H2) c->y += 3;
    }
    if (c->record) { d->laid += idx - start; d->nl = idx; }
    else if (!c->paint) d->nl = 0;               /* cache could not grow: do not trust it */
    return c->y;
}

static struct TextFont *open_font(const char *name, UWORD size)
{
    struct TextAttr ta = { (STRPTR)name, size, 0, 0 };
    return OpenDiskFont(&ta);
}

static void measure(struct Data *d, Object *obj)
{
    struct ctx c = { _rp(obj), d, obj, 0, _mwidth(obj) - 8, 0, 0, 0, 0, 0, FALSE, TRUE };
    struct TextFont *old = _rp(obj)->Font;
    LONG start = d->width == _mwidth(obj) ? d->keep : 0;
    d->total = layout(&c, start) + 4;
    d->width = _mwidth(obj);
    d->keep = d->nl;
    d->dirty = FALSE;
    d->measures++;
    SetFont(_rp(obj), old);
}

static void update_prop(struct Data *d, Object *obj)
{
    if (!d->prop) return;
    LONG vis = _mheight(obj);
    SetAttrs(d->prop, MUIA_NoNotify, TRUE, MUIA_Prop_Entries, d->total > vis ? d->total : vis,
             MUIA_Prop_Visible, vis, MUIA_Prop_First, d->first, TAG_DONE);
}

static void clamp(struct Data *d, Object *obj)
{
    LONG max = d->total - _mheight(obj);
    if (max < 0) max = 0;
    if (d->follow || d->first > max) d->first = max;
    if (d->first < 0) d->first = 0;
    d->follow = d->first >= max;
}

static IPTR mDraw(struct IClass *cl, Object *obj, struct MUIP_Draw *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    DoSuperMethodA(cl, obj, (Msg)msg);
    if (!(msg->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
    struct RastPort *rp = _rp(obj);
    if (d->dirty || d->width != _mwidth(obj)) measure(d, obj);
    clamp(d, obj);
    APTR clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj));
    /* the list background from the Zune prefs, as lists have it */
    DoMethod(obj, MUIM_DrawBackground, _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj), _mleft(obj), _mtop(obj), 0);
    struct ctx p = { rp, d, obj, _mleft(obj) + 4, _mwidth(obj) - 8, _mtop(obj) + 2 - d->first,
                     _mtop(obj), _mbottom(obj) + 1, 0, 0, TRUE, FALSE };
    p.x = p.x0;
    layout(&p, line_at(d, d->first));
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
    update_prop(d, obj);
    d->draws++;
    return 0;
}

/* The last cached line starting at or before byte `off`. */
static LONG line_at_offset(struct Data *d, LONG off)
{
    LONG lo = 0, hi = d->nl - 1;
    while (lo < hi) {
        LONG mid = (lo + hi + 1) / 2;
        if (d->lo[mid] <= off) lo = mid; else hi = mid - 1;
    }
    return lo;
}

static IPTR mSet(struct IClass *cl, Object *obj, struct MUIP_Transcript_Set *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    char *t = cs_to_local(msg->text ? (const char *)msg->text : "", msg->text ? msg->len : 0);
    if (!t) return FALSE;
    LONG len = (LONG)strlen(t), same = 0;
    while (d->buf && same < d->len && same < len && d->buf[same] == t[same]) same++;
    if (d->buf && same == len && len == d->len) { free(t); return TRUE; }   /* nothing new */
    free(d->buf);
    d->buf = t; d->len = len;
    /* lines that start at or before the first change are laid out again from there */
    LONG k = d->nl ? line_at_offset(d, same) : 0;
    if (k < d->keep) d->keep = k;
    d->dirty = TRUE;
    MUI_Redraw(obj, MADF_DRAWOBJECT);
    return TRUE;
}

static IPTR mScrollTo(struct IClass *cl, Object *obj, struct MUIP_Transcript_ScrollTo *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    if (msg->first == d->first) return 0;
    d->first = msg->first;
    d->follow = FALSE;                   /* clamp() turns it back on at the bottom */
    MUI_Redraw(obj, MADF_DRAWOBJECT);
    return 0;
}

static IPTR mHandleEvent(struct IClass *cl, Object *obj, struct MUIP_HandleEvent *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    if (!msg->imsg) return 0;
    WORD mx = msg->imsg->MouseX, my = msg->imsg->MouseY;
    if (mx < _mleft(obj) || mx > _mright(obj) || my < _mtop(obj) || my > _mbottom(obj)) return 0;
    UWORD code = msg->imsg->Code;
    if (msg->imsg->Class == IDCMP_MOUSEBUTTONS) {
        if (code != SELECTDOWN || !d->nl) return 0;
        d->clicked = line_at(d, my - _mtop(obj) - 2 + d->first);
        SetAttrs(obj, MUIA_Transcript_Clicked, d->clicked, TAG_DONE);
        return MUI_EventHandlerRC_Eat;
    }
    if (msg->imsg->Class != IDCMP_RAWKEY) return 0;
    if (code != NM_WHEEL_UP && code != NM_WHEEL_DOWN) return 0;
    LONG step = d->body ? d->body->tf_YSize * 3 : 40;
    DoMethod(obj, MUIM_Transcript_ScrollTo, d->first + (code == NM_WHEEL_UP ? -step : step));
    return MUI_EventHandlerRC_Eat;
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
        d->follow = TRUE;
        d->width = -1;
        d->clicked = -1;
        return (IPTR)o;
    }
    case OM_DISPOSE:
        d = INST_DATA(cl, obj);
        free(d->buf);
        free(d->lo); free(d->ly); free(d->lc);
        break;
    case OM_GET: {
        struct opGet *g = (struct opGet *)msg;
        if (g->opg_AttrID == MUIA_Transcript_Clicked) {
            *g->opg_Storage = (IPTR)((struct Data *)INST_DATA(cl, obj))->clicked;
            return TRUE;
        }
        break;
    }
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj);
        d->body = open_font("Vera Sans.font", 14);
        d->bold = open_font("Vera Sans Bold.font", 14);
        d->mono = open_font("Vera Mono.font", 13);
        d->head = open_font("Vera Sans Bold.font", 17);
        if (!d->body) d->body = _font(obj);
        if (!d->bold) d->bold = d->body;
        if (!d->mono) d->mono = d->body;
        d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS;
        d->ehn.ehn_Priority = 0; d->ehn.ehn_Flags = 0;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn);
        d->width = -1;
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj);
        DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn);
        if (d->head && d->head != d->bold) CloseFont(d->head);
        if (d->mono && d->mono != d->body) CloseFont(d->mono);
        if (d->bold && d->bold != d->body) CloseFont(d->bold);
        if (d->body && d->body != _font(obj)) CloseFont(d->body);
        d->head = d->bold = d->mono = d->body = NULL;
        break;
    case MUIM_AskMinMax: {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        mm->MinWidth += 200; mm->DefWidth += 560; mm->MaxWidth += MUI_MAXMAX;
        mm->MinHeight += 100; mm->DefHeight += 400; mm->MaxHeight += MUI_MAXMAX;
        return 0;
    }
    case MUIM_Draw: return mDraw(cl, obj, (struct MUIP_Draw *)msg);
    case MUIM_HandleEvent: return mHandleEvent(cl, obj, (struct MUIP_HandleEvent *)msg);
    case MUIM_Transcript_Set: return mSet(cl, obj, (struct MUIP_Transcript_Set *)msg);
    case MUIM_Transcript_ScrollTo: return mScrollTo(cl, obj, (struct MUIP_Transcript_ScrollTo *)msg);
    case MUIM_Transcript_SetProp:
        d = INST_DATA(cl, obj);
        d->prop = ((struct MUIP_Transcript_SetProp *)msg)->prop;
        return 0;
    case MUIM_Transcript_Stats: {
        struct MUIP_Transcript_Stats *m = (struct MUIP_Transcript_Stats *)msg;
        d = INST_DATA(cl, obj);
        if (m->draws) *m->draws = d->draws;
        if (m->len) *m->len = d->len;
        if (m->height) *m->height = d->total;
        if (m->laid) *m->laid = d->laid;
        if (m->measures) *m->measures = d->measures;
        if (m->lines) *m->lines = d->nl;
        return 0;
    }
    case MUIM_Transcript_LineY: {
        LONG line = ((struct MUIP_Transcript_Line *)msg)->value;
        d = INST_DATA(cl, obj);
        return line >= 0 && line < d->nl ? (IPTR)d->ly[line] : (IPTR)-1;
    }
    case MUIM_Transcript_LineAt:
        d = INST_DATA(cl, obj);
        return (IPTR)line_at(d, ((struct MUIP_Transcript_Line *)msg)->value);
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

struct MUI_CustomClass *Transcript_Create(void)
{
    return MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct Data), (APTR)Transcript_Dispatcher);
}

void Transcript_Delete(struct MUI_CustomClass *mcc)
{
    if (mcc) MUI_DeleteCustomClass(mcc);
}
