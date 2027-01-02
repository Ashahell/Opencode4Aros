/* diffview.c - see diffview.h. Every row is one font line high, so layout is arithmetic. */
#include "diffview.h"
#include "cs.h"
#include <intuition/classes.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <graphics/view.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/diskfont.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef NM_WHEEL_UP
#define NM_WHEEL_UP   0x7a
#define NM_WHEEL_DOWN 0x7b
#endif

enum { P_ADD, P_DEL, P_HUNK, P_GUTTER, P_COUNT };
static const ULONG RGB[P_COUNT] = { 0xD8F5D8, 0xF8D8D8, 0xDDE6F4, 0xEDEDED };

#ifdef OC_BLOOD
/* The cell background/sign/numbering rule is in Blood under
 * OC_BLOOD (blood/bg.blood + glue_gui.c); drawing stays in C. */
int64_t gui_cell_kind(int kind);
#endif

struct Data {
    oc_diff *d;
    char **local;                 /* per line: the text in the system codeset */
    BOOL sides;
    LONG first;                   /* top pixel shown */
    Object *prop;
    struct TextFont *mono;
    struct ColorMap *cm;
    LONG pen[P_COUNT];
    BOOL truecolor;               /* draw tints as RGB, not pens */
    LONG draws;
    BOOL shown;                   /* between Setup and Cleanup */
    struct MUI_EventHandlerNode ehn;
};

static void drop(struct Data *d)
{
    if (d->local && d->d) for (int i = 0; i < d->d->n; i++) free(d->local[i]);
    free(d->local);
    d->local = NULL;
    oc_diff_free(d->d);
    d->d = NULL;
}

static LONG rows_of(struct Data *d) { return !d->d ? 0 : d->sides ? d->d->np : d->d->n; }
static LONG line_h(struct Data *d) { return d->mono ? d->mono->tf_YSize + 2 : 14; }

static void clamp(struct Data *d, Object *obj)
{
    LONG max = rows_of(d) * line_h(d) + 4 - _mheight(obj);
    if (max < 0) max = 0;
    if (d->first > max) d->first = max;
    if (d->first < 0) d->first = 0;
}

static void update_prop(struct Data *d, Object *obj)
{
    if (!d->prop) return;
    LONG total = rows_of(d) * line_h(d) + 4, vis = _mheight(obj);
    SetAttrs(d->prop, MUIA_NoNotify, TRUE, MUIA_Prop_Entries, total > vis ? total : vis,
             MUIA_Prop_Visible, vis, MUIA_Prop_First, d->first, TAG_DONE);
}

/* a tinted box: exact RGB on deep screens, the nearest pen (or fallback) on palette screens */
static void tint(struct Data *d, struct RastPort *rp, int p, LONG fallback, LONG x0, LONG y0, LONG x1, LONG y1)
{
    if (d->truecolor) {
        SetRPAttrs(rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, RGB[p], TAG_DONE);
        RectFill(rp, x0, y0, x1, y1);
        SetRPAttrs(rp, RPTAG_PenMode, TRUE, TAG_DONE);
        return;
    }
    SetAPen(rp, d->pen[p] >= 0 ? d->pen[p] : fallback);
    RectFill(rp, x0, y0, x1, y1);
}

