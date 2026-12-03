/* transcript.h - OCTranscript, a Zune Area that draws the Markdown subset oc_view.h emits
 * (from the S0.7 spike). UTF-8 in; drawn through codesets.library in the system codeset.
 * It follows the tail until the user scrolls up with the attached Prop. Layout keeps each
 * source line's position, so a Set that only changes the tail lays out only the tail, and a
 * click reports the source line under the mouse (MUIA_Transcript_Clicked). */
#ifndef OC_TRANSCRIPT_H
#define OC_TRANSCRIPT_H
#include <exec/types.h>
#include <libraries/mui.h>

#define MUIM_Transcript_Set      0xfec00011   /* (STRPTR utf8, LONG len): replaces the text */
#define MUIM_Transcript_ScrollTo 0xfec00012   /* (LONG first): from the Prop */
#define MUIM_Transcript_SetProp  0xfec00013   /* (Object *prop) */
#define MUIM_Transcript_Stats    0xfec00014   /* (draws, len, height, laid, measures, lines) */
#define MUIM_Transcript_LineY    0xfec00016   /* (LONG line): its top y in the text, or -1 */
#define MUIM_Transcript_LineAt   0xfec00017   /* (LONG y): the line drawn there */
#define MUIA_Transcript_Clicked  0xfec00015   /* (LONG, get/notify): source line clicked */

struct MUIP_Transcript_Set { STACKED ULONG MethodID; STACKED STRPTR text; STACKED LONG len; };
struct MUIP_Transcript_ScrollTo { STACKED ULONG MethodID; STACKED LONG first; };
struct MUIP_Transcript_SetProp { STACKED ULONG MethodID; STACKED Object *prop; };
struct MUIP_Transcript_Stats { STACKED ULONG MethodID; STACKED LONG *draws; STACKED LONG *len; STACKED LONG *height;
                               STACKED LONG *laid; STACKED LONG *measures; STACKED LONG *lines; };
struct MUIP_Transcript_Line { STACKED ULONG MethodID; STACKED LONG value; };

struct MUI_CustomClass *Transcript_Create(void);
void Transcript_Delete(struct MUI_CustomClass *mcc);
#endif
