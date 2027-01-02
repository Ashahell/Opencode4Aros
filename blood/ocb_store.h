/* ocb_store.h - read-only access to a glue_store store's snapshot bytes
 * for the other glue files (glue_view.c, glue_rexx.c). The pointer is
 * borrowed: valid until the next mutation of the store. Callers use it
 * only for a single Blood call that does not mutate the store. */
#ifndef OCB_STORE_H
#define OCB_STORE_H

#include <stddef.h>
#include <stdint.h>
#include "oc_store.h"

int ocb_store_state(oc_store *s, const uint8_t **p, size_t *len);

#endif