/* One cell: gutter number(s), a sign, the text; background by kind. */
static void cell(struct Data *d, Object *obj, struct RastPort *rp, int li, LONG x, LONG w, LONG y, int numbers, LONG digw)
{
    LONG lh = line_h(d);
    if (li < 0) {                                   /* empty side of a one-sided change */
        tint(d, rp, P_GUTTER, _pens(obj)[MPEN_HALFSHINE], x, y, x + w - 1, y + lh - 1);
        return;
    }
    const oc_diff_line *l = &d->d->lines[li];
#ifdef OC_BLOOD
    int64_t ck = gui_cell_kind(l->kind);
    int bg = ck < 0 ? -1 : (int)((ck & 255) - 1);
    int numbered = ck >= 0 && ((ck >> 16) & 255) != 0;
    char sign = ck < 0 ? ' ' : (char)((ck >> 8) & 255);
#else
    int bg = l->kind == OC_DIFF_ADD ? P_ADD : l->kind == OC_DIFF_DEL ? P_DEL
           : (l->kind == OC_DIFF_HUNK || l->kind == OC_DIFF_NOTE) ? P_HUNK : -1;
    int numbered = l->kind != OC_DIFF_HUNK && l->kind != OC_DIFF_NOTE;
    char sign = l->kind == OC_DIFF_ADD ? '+' : l->kind == OC_DIFF_DEL ? '-' : ' ';
#endif
    if (bg >= 0) tint(d, rp, bg, _pens(obj)[MPEN_HALFSHINE], x, y, x + w - 1, y + lh - 1);
    else DoMethod(obj, MUIM_DrawBackground, x, y, w, lh, x, y, 0);
    char num[24] = "";
    if (numbered) {
        char o[12] = "", n[12] = "";
        if (l->old_no) snprintf(o, sizeof o, "%d", l->old_no);
        if (l->new_no) snprintf(n, sizeof n, "%d", l->new_no);
        if (numbers == 2) snprintf(num, sizeof num, "%5s %5s", o, n);
        else snprintf(num, sizeof num, "%5s", *n ? n : o);
    }
    LONG gw = numbers * 6 * digw;
    tint(d, rp, P_GUTTER, _pens(obj)[MPEN_HALFSHINE], x, y, x + gw - 1, y + lh - 1);
    SetDrMd(rp, JAM1);
    SetAPen(rp, _pens(obj)[MPEN_HALFSHADOW]);
    Move(rp, x, y + d->mono->tf_Baseline + 1);
    Text(rp, num, strlen(num));
    SetAPen(rp, _pens(obj)[MPEN_TEXT]);
    LONG tx = x + gw + 4;
    if (numbered) {
        Move(rp, tx, y + d->mono->tf_Baseline + 1);
        Text(rp, &sign, 1);
        tx += digw * 2;
    }
    const char *t = d->local && d->local[li] ? d->local[li] : "";
    LONG len = strlen(t), room = x + w - tx - 2;
    if (room <= 0 || !len) return;
    struct TextExtent te;
    LONG fit = TextFit(rp, (STRPTR)t, len, &te, NULL, 1, room, lh);
    Move(rp, tx, y + d->mono->tf_Baseline + 1);
    Text(rp, (STRPTR)t, fit);
}

static IPTR mDraw(struct IClass *cl, Object *obj, struct MUIP_Draw *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    DoSuperMethodA(cl, obj, (Msg)msg);
    if (!(msg->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
    struct RastPort *rp = _rp(obj);
    clamp(d, obj);
    APTR clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj));
    /* the list background from the Zune prefs, as lists have it */
    DoMethod(obj, MUIM_DrawBackground, _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj), _mleft(obj), _mtop(obj), 0);
    if (d->d && d->mono) {
        struct TextFont *old = rp->Font;
        SetFont(rp, d->mono);
        LONG lh = line_h(d), digw = TextLength(rp, "0", 1);
        LONG top = d->first / lh, rows = rows_of(d);
        LONG y = _mtop(obj) + 2 - (d->first - top * lh);
        LONG x0 = _mleft(obj) + 2, w = _mwidth(obj) - 4;
        for (LONG r = top; r < rows && y <= _mbottom(obj); r++, y += lh) {
            if (!d->sides) { cell(d, obj, rp, (int)r, x0, w, y, d->d->plain ? 1 : 2, digw); continue; }
            oc_diff_pair p = d->d->pairs[r];
            if (p.left == p.right) { cell(d, obj, rp, p.left, x0, w, y, 1, digw); continue; }
            LONG half = w / 2;
            cell(d, obj, rp, p.left, x0, half - 1, y, 1, digw);
            cell(d, obj, rp, p.right, x0 + half + 1, w - half - 1, y, 1, digw);
        }
        SetFont(rp, old);
    }
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
    update_prop(d, obj);
    d->draws++;
    return 0;
}

static void redraw_top(struct Data *d, Object *obj)
{
    d->first = 0;
    if (d->shown) MUI_Redraw(obj, MADF_DRAWOBJECT);
}

static IPTR mSet(struct IClass *cl, Object *obj, oc_diff *nd)
{
    struct Data *d = INST_DATA(cl, obj);
    drop(d);
    d->d = nd;
    if (nd && nd->n) {
        d->local = calloc((size_t)nd->n, sizeof *d->local);
        if (d->local)
            for (int i = 0; i < nd->n; i++) {
                /* tabs as spaces: the mono font has no tab stops */
                char *tmp = malloc((size_t)nd->lines[i].len * 4 + 1);
                if (!tmp) continue;
                int k = 0;
                for (int j = 0; j < nd->lines[i].len; j++) {
                    char c = nd->lines[i].text[j];
                    if (c == '\t') { do tmp[k++] = ' '; while (k % 4); }
                    else tmp[k++] = c;
                }
                tmp[k] = 0;
                d->local[i] = cs_to_local(tmp, k);
                free(tmp);
            }
    }
    redraw_top(d, obj);
    return TRUE;
}

