/* glue_gui.c - the pure decisions of the Zune GUI (app/aros),
 * unchanged, on top of the Blood library (blood/bg.blood): the
 * UTF-8 tail trim, the block classification and word-wrap rule,
 * the diff cell rule and the @word rule. The MUI drawing, fonts
 * and codesets stay in C (only the decisions are left out under
 * OC_BLOOD). Every Blood call runs under the lock (ocb_lock.h)
 * and a trap fails the decision, as a C error does. */
#include <string.h>
#include "ocb.h"
#include "ocb_lock.h"

/* trimmed length, or -1 on trap */
long gui_cs_trim(const char *s, long n)
{
    int64_t r;
    ocb_enter();
    r = bg_cs_trim((const uint8_t *)s, n >= 0 ? (size_t)n : strlen(s), (int64_t)n);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : (long)r;
}

/* block | skip << 8; -1 on trap */
int64_t gui_block_of(const char *s, size_t n)
{
    int64_t r;
    ocb_enter();
    r = bg_block_of((const uint8_t *)s, n);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

int gui_wrap_word(long x, long tw, long x0, long w)
{
    int64_t r;
    ocb_enter();
    r = bg_wrap_word((int64_t)x, (int64_t)tw, (int64_t)x0, (int64_t)w);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (int)r;
}

/* bg | sign << 8 | numbered << 16; -1 on trap */
int64_t gui_cell_kind(int kind)
{
    int64_t r;
    ocb_enter();
    r = bg_cell_kind((int64_t)kind);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

/* index of the @word, or -1 */
int64_t gui_at_word(const char *t)
{
    int64_t r;
    ocb_enter();
    r = bg_at_word((const uint8_t *)t, strlen(t));
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}
