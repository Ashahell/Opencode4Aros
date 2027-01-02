/* glue_ws.c - the oc_ws_url interface of ocore/include/oc_ws.h, unchanged,
 * on top of the Blood library (blood/bw.blood): build a ws:// or wss:// URL
 * from an http(s) base, a path, and query pairs. The socket code stays in
 * C (ocore/src/oc_ws.c, only the URL builder is left out under OC_BLOOD).
 *
 * The glue owns every buffer: it packs the C's flat NULL-terminated pairs
 * into the u32-LE length-prefixed buffer bw_url expects, sizes the result
 * with a first call, then calls again into the malloc'd string. The lock
 * (ocb_lock.h) guards every Blood call and is never held while a malloc or
 * free runs; blood_last_trap_code() is read under the lock after each call
 * and a trap fails the URL, as a C error does. */
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include "ocb.h"
#include "ocb_lock.h"

static void put32(unsigned char **p, unsigned long v)
{
    (*p)[0] = (unsigned char)v;
    (*p)[1] = (unsigned char)(v >> 8);
    (*p)[2] = (unsigned char)(v >> 16);
    (*p)[3] = (unsigned char)(v >> 24);
    *p += 4;
}

char *oc_ws_url(const char *base, const char *path, const char *const *query)
{
    if (!base) return NULL;
    /* pack the pairs */
    size_t n = 0, cap = 0;
    unsigned char *q = NULL;
    for (const char *const *k = query; k && k[0]; k += 2) {
        size_t need = 8 + strlen(k[0]) + (k[1] ? strlen(k[1]) : 0);
        if (n + need > cap) {
            size_t nc = (n + need) * 2 + 64;
            unsigned char *np = realloc(q, nc);
            if (!np) { free(q); return NULL; }
            q = np; cap = nc;
        }
        unsigned char *p = q + n;
        put32(&p, strlen(k[0]));
        memcpy(p, k[0], strlen(k[0])); p += strlen(k[0]);
        if (k[1]) { put32(&p, strlen(k[1])); memcpy(p, k[1], strlen(k[1])); p += strlen(k[1]); }
        else put32(&p, 4294967295UL);
        n = (size_t)(p - q);
    }
    const unsigned char empty[1] = { 0 };
    int64_t r;
    ocb_enter();
    r = bw_url((const uint8_t *)base, strlen(base),
               (const uint8_t *)(path ? path : ""), path ? strlen(path) : 0,
               q ? q : empty, n, (uint8_t *)empty, 0);
    int trap = blood_last_trap_code();
    ocb_leave();
    if (trap != 0 || r < 0) { free(q); return NULL; }
    char *out = malloc((size_t)r + 1);
    if (!out) { free(q); return NULL; }
    ocb_enter();
    int64_t r2 = bw_url((const uint8_t *)base, strlen(base),
                        (const uint8_t *)(path ? path : ""), path ? strlen(path) : 0,
                        q ? q : empty, n, (uint8_t *)out, (size_t)r);
    trap = blood_last_trap_code();
    ocb_leave();
    free(q);
    if (trap != 0 || r2 != r) { free(out); return NULL; }
    out[r] = 0;
    return out;
}

/* ---- pump and send decisions (blood/bw.blood) ----
 * bw_grow_cap / bw_frame_step / bw_send_step under the lock, as above.
 * bw_frame_step packs action | kind << 8 | have << 16. A trap fails the
 * step, as a C error does. */
size_t oc_ws_grow_cap(size_t cap, size_t max)
{
    int64_t r;
    ocb_enter();
    r = bw_grow_cap((int64_t)cap, (int64_t)max);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 0 : (size_t)r;
}

int64_t oc_ws_frame_step(int flags, int64_t bytesleft, int64_t kind, int64_t have, int64_t got, int64_t max)
{
    int64_t r;
    ocb_enter();
    r = bw_frame_step(flags, bytesleft, kind, have, got, max);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? -1 : r;
}

int oc_ws_send_step(CURLcode rc, int64_t off, int64_t n, int64_t now, int64_t end)
{
    int64_t r;
    ocb_enter();
    r = bw_send_step((int64_t)rc, off, n, now, end);
    int trap = blood_last_trap_code();
    ocb_leave();
    return trap != 0 ? 4 : (int)r;
}
