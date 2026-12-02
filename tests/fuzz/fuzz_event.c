/* fuzz_event.c - libFuzzer: one SSE `data:` payload through the generated event union:
 * JSON parse, oc_V2Event decode, encode, and decode of the encoding again. */
#include "oc_api.h"
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    json_t *j = json_loadb((const char *)data, size, JSON_DECODE_ANY, NULL);
    if (!j) return 0;
    oc_arena a; oc_arena_init(&a, 0);
    oc_V2Event ev;
    memset(&ev, 0, sizeof ev);
    if (oc_V2Event_decode(&a, j, &ev) == OC_OK) {
        json_t *back = oc_V2Event_encode(&ev);
        if (back) {
            oc_V2Event ev2;
            oc_arena b; oc_arena_init(&b, 0);
            if (oc_V2Event_decode(&b, back, &ev2) != OC_OK) __builtin_trap();   /* encodings must decode */
            oc_arena_free(&b);
            json_decref(back);
        }
    }
    oc_arena_free(&a);
    json_decref(j);
    return 0;
}
