/* fuzz_store.c - oc_store on arbitrary event sequences: the input is JSON lines; each line is
 * an event, or {"complete": status, "body": ...} which answers the oldest pending read. Reads
 * and the change log are exercised after every step. */
#include "oc_store.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void nothing(void *ctx, const oc_store_change *c) { (void)ctx; (void)c; }

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    oc_store *s = oc_store_new("/w");
    oc_store_req pending[8]; int np = 0;
    size_t i = 0;
    while (i < n) {
        size_t e = i;
        while (e < n && d[e] != '\n') e++;
        json_t *j = json_loadb((const char *)d + i, e - i, 0, NULL);
        i = e + 1;
        if (!j) continue;
        json_t *c = json_object_get(j, "complete");
        if (c && np) {
            oc_store_complete(s, &pending[0], (long)json_integer_value(c), json_object_get(j, "body"));
            memmove(pending, pending + 1, --np * sizeof *pending);
        } else oc_store_apply(s, j);
        json_decref(j);
        oc_store_req rq;
        while (oc_store_take_request(s, &rq)) {
            char buf[512]; oc_store_req_url(&rq, buf, sizeof buf); oc_store_req_line(&rq, buf, sizeof buf);
            if (np < 8) pending[np++] = rq; else oc_store_complete(s, &rq, 0, NULL);
        }
        const char *id; json_t *v;
        json_object_foreach(oc_store_sessions(s), id, v) {
            json_t *f = oc_store_family(s, id); json_decref(f);
            oc_store_messages(s, id); oc_store_pending(s, id); oc_store_running(s, id);
        }
        oc_store_changes_since(s, 0, nothing, NULL);
    }
    oc_store_free(s);
    return 0;
}
