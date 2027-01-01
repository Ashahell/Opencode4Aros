/* lh5test.c - compare the C -lh5- decoder with the Blood one, on the same inputs.
 *
 * The C decoder is ocore/src/oc_update.c included below, without OC_BLOOD (its lh5_unpack
 * and crc16 are static, in this translation unit). The Blood decoder is blood/glue_lh5.c
 * (oc_lh5_unpack) on blood/bl.blood, linked in. Every input goes through both decoders:
 * the same return value, and on success the same decoded bytes and the same CRC-16. If
 * they ever differ, the C one is right.
 *
 * Inputs (fixed seed): valid streams from tools/lha/lh5enc.c over text, runs of one byte,
 * random bytes and data longer than 200 KB; the same streams with random bytes changed,
 * cut short (the file shorter than comp, so the decoder needs bytes the file does not
 * have), a wrong comp and a wrong orig; and plain random bytes. At least 50000 of them,
 * mostly small. PASS needs 0 differences, at least 5000 valid, 5000 refused, and at least
 * 5000 of every kind. It also times both decoders on a valid stream of at least 4 MB of
 * decoded data.
 *
 * usage: lh5test ENC [TMPDIR]     ENC: the lh5enc binary (make BLOOD=1 blood-lh5test passes
 *                                 build/host-blood/lh5enc); TMPDIR: base for the temp files
 *                                 (default /tmp) */
#include "../ocore/src/oc_update.c"   /* the C decoder: lh5_unpack, crc16; no OC_BLOOD here */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int oc_lh5_unpack(FILE *f, unsigned long comp, unsigned long orig, FILE *o, unsigned *crc);

#define N_VALID  6000                 /* encoder-made valid streams */
#define N_OTHER  8800                 /* each of changed, cut, wrongcomp, wrongorig, random */
#define SEED     0x5EED1105ULL
#define TIME_MIN (4UL * 1024 * 1024)  /* the timing stream decodes at least this much */
#define MAX_REPORT 5

static uint64_t rng;
static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
static uint64_t rnd_below(uint64_t n) { return n ? rnd() % n : 0; }
static uint64_t rnd_range(uint64_t lo, uint64_t hi) { return lo + rnd_below(hi - lo + 1); }

/* ---------------------------------------------------------------- counters */

static const char *const kinds[] = { "valid", "changed", "cut", "wrongcomp", "wrongorig", "random" };
#define NKIND 6
static long k_total[NKIND], k_valid[NKIND], k_diff[NKIND];
static long n_valid, n_refused, n_diff, n_total, n_reported;
static char g_enc[600], base_dir[512], f_in[600], f_comp[600], f_cin[600], f_outc[600], f_outb[600];

static void count_diff(int kind_i, unsigned long comp, unsigned long orig, size_t file_len,
                       int rc, int rb, unsigned crc_c, unsigned crc_b, const char *what)
{
    k_diff[kind_i]++;
    n_diff++;
    if (n_reported < MAX_REPORT) {
        n_reported++;
        printf("lh5test: DIFF %s comp=%lu orig=%lu file=%zu: C %d crc %u, Blood %d crc %u: %s\n",
               kinds[kind_i], comp, orig, file_len, rc, crc_c, rb, crc_b, what);
    }
}

/* One input through both decoders: the stream bytes in s[0..file_len) (the file), the comp
 * and orig the decoders are told. They must agree on the return value and, on success, on
 * the decoded bytes and the CRC. Returns 0 when they agreed. */
