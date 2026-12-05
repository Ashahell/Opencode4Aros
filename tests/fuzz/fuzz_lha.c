/* fuzz_lha.c - oc_lha_unpack (-lh0-/-lh5- headers, CRCs, the lh5 decoder, name checks) on
 * arbitrary archives. The archive goes to a file under FUZZ_LHA_DIR (default /tmp) and is
 * unpacked into a fresh folder there, which is then removed. Anything written outside that
 * folder is a failure: the harness aborts if the folder's parent gains an entry.
 * `make fuzz` runs it inside bwrap with only a tmpfs writable. */
#define _XOPEN_SOURCE 700
#include "oc_update.h"
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ftw.h>

static char base[512], arch[600], dest[600];

static int rm_one(const char *p, const struct stat *st, int flag, struct FTW *f)
{
    (void)st; (void)flag; (void)f;
    return remove(p);
}

static int entries(const char *dir)
{
    DIR *d = opendir(dir); int n = 0; struct dirent *e;
    if (!d) return -1;
    while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
    if (!base[0]) {
        const char *t = getenv("FUZZ_LHA_DIR");
        snprintf(base, sizeof base, "%s/oc-fuzz-lha-%d", t ? t : "/tmp", (int)getpid());
        mkdir(base, 0700);
        snprintf(arch, sizeof arch, "%s/a.lha", base);
        snprintf(dest, sizeof dest, "%s/out", base);
    }
    FILE *f = fopen(arch, "wb");
    if (!f) abort();
    fwrite(d, 1, n, f); fclose(f);
    char err[512];
    /* the release archives hold one folder, OpenCode */
    oc_lha_unpack(arch, "OpenCode", dest, err, sizeof err);
    nftw(dest, rm_one, 16, FTW_DEPTH | FTW_PHYS);
    remove(arch);
    if (entries(base) != 0) abort();      /* something landed outside dest */
    return 0;
}
