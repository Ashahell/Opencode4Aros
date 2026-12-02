/* fuzz_decode.c - libFuzzer: any JSON through any operation's response decoder.
 * First two bytes pick the operation from oc_ops; the rest is the body. A value that
 * decodes must encode, and the encoding must decode again. */
#include "oc_api.h"
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 2) return 0;
    const oc_op_info *o = &oc_ops[(data[0] | data[1] << 8) % OC_OPS_COUNT];
    if (!o->decode) return 0;
    json_t *j = json_loadb((const char *)data + 2, size - 2, JSON_DECODE_ANY, NULL);
    if (!j) return 0;
    oc_arena a; oc_arena_init(&a, 0);
    void *out = oc_arena_alloc(&a, o->out_size);
    if (out && o->decode(&a, j, out) == OC_OK) {
        json_t *back = o->encode(out);
        if (back) {
            oc_arena b; oc_arena_init(&b, 0);
            void *out2 = oc_arena_alloc(&b, o->out_size);
            if (out2 && o->decode(&b, back, out2) != OC_OK) __builtin_trap();
            oc_arena_free(&b);
            json_decref(back);
        }
    }
    oc_arena_free(&a);
    json_decref(j);
    return 0;
}
