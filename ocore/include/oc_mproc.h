/* oc_mproc.h - processes a machine worker runs for the home (wire protocol 3: start, stdin, attach,
 * kill, release; replies started, failed, output, stdin, exit). See packages/core/src/machine/wire.ts.
 *
 * Output is the process's stdout and stderr merged in arrival order; offsets count bytes in that merged
 * stream, and every byte is kept until release so an attach can replay from any offset.
 * With an output file (start's outputFile, capability "output-file") the merged output goes to that new
 * file instead: nothing is kept or sent, and the exit reports its bytes and lines.
 * Host backend: fork/exec with pipes. AROS backend: a runner process calls SystemTags() synchronously
 * with output to a file in T: (stdout and stderr together, reported as "stdout") and stdin from PIPE:
 * or NIL:; a kill sends Ctrl-C and Ctrl-D to the shell process that owns that output. */
#ifndef OC_MPROC_H
#define OC_MPROC_H
#include "oc_mfs.h"
#include <jansson.h>
#include <stddef.h>

typedef struct oc_mproc oc_mproc;

/* `shell`: the name the worker's hello gives (AROS: argv [shell, "-c", line] runs `line` as a Shell
 * command line; other argv are quoted and joined). `outfile`: a POSIX path, or NULL. Returns NULL with `err` set when it cannot start. */
oc_mproc *oc_mproc_start(const oc_mfs_cfg *c, const char *shell, const json_t *argv, const char *cwd,
                         const json_t *env, int want_stdin, const char *outfile, char *err, size_t errn);

/* Reads new output and checks for the exit; 1 when something changed. */
int  oc_mproc_poll(oc_mproc *p);
long oc_mproc_pid(const oc_mproc *p);
int  oc_mproc_running(const oc_mproc *p);     /* not yet exited, or output still unread */
/* after it exited: the code, or -1 with the signal name set */
int  oc_mproc_code(const oc_mproc *p, const char **signal);
size_t oc_mproc_bytes(const oc_mproc *p);   /* output bytes so far */
/* Output file only: newlines written, or -1 without one; why the file is incomplete, or NULL. */
long oc_mproc_lines(const oc_mproc *p);
const char *oc_mproc_outerror(const oc_mproc *p);
/* The output from byte `from`: up to `max` bytes of one stream, as a pointer into the kept output. */
size_t oc_mproc_output(const oc_mproc *p, size_t from, size_t max, const char **stream, const unsigned char **data);

int  oc_mproc_stdin(oc_mproc *p, const unsigned char *data, size_t n);   /* 0 ok */
int  oc_mproc_stdin_close(oc_mproc *p);
int  oc_mproc_kill(oc_mproc *p, const char *signal);                     /* SIGTERM, SIGKILL, SIGINT */
/* Stops it if still running (waits briefly on AROS, where code must not be unloaded under a runner). */
void oc_mproc_free(oc_mproc *p);

/* AROS: the Shell command line for argv (exposed for tests). */
int oc_mproc_cmdline(const char *shell, const json_t *argv, char *out, size_t n);
#endif
