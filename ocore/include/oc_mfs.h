/* oc_mfs.h - the file calls a machine worker serves (wire protocol 3, type "fs").
 *
 * Mirrors packages/core/src/machine/wire.ts (FileCall, the fs replies) and the semantics of
 * packages/core/src/environment/local.ts @ 2.4.3: stat does not follow a final symlink, read and
 * list do; write makes missing parent folders; remove is recursive and quiet when nothing is there;
 * mkdir makes parents; move into a folder keeps the name; append creates the file.
 *
 * The home sends POSIX paths. With `aros` set they map to AROS paths: "/VOL/a/b" -> "VOL:a/b",
 * "/VOL" -> "VOL:", "." and ".." resolved first. "~" starts at `home` (a POSIX path). */
#ifndef OC_MFS_H
#define OC_MFS_H
#include <jansson.h>
#include <stddef.h>

typedef struct {
    int         aros;       /* map POSIX paths to AROS volumes */
    const char *home;       /* POSIX path "~" stands for */
    size_t      read_max;   /* whole-file read limit; 0 = 64 MiB */
} oc_mfs_cfg;

/* POSIX path from the home -> native path. 0 on success, -1 when it cannot be mapped. */
int oc_mfs_native(const oc_mfs_cfg *c, const char *posix, char *out, size_t n);
/* Native AROS path ("RAM:oc", "Work:x/y") -> POSIX ("/RAM/oc"); a POSIX path is copied. */
int oc_mfs_posix(const char *native, char *out, size_t n);

/* Creates the empty file a process's output goes to (start's outputFile), parent folders included, and gives
 * its native path. An existing file is refused. 0 on success, -1 with `err` set. */
int oc_mfs_create(const oc_mfs_cfg *c, const char *posix, char *native, size_t n, char *err, size_t errn);

/* One file call (a decoded ToWorker message with type "fs") -> its reply, a new object. */
json_t *oc_mfs_call(const oc_mfs_cfg *c, const json_t *call);

/* base64 (standard alphabet, padded) on OpenSSL; return length or -1. Caller frees *out. */
long oc_b64_encode(const unsigned char *in, size_t n, char **out);
long oc_b64_decode(const char *in, unsigned char **out);
#endif