static IPTR mHandleEvent(struct IClass *cl, Object *obj, struct MUIP_HandleEvent *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    if (!msg->imsg || msg->imsg->Class != IDCMP_RAWKEY) return 0;
    UWORD code = msg->imsg->Code;
    if (code != NM_WHEEL_UP && code != NM_WHEEL_DOWN) return 0;
    WORD mx = msg->imsg->MouseX, my = msg->imsg->MouseY;
    if (mx < _mleft(obj) || mx > _mright(obj) || my < _mtop(obj) || my > _mbottom(obj)) return 0;
    d->first += (code == NM_WHEEL_UP ? -3 : 3) * line_h(d);
    MUI_Redraw(obj, MADF_DRAWOBJECT);
    return MUI_EventHandlerRC_Eat;
}

BOOPSI_DISPATCHER(IPTR, DiffView_Dispatcher, cl, obj, msg)
{
    struct Data *d;
    switch (msg->MethodID) {
    case OM_NEW: {
        Object *o = (Object *)DoSuperMethodA(cl, obj, msg);
        if (!o) return 0;
        d = INST_DATA(cl, o);
        memset(d, 0, sizeof *d);
        for (int i = 0; i < P_COUNT; i++) d->pen[i] = -1;
        return (IPTR)o;
    }
    case OM_DISPOSE:
        drop(INST_DATA(cl, obj));
        break;
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d = INST_DATA(cl, obj);
        {
            struct TextAttr ta = { (STRPTR)"Vera Mono.font", 13, 0, 0 };
            d->mono = OpenDiskFont(&ta);
            if (!d->mono) d->mono = _font(obj);
        }
        d->cm = _screen(obj)->ViewPort.ColorMap;
        d->truecolor = GetBitMapAttr(_screen(obj)->RastPort.BitMap, BMA_DEPTH) > 8;
        for (int i = 0; i < P_COUNT; i++) {
            ULONG c = RGB[i];
            d->pen[i] = ObtainBestPen(d->cm, ((c >> 16) & 255) * 0x01010101UL, ((c >> 8) & 255) * 0x01010101UL,
                                      (c & 255) * 0x01010101UL, OBP_Precision, PRECISION_GUI, TAG_DONE);
        }
        d->ehn.ehn_Object = obj; d->ehn.ehn_Class = cl; d->ehn.ehn_Events = IDCMP_RAWKEY;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (IPTR)&d->ehn);
        d->shown = TRUE;
        return TRUE;
    case MUIM_Cleanup:
        d = INST_DATA(cl, obj);
        DoMethod(_win(obj), MUIM_Window_RemEventHandler, (IPTR)&d->ehn);
        d->shown = FALSE;
        for (int i = 0; i < P_COUNT; i++) if (d->pen[i] >= 0) { ReleasePen(d->cm, d->pen[i]); d->pen[i] = -1; }
        if (d->mono && d->mono != _font(obj)) CloseFont(d->mono);
        d->mono = NULL;
        break;
    case MUIM_AskMinMax: {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        mm->MinWidth += 200; mm->DefWidth += 600; mm->MaxWidth += MUI_MAXMAX;
        mm->MinHeight += 80; mm->DefHeight += 360; mm->MaxHeight += MUI_MAXMAX;
        return 0;
    }
    case MUIM_Draw: return mDraw(cl, obj, (struct MUIP_Draw *)msg);
    case MUIM_HandleEvent: return mHandleEvent(cl, obj, (struct MUIP_HandleEvent *)msg);
    case MUIM_DiffView_Set: return mSet(cl, obj, ((struct MUIP_DiffView_Set *)msg)->d);
    case MUIM_DiffView_Sides:
        d = INST_DATA(cl, obj);
        d->sides = ((struct MUIP_DiffView_Long *)msg)->value != 0;
        redraw_top(d, obj);
        return 0;
    case MUIM_DiffView_ScrollTo:
        d = INST_DATA(cl, obj);
        if (d->first == ((struct MUIP_DiffView_Long *)msg)->value) return 0;
        d->first = ((struct MUIP_DiffView_Long *)msg)->value;
        MUI_Redraw(obj, MADF_DRAWOBJECT);
        return 0;
    case MUIM_DiffView_SetProp:
        d = INST_DATA(cl, obj);
        d->prop = ((struct MUIP_DiffView_SetProp *)msg)->prop;
        return 0;
    case MUIM_DiffView_Stats: {
        struct MUIP_DiffView_Stats *m = (struct MUIP_DiffView_Stats *)msg;
        d = INST_DATA(cl, obj);
        if (m->rows) *m->rows = rows_of(d);
        if (m->draws) *m->draws = d->draws;
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

struct MUI_CustomClass *DiffView_Create(void)
{
    return MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct Data), (APTR)DiffView_Dispatcher);
}

void DiffView_Delete(struct MUI_CustomClass *mcc)
{
    if (mcc) MUI_DeleteCustomClass(mcc);
}
