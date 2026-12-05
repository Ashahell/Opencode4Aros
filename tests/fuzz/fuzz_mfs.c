/* fuzz_mfs.c - the worker's path mapping and base64 (oc_mfs.c), which take what the home
 * sends: the input is split at the first 0 byte into a path and base64 text. Paths are mapped
 * with and without AROS volumes, and an AROS result is mapped back. */
#include "oc_mfs.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    char *s = malloc(n + 1);
    memcpy(s, d, n); s[n] = 0;
    char *b64 = s + strlen(s) + (strlen(s) < n);
    char out[1024], back[1024], tiny[8];
    oc_mfs_cfg aros = { .aros = 1, .home = "/Work/home" }, posix = { .aros = 0, .home = "/home/u" };
    if (oc_mfs_native(&aros, s, out, sizeof out) == 0) oc_mfs_posix(out, back, sizeof back);
    oc_mfs_native(&aros, s, tiny, sizeof tiny);
    oc_mfs_native(&posix, s, out, sizeof out);
    oc_mfs_posix(s, out, sizeof out);
    oc_mfs_posix(s, tiny, sizeof tiny);
    unsigned char *raw = NULL;
    long rl = oc_b64_decode(b64, &raw);
    if (rl >= 0) {
        char *enc = NULL;
        if (oc_b64_encode(raw, (size_t)rl, &enc) < 0) abort();
        free(enc);
    }
    free(raw);
    free(s);
    return 0;
}
