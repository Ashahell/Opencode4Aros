/* qrview.c - see qrview.h. */
#include "qrview.h"
#include <intuition/classes.h>
#include <graphics/rastport.h>
#include <graphics/view.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <clib/alib_protos.h>
#include <string.h>

#define QUIET 4          /* light modules around the symbol */

struct Data { oc_qr q; BOOL have; LONG black, white; struct ColorMap *cm; };

/* exact black and white, whatever the screen's pens are, so any camera reads it */
static LONG best_pen(struct ColorMap *cm, ULONG v)
{
    return ObtainBestPen(cm, v, v, v, OBP_Precision, PRECISION_EXACT, TAG_DONE);
}

static IPTR mDraw(struct IClass *cl, Object *obj, struct MUIP_Draw *msg)
{
    struct Data *d = INST_DATA(cl, obj);
    DoSuperMethodA(cl, obj, (Msg)msg);
    if (!(msg->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE))) return 0;
    struct RastPort *rp = _rp(obj);
    LONG w = _mwidth(obj), h = _mheight(obj);
    SetAPen(rp, d->white >= 0 ? d->white : _pens(obj)[MPEN_SHINE]);
    RectFill(rp, _mleft(obj), _mtop(obj), _mright(obj), _mbottom(obj));
    if (!d->have) return 0;
    LONG side = d->q.size + 2 * QUIET, px = (w < h ? w : h) / side;
    if (px < 1) px = 1;
    LONG x0 = _mleft(obj) + (w - side * px) / 2 + QUIET * px, y0 = _mtop(obj) + (h - side * px) / 2 + QUIET * px;
    SetAPen(rp, d->black >= 0 ? d->black : _pens(obj)[MPEN_TEXT]);
    for (int y = 0; y < d->q.size; y++)
        for (int x = 0; x < d->q.size; x++) {
            if (!d->q.m[y][x]) continue;
            int run = 1;                                   /* one RectFill per dark run */
            while (x + run < d->q.size && d->q.m[y][x + run]) run++;
            RectFill(rp, x0 + x * px, y0 + y * px, x0 + (x + run) * px - 1, y0 + (y + 1) * px - 1);
            x += run - 1;
        }
    return 0;
}

BOOPSI_DISPATCHER(IPTR, QRView_Dispatcher, cl, obj, msg)
{
    switch (msg->MethodID) {
    case OM_NEW: {
        Object *o = (Object *)DoSuperMethodA(cl, obj, msg);
        if (o) {
            struct Data *d = INST_DATA(cl, o);
            memset(d, 0, sizeof *d);
            d->black = d->white = -1;
        }
        return (IPTR)o;
    }
    case MUIM_Setup: {
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        struct Data *d = INST_DATA(cl, obj);
        d->cm = _screen(obj)->ViewPort.ColorMap;
        d->black = best_pen(d->cm, 0);
        d->white = best_pen(d->cm, 0xFFFFFFFF);
        return TRUE;
    }
    case MUIM_Cleanup: {
        struct Data *d = INST_DATA(cl, obj);
        if (d->black >= 0) ReleasePen(d->cm, d->black);
        if (d->white >= 0) ReleasePen(d->cm, d->white);
        d->black = d->white = -1;
        break;
    }
    case MUIM_AskMinMax: {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        /* version 10 at 4 pixels per module */
        mm->MinWidth += (OC_QR_MAX + 2 * QUIET) * 4; mm->DefWidth += (OC_QR_MAX + 2 * QUIET) * 5;
        mm->MaxWidth += MUI_MAXMAX;
        mm->MinHeight += (OC_QR_MAX + 2 * QUIET) * 4; mm->DefHeight += (OC_QR_MAX + 2 * QUIET) * 5;
        mm->MaxHeight += MUI_MAXMAX;
        return 0;
    }
    case MUIM_Draw: return mDraw(cl, obj, (struct MUIP_Draw *)msg);
    case MUIM_QRView_Set: {
        struct Data *d = INST_DATA(cl, obj);
        const oc_qr *q = ((struct MUIP_QRView_Set *)msg)->q;
        d->have = q != NULL;
        if (q) d->q = *q;
        MUI_Redraw(obj, MADF_DRAWOBJECT);
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

struct MUI_CustomClass *QRView_Create(void)
{
    return MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct Data), (APTR)QRView_Dispatcher);
}

void QRView_Delete(struct MUI_CustomClass *mcc)
{
    if (mcc) MUI_DeleteCustomClass(mcc);
}
