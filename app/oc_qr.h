/* oc_qr.h - a small QR Code encoder (ISO/IEC 18004): byte mode, error correction M,
 * versions 1-10 (up to 213 bytes), for pairing links shown to a phone. No UI. */
#ifndef OC_QR_H
#define OC_QR_H

#include <stddef.h>

#define OC_QR_MAX 57                    /* modules per side at version 10 */

typedef struct oc_qr {
    int version, size, mask;
    unsigned char m[OC_QR_MAX][OC_QR_MAX];   /* m[y][x]: 1 dark */
} oc_qr;

/* Encodes len bytes in the smallest version that holds them. 0, or -1 when too long. */
int oc_qr_encode(const void *data, size_t len, oc_qr *q);

#endif
