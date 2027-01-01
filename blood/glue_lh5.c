/* glue_lh5.c - the -lh5- decoder interface of ocore/src/oc_update.c, unchanged, on top of
 * the Blood library: int oc_lh5_unpack(FILE *f, unsigned long comp, unsigned long orig,
 * FILE *o, unsigned *crc). It returns 0 or -1, and on 0 *crc is the CRC-16 of all decoded
 * bytes; where f ends does not matter (oc_lha_unpack seeks) and what o holds after a -1
 * does not matter.
 *
 * The C decoder (oc_update.c, under #ifndef OC_BLOOD) read the stream byte by byte and
 * wrote its 64 KB out buffer to o as it filled it. Here Blood decodes (blood/bl.blood):
 * the glue owns every buffer - it reads at most comp bytes, and no more than the file has, gets n (what
 * the file had; past comp the decoder reads zeros, a byte the file does not have but comp
 * claims fails the stream only when the decoder really needs it), callocs the one BlState
 * and calls bl_unpack, which fills at most 64 KB per call; the glue writes that to o and
 * calls again. Nothing ever allocates orig bytes: orig comes from the archive and can be
 * a lie of up to 256 MB, and the 8 KB ring, the bit reader, the block and the tables live
 * in the state across the calls, so a copy may reach back over a piece border and may
 * overlap itself.
 *
 * blood_last_trap_code() is read under the lock after every call: a trap fails the stream
 * (-1), as a C error does. The lock (blood/ocb_lock.c) guards every Blood call and is
 * never held while a malloc, free, file call or callback runs. A call that makes no
 * progress (PIECE with 0 bytes written) also fails: the glue never loops for ever. */
#include <stdio.h>
#include <stdlib.h>
#include "ocb.h"
#include "ocb_lock.h"

#define BL_DONE  0
#define BL_PIECE 1
#define LH5_OUT  65536                    /* the C's out buffer, filled per piece */

static const unsigned char lh5_empty[1] = { 0 };   /* a non-null empty input for comp 0 */

int oc_lh5_unpack(FILE *f, unsigned long comp, unsigned long orig, FILE *o, unsigned *crc)
{
    int r = -1;
    unsigned char *in = NULL, *out = NULL;
    bl_BlState *st = NULL;
    size_t have = 0;
    *crc = 0;
    /* comp comes from the archive and can be a lie of up to 256 MB, and AROS has no overcommit:
     * never allocate more than the file still has */
    long at = ftell(f), end;
    if (at < 0 || fseek(f, 0, SEEK_END) || (end = ftell(f)) < at || fseek(f, at, SEEK_SET)) return -1;
    size_t want = (unsigned long)(end - at) < comp ? (size_t)(end - at) : (size_t)comp;
    if (want) {
        in = malloc(want);
        if (!in) return -1;
        have = fread(in, 1, want, f);
    }
    out = malloc(LH5_OUT);
    st = calloc(1, sizeof *st);
    if (!out || !st) goto done;
    ocb_enter();
    int64_t ir = bl_init(st);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap || ir != 0) goto done;
    for (;;) {
        ocb_enter();
        int64_t w = bl_unpack(st, in ? in : lh5_empty, in ? have : 0,
                              (uint64_t)comp, (uint64_t)orig, out, LH5_OUT);
        trap = blood_last_trap_code();
        ocb_leave();
        if (trap) goto done;
        size_t wn = (size_t)st->written;
        if (wn && fwrite(out, 1, wn, o) != wn) goto done;
        if (w == BL_DONE) { *crc = (unsigned)st->crc; r = 0; break; }
        if (w != BL_PIECE || !wn) goto done;   /* an error, or no progress: stop, never loop */
    }
done:
    free(in); free(out); free(st);
    return r;
}