static int one_compare(const unsigned char *s, size_t file_len, unsigned long comp, unsigned long orig,
                       int kind_i)
{
    FILE *f = fopen(f_cin, "wb");
    if (!f || (file_len && fwrite(s, 1, file_len, f) != file_len)) { perror("lh5test: write"); exit(1); }
    fclose(f);
    unsigned crc_c = 0xdeadbeef, crc_b = 0xdeadbeef;
    f = fopen(f_cin, "rb");
    if (!f) { perror("lh5test: open cin"); exit(1); }
    FILE *oc = fopen(f_outc, "wb");
    if (!oc) { perror("lh5test: open outc"); exit(1); }
    int rc = lh5_unpack(f, comp, orig, oc, &crc_c);
    fclose(oc);
    rewind(f);                                   /* the C decoder leaves f anywhere; both start at 0 */
    FILE *ob = fopen(f_outb, "wb");
    if (!ob) { perror("lh5test: open outb"); exit(1); }
    int rb = oc_lh5_unpack(f, comp, orig, ob, &crc_b);
    fclose(ob);
    fclose(f);
    k_total[kind_i]++;
    n_total++;
    if (rc != rb) { count_diff(kind_i, comp, orig, file_len, rc, rb, crc_c, crc_b, "return value"); return -1; }
    if (rc != 0) { if (rc == -1) n_refused++; return 0; }
    n_valid++;
    k_valid[kind_i]++;
    /* success: the same bytes and the same CRC */
    struct stat stc, stb;
    if (stat(f_outc, &stc) || stat(f_outb, &stb)) { perror("lh5test: stat"); exit(1); }
    if (stc.st_size != stb.st_size) { count_diff(kind_i, comp, orig, file_len, rc, rb, crc_c, crc_b, "output size"); return -1; }
    if (crc_c != crc_b) { count_diff(kind_i, comp, orig, file_len, rc, rb, crc_c, crc_b, "CRC"); return -1; }
    if (stc.st_size) {
        size_t cap = (size_t)stc.st_size;
        unsigned char *a = malloc(cap), *b = malloc(cap);
        if (!a || !b) { perror("lh5test: malloc"); exit(1); }
        int same = 1;
        f = fopen(f_outc, "rb");
        if (!f || fread(a, 1, cap, f) != cap) same = 0;
        if (f) fclose(f);
        if (same) {
            f = fopen(f_outb, "rb");
            if (!f || fread(b, 1, cap, f) != cap) same = 0;
            if (f) fclose(f);
        }
        if (!same) { perror("lh5test: read output"); free(a); free(b); exit(1); }
        if (memcmp(a, b, cap)) { free(a); free(b); count_diff(kind_i, comp, orig, file_len, rc, rb, crc_c, crc_b, "bytes"); return -1; }
        free(a);
        free(b);
    }
    return 0;
}

/* ---------------------------------------------------------------- the encoder */

static long file_size(const char *p)
{
    struct stat st;
    return stat(p, &st) ? -1 : (long)st.st_size;
}

/* ENC < f_in > f_comp; returns the compressed size, or -1 */
static long encode(void)
{
    char cmd[2600];
    snprintf(cmd, sizeof cmd, "'%s' < '%s' > '%s'", g_enc, f_in, f_comp);
    if (system(cmd)) return -1;
    return file_size(f_comp);
}

/* ---------------------------------------------------------------- data generation */

static const char *const words[] = { "aros ", "open ", "code ", "update ", "feed ", "signed ", "the ", "a ",
                                     "of ", "\n", "library ", "task ", "port ", "window ", "zune ", "curl " };

/* kind: 0 text, 1 a run of one byte, 2 random bytes */
static unsigned char *gen_data(size_t n, int kind)
{
    unsigned char *o = malloc(n ? n : 1);
    if (!o) { perror("lh5test: malloc"); exit(1); }
    size_t k = 0;
    if (kind == 1) {
        memset(o, (int)(1 + rnd_below(255)), n);
    } else if (kind == 2) {
        while (k < n) o[k++] = (unsigned char)rnd();
    } else {
        while (k < n) {
            const char *w = words[rnd_below(sizeof words / sizeof *words)];
            size_t l = strlen(w);
            if (k + l > n) l = n - k;
            memcpy(o + k, w, l);
            k += l;
        }
    }
    return o;
}

/* one valid stream: data of n bytes of the kind -> the encoder's output in *buf (malloc'd),
 * its size in *n_out; *orig is n. Returns 0, or -1 when the encoder fails. */
