/* replay.c - runs a fuzz target on every file of the given folders, without libFuzzer: the
 * committed corpus (tests/fuzz/corpus/<target>) as a regression test in `make test`, built with
 * the host compiler and ASan/UBSan. Prints "PASS <name>: N inputs" or stops at the first crash. */
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n);
__attribute__((weak)) int LLVMFuzzerInitialize(int *argc, char ***argv);

static int cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: replay NAME DIR...\n"); return 2; }
    if (LLVMFuzzerInitialize) LLVMFuzzerInitialize(&argc, &argv);
    long count = 0;
    for (int a = 2; a < argc; a++) {
        DIR *dir = opendir(argv[a]);
        if (!dir) { printf("FAIL %s: cannot open %s\n", argv[1], argv[a]); return 1; }
        char **names = NULL; size_t nn = 0, cap = 0;
        struct dirent *e;
        while ((e = readdir(dir))) {
            if (e->d_name[0] == '.') continue;
            if (nn == cap) { cap = cap ? cap * 2 : 256; names = realloc(names, cap * sizeof *names); }
            names[nn++] = strdup(e->d_name);
        }
        closedir(dir);
        qsort(names, nn, sizeof *names, cmp);
        for (size_t i = 0; i < nn; i++) {
            char p[4096]; snprintf(p, sizeof p, "%s/%s", argv[a], names[i]);
            FILE *f = fopen(p, "rb");
            if (!f) { printf("FAIL %s: cannot read %s\n", argv[1], p); return 1; }
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            uint8_t *buf = malloc(n > 0 ? (size_t)n : 1);
            if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) { printf("FAIL %s: short read %s\n", argv[1], p); return 1; }
            fclose(f);
            LLVMFuzzerTestOneInput(buf, (size_t)n);
            free(buf); free(names[i]);
            count++;
        }
        free(names);
    }
    printf("PASS %s: %ld inputs\n", argv[1], count);
    return 0;
}
