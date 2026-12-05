/* fuzz_update.c - the update feed and version strings, which come from the network: the input
 * is split at the first 0 byte; the first part is parsed as a feed (oc_update_parse, then the
 * signed message and a signature check), the rest gives three version strings separated by 1
 * bytes for oc_version_cmp and oc_update_host_check. */
#include "oc_update.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t PUB[32] = { 1 };

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    const uint8_t *z = memchr(d, 0, n);
    size_t fl = z ? (size_t)(z - d) : n;
    oc_update u; char err[256];
    memset(&u, 0, sizeof u);
    if (oc_update_parse((const char *)d, fl, &u, err, sizeof err) == 0) {
        char msg[4096];
        oc_update_message(&u, msg, sizeof msg);
        oc_update_message(&u, msg, 8);
        oc_update_verify(&u, PUB);
    }
    oc_update_clear(&u);
    if (z) {
        size_t rl = n - fl - 1;
        char *r = malloc(rl + 1);
        memcpy(r, z + 1, rl); r[rl] = 0;
        char *v[3] = { r, "", "" };
        for (int k = 1; k < 3; k++) { char *s = strchr(v[k - 1], 1); if (!s) break; *s = 0; v[k] = s + 1; }
        oc_version_cmp(v[0], v[1]);
        oc_version_cmp(v[1], v[0]);
        oc_update_host_check(v[0], v[1], v[2]);
        oc_update_host_check(NULL, v[1], v[2]);
        free(r);
    }
    return 0;
}