static int make_valid(size_t n, int kind, unsigned char **buf, size_t *n_out)
{
    unsigned char *data = gen_data(n, kind);
    FILE *f = fopen(f_in, "wb");
    if (!f || fwrite(data, 1, n, f) != n) { perror("lh5test: write in"); exit(1); }
    fclose(f);
    free(data);
    long c = encode();
    if (c < 0) return -1;
    *buf = malloc((size_t)c + 1);
    if (!*buf) { perror("lh5test: malloc"); exit(1); }
    f = fopen(f_comp, "rb");
    if (!f || fread(*buf, 1, (size_t)c, f) != (size_t)c) { perror("lh5test: read comp"); exit(1); }
    fclose(f);
    *n_out = (size_t)c;
    return 0;
}

/* ---------------------------------------------------------------- the runs */

typedef struct { unsigned char *s; size_t n; unsigned long orig; } stream_t;

static void run_mutations(const stream_t *pool, long npool)
{
    unsigned char *work = NULL;
    size_t work_cap = 0;
    for (int kind = 1; kind < NKIND; kind++) {
        for (long i = 0; i < N_OTHER; i++) {
            if (kind == NKIND - 1) {
                /* plain random bytes, mostly small */
                size_t n = rnd_below(100) < 80 ? (size_t)rnd_range(1, 64) : (size_t)rnd_range(65, 4096);
                unsigned char *s = gen_data(n, 2);
                one_compare(s, n, (unsigned long)n, (unsigned long)rnd_below(256), kind);
                free(s);
                continue;
            }
            /* a base: nearly always a small stream, now and then one of the big ones */
            const stream_t *b = &pool[rnd_below((uint64_t)npool)];
            if (b->n > 100 * 1024 && rnd_below(200)) b = &pool[rnd_below((uint64_t)npool)];
            size_t sl = b->n;
            if (sl + 64 > work_cap) {
                free(work);
                work = malloc(sl + 64);
                if (!work) { perror("lh5test: malloc"); exit(1); }
                work_cap = sl + 64;
            }
            memcpy(work, b->s, sl);
            unsigned long comp = (unsigned long)sl, orig = b->orig;
            size_t file_len = sl;
            if (kind == 1) {                     /* changed: 1..3 bytes flipped */
                int flips = 1 + (int)rnd_below(3);
                for (int k = 0; k < flips; k++) work[rnd_below((uint64_t)sl)] ^= (unsigned char)(1 + rnd_below(255));
            } else if (kind == 2) {              /* cut short: the file, not comp */
                file_len = sl - (size_t)rnd_range(1, sl < 64 ? sl : 64);
            } else if (kind == 3) {              /* wrong comp, the file unchanged */
                unsigned long d = rnd_range(1, 64);
                comp = (rnd() & 1) ? comp + d : (comp > d ? comp - d : 0);
            } else {                             /* wrong orig */
                unsigned long d = rnd_range(1, 512);
                orig = (rnd() & 1) ? orig + d : (orig > d ? orig - d : 0);
            }
            one_compare(work, file_len, comp, orig, kind);
        }
    }
    free(work);
}

static void run_valid(void)
{
    stream_t *pool = calloc((size_t)N_VALID, sizeof *pool);
    if (!pool) { perror("lh5test: calloc"); exit(1); }
    /* the three "longer than 200 KB" streams first, then the small and medium ones */
    static const size_t big_n[3] = { 250 * 1024, 300 * 1024, 512 * 1024 };
    static const int big_kind[3] = { 0, 1, 2 };
    for (int i = 0; i < 3; i++) {
        if (make_valid(big_n[i], big_kind[i], &pool[i].s, &pool[i].n)) {
            printf("lh5test: the encoder failed on %zu bytes\n", big_n[i]);
            exit(1);
        }
        pool[i].orig = (unsigned long)big_n[i];
        one_compare(pool[i].s, pool[i].n, (unsigned long)pool[i].n, pool[i].orig, 0);
    }
    for (long i = 3; i < N_VALID; i++) {
        size_t n;
        uint64_t r = rnd_below(100);
        if (r < 70) n = rnd_range(1, 300);
        else if (r < 90) n = rnd_range(301, 4096);
        else n = rnd_range(4097, 65536);
        if (make_valid(n, (int)(i % 3), &pool[i].s, &pool[i].n)) {
            printf("lh5test: the encoder failed\n");
            exit(1);
        }
        pool[i].orig = (unsigned long)n;
        one_compare(pool[i].s, pool[i].n, (unsigned long)pool[i].n, pool[i].orig, 0);
    }
    run_mutations(pool, N_VALID);
    for (int i = 0; i < N_VALID; i++) free(pool[i].s);
    free(pool);
}

