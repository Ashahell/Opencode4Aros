/* test_qr.c - app/oc_qr: encode, draw as a PBM with a quiet zone, read back with zbarimg. */
#include "oc_qr.h"
#include "t.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int have_zbar;

/* writes q scaled up 4x with a 4-module border; returns what zbarimg read ("" when nothing) */
static void readback(const oc_qr *q, char *got, size_t n)
{
    const char *path = "build/host/qr_test.pbm";
    FILE *f = fopen(path, "w");
    int s = 4, border = 4, side = (q->size + 2 * border) * s;
    fprintf(f, "P1\n%d %d\n", side, side);
    for (int py = 0; py < side; py++) {
        for (int px = 0; px < side; px++) {
            int x = px / s - border, y = py / s - border;
            int dark = x >= 0 && y >= 0 && x < q->size && y < q->size && q->m[y][x];
            fputs(dark ? "1 " : "0 ", f);
        }
        fputc('\n', f);
    }
    fclose(f);
    got[0] = 0;
    FILE *p = popen("zbarimg --raw -q -Sdisable -Sqrcode.enable build/host/qr_test.pbm 2>/dev/null", "r");
    if (!p) return;
    size_t r = fread(got, 1, n - 1, p);
    got[r] = 0;
    while (r && (got[r - 1] == '\n')) got[--r] = 0;
    pclose(p);
}

int main(void)
{
    have_zbar = system("command -v zbarimg >/dev/null 2>&1") == 0;
    static const char *const texts[] = {
        "A",
        "http://192.168.1.81:4196/auth/connect/Q2xhdWRlIHBhaXJpbmcgY29kZQ",
        "http://10.0.3.2:4096/auth/connect/abcdefghijklmnopqrstuv",
        "https://build.example.test/auth/connect/example-with-a-somewhat-longer-code_0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ",
        NULL };
    oc_qr q;
    for (int i = 0; texts[i]; i++) {
        CHECK(oc_qr_encode(texts[i], strlen(texts[i]), &q) == 0, "encodes %zu bytes", strlen(texts[i]));
        CHECK(q.size == 17 + 4 * q.version, "size matches version %d", q.version);
        if (!have_zbar) continue;
        char got[400];
        readback(&q, got, sizeof got);
        CHECK(!strcmp(got, texts[i]), "zbarimg reads v%d mask %d back: \"%s\"", q.version, q.mask, got);
    }
    /* every version up to 10, at its capacity */
    static const int cap[11] = { 0, 14, 26, 42, 62, 84, 106, 122, 152, 180, 213 };
    char big[214];
    for (int v = 1; v <= 10; v++) {
        for (int k = 0; k < cap[v]; k++) big[k] = (char)('a' + (k * 7 + v) % 26);
        CHECK(oc_qr_encode(big, (size_t)cap[v], &q) == 0 && q.version == v, "%d bytes fit version %d (got %d)", cap[v], v, q.version);
        if (v < 10) CHECK(oc_qr_encode(big, (size_t)cap[v] + 1, &q) == 0 && q.version == v + 1, "one more byte needs version %d", v + 1);
        if (have_zbar) {
            oc_qr_encode(big, (size_t)cap[v], &q);
            big[cap[v]] = 0;
            char got[400];
            readback(&q, got, sizeof got);
            CHECK(!strcmp(got, big), "zbarimg reads version %d back", v);
        }
    }
    CHECK(oc_qr_encode(big, 214, &q) == -1, "214 bytes refused");
    if (!have_zbar) printf("note: zbarimg not found, read-back skipped\n");
    return t_done("qr");
}
