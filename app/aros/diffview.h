/* diffview.h - OCDiffView, a Zune Area that draws an oc_diff: unified (one column, old and
 * new line numbers) or side by side, additions and deletions on tinted rows, in the mono font.
 * Plain files (oc_diff_text) show as numbered lines. Scrolls with an attached Prop and the
 * mouse wheel. Text is UTF-8 in; it is converted to the system codeset once per Set. */
#ifndef OC_DIFFVIEW_H
#define OC_DIFFVIEW_H
#include <exec/types.h>
#include <libraries/mui.h>
#include "oc_diff.h"

#define MUIM_DiffView_Set      0xfec00031   /* (oc_diff *d): takes ownership; NULL clears */
#define MUIM_DiffView_Sides    0xfec00032   /* (LONG on): side by side */
#define MUIM_DiffView_ScrollTo 0xfec00033   /* (LONG first): top pixel, from the Prop */
#define MUIM_DiffView_SetProp  0xfec00034   /* (Object *prop) */
#define MUIM_DiffView_Stats    0xfec00035   /* (LONG *rows, LONG *draws) */

struct MUIP_DiffView_Set { STACKED ULONG MethodID; STACKED oc_diff *d; };
struct MUIP_DiffView_Long { STACKED ULONG MethodID; STACKED LONG value; };
struct MUIP_DiffView_SetProp { STACKED ULONG MethodID; STACKED Object *prop; };
struct MUIP_DiffView_Stats { STACKED ULONG MethodID; STACKED LONG *rows; STACKED LONG *draws; };

struct MUI_CustomClass *DiffView_Create(void);
void DiffView_Delete(struct MUI_CustomClass *mcc);
#endif