/* ---------------------------------------------------------------- timing */

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void run_timing(void)
{
    size_t n = TIME_MIN + 64 * 1024;
    unsigned char *buf = NULL;
    size_t cn = 0;
    if (make_valid(n, 0, &buf, &cn)) { printf("lh5test: the encoder failed on the timing stream\n"); exit(1); }
    if (n < TIME_MIN) { printf("lh5test: the timing stream is short\n"); exit(1); }
    one_compare(buf, cn, (unsigned long)cn, (unsigned long)n, 0);   /* equal here too, not timed */
    FILE *f = fopen(f_cin, "wb");
    if (!f || fwrite(buf, 1, cn, f) != cn) { perror("lh5test: write"); exit(1); }
    fclose(f);
    unsigned crc = 0;
    int rc, rb;
    double tc, tb;
    f = fopen(f_cin, "rb");
    FILE *oc = fopen(f_outc, "wb");
    tc = now_ms();
    rc = lh5_unpack(f, (unsigned long)cn, (unsigned long)n, oc, &crc);
    tc = now_ms() - tc;
    fclose(f); fclose(oc);
    f = fopen(f_cin, "rb");
    oc = fopen(f_outc, "wb");
    tb = now_ms();
    rb = oc_lh5_unpack(f, (unsigned long)cn, (unsigned long)n, oc, &crc);
    tb = now_ms() - tb;
    fclose(f); fclose(oc);
    printf("lh5test: timing on %lu decoded bytes: C %.1f ms (rc %d), Blood %.1f ms (rc %d)\n",
           (unsigned long)n, tc, rc, tb, rb);
    free(buf);
}

/* ---------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: lh5test ENC [TMPDIR]\n"); return 2; }
    rng = SEED;
    const char *tmp = argc > 2 ? argv[2] : "/tmp";
    snprintf(base_dir, sizeof base_dir, "%s/lh5test-%d", tmp, (int)getpid());
    if (mkdir(base_dir, 0700)) { perror("lh5test: mkdir"); return 1; }
    snprintf(f_in, sizeof f_in, "%s/in", base_dir);
    snprintf(f_comp, sizeof f_comp, "%s/comp", base_dir);
    snprintf(f_cin, sizeof f_cin, "%s/cin", base_dir);
    snprintf(f_outc, sizeof f_outc, "%s/outc", base_dir);
    snprintf(f_outb, sizeof f_outb, "%s/outb", base_dir);
    snprintf(g_enc, sizeof g_enc, "%s", argv[1]);
    run_valid();
    run_timing();
    printf("lh5test: %ld inputs: valid %ld, refused %ld, differed %ld\n", n_total, n_valid, n_refused, n_diff);
    for (int i = 0; i < NKIND; i++)
        printf("lh5test: kind %s: %ld inputs, %ld valid, %ld differed\n", kinds[i], k_total[i], k_valid[i], k_diff[i]);
    int ok = n_diff == 0 && n_total >= 50000 && n_valid >= 5000 && n_refused >= 5000;
    for (int i = 0; i < NKIND; i++) if (k_total[i] < 5000) ok = 0;
    /* clean up */
    remove(f_in); remove(f_comp); remove(f_cin); remove(f_outc); remove(f_outb);
    rmdir(base_dir);
    printf("lh5test: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
