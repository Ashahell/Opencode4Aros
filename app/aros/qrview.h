/* qrview.h - OCQRView, a Zune Area that draws an oc_qr symbol with its quiet zone, as large
 * as whole pixels per module allow. */
#ifndef OC_QRVIEW_H
#define OC_QRVIEW_H
#include <exec/types.h>
#include <libraries/mui.h>
#include "oc_qr.h"

#define MUIM_QRView_Set 0xfec00021   /* (const oc_qr *q): copies it; NULL clears */
struct MUIP_QRView_Set { STACKED ULONG MethodID; STACKED const oc_qr *q; };

struct MUI_CustomClass *QRView_Create(void);
void QRView_Delete(struct MUI_CustomClass *mcc);
#endif
