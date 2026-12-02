/* fuzz_sse.c - oc_sse parser + event queue on arbitrary bytes, fed in chunks whose sizes come
 * from the input's first byte; every parsed JSON event goes through the queue's merging. */
#include "oc_sse.h"
#include <stdint.h>
#include <string.h>

static void on_ev(void *ctx, const char *event, const char *id, const char *data, size_t len)
{
    json_t *j = json_loadb(data, len, 0, NULL);
    if (j) oc_evq_push(ctx, j);
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    if (!n) return 0;
    size_t step = (d[0] % 31) + 1;
    oc_evq q; oc_evq_init(&q, 4);
    oc_sse_parser p; oc_sse_init(&p, on_ev, NULL, &q);
    for (size_t i = 1; i < n; i += step) {
        if (oc_sse_feed(&p, (const char *)d + i, n - i < step ? n - i : step)) { oc_sse_reset(&p); oc_evq_clear(&q); }
        if (oc_evq_flush(&q) < 0) oc_evq_clear(&q);
        oc_batch *b = oc_evq_pop(&q);
        oc_batch_free(b);
    }
    oc_sse_free(&p);
    oc_evq_free(&q);
    return 0;
}
