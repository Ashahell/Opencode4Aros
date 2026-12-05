/* oc_aros_crash.c - a crash report on the serial log and in T: (Phase 7). See oc_sys.h.
 *
 * AROS shows "Program failed" on a crash and writes the details to the serial log only when
 * someone presses More... and then Log. Our trap handler (tc_TrapCode) runs first, on the
 * crashed task in supervisor mode: it keeps the CPU context and sends the task on to
 * crash_user() on a lower part of the same stack. crash_user() writes the report (registers and
 * a frame-pointer backtrace, named by debug.library) to the serial log with RawPutChar() and,
 * unless the task holds Forbid() or Disable(), to T:<name>.crash. Then it traps again; the
 * handler puts the saved context back and hands it to the system's handler, so the requester
 * shows the original crash. Only struct Task fields before tc_UserData are used (two struct
 * layouts, see oc_sys.c). */
#ifdef __AROS__
#include "oc_sys.h"
#include <exec/tasks.h>
#include <exec/execbase.h>
#include <aros/x86_64/cpucontext.h>
#include <libraries/debug.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *DebugBase;
#include <proto/debug.h>

static void (*sys_trap)(ULONG, void *);    /* the handler tasks had before us */
static struct Task *main_task;
static char app_name[48] = "OpenCode";
static const char *app_version = "";
static volatile int crashing;              /* 1: in crash_user, 2: handed to the system */
static struct Task *crashed;
static ULONG saved_code;
static struct ExceptionContext saved;
static char report[4096];

static void crash_user(void);

static void crash_trap(ULONG code, void *regs)
{
    struct ExceptionContext *ctx = regs;
    struct Task *me = FindTask(NULL);
    if (crashing) {
        /* our own second trap (or a crash inside crash_user): give the system the first one */
        if (me == crashed && crashing == 1) {
            crashing = 2;
            CopyMem(&saved, ctx, sizeof saved);
            code = saved_code;
        }
        sys_trap(code, ctx);
        return;
    }
    IPTR sp = ((IPTR)ctx->rsp - 16384) & ~(IPTR)15;
    if (!me || sp - 12288 < (IPTR)me->tc_SPLower || sp > (IPTR)me->tc_SPUpper) {   /* no room: stack overflow */
        sys_trap(code, ctx);
        return;
    }
    crashing = 1;
    crashed = me;
    saved_code = code;
    CopyMem(ctx, &saved, sizeof saved);
    ctx->rsp = sp - 8;                     /* as after a call: rsp + 8 is 16-aligned */
    ctx->rip = (IPTR)crash_user;
}

static size_t put(size_t at, const char *fmt, ...)
{
    if (at >= sizeof report - 1) return at;
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(report + at, sizeof report - at, fmt, ap);
    va_end(ap);
    return n < 0 ? at : (at + (size_t)n < sizeof report ? at + (size_t)n : sizeof report - 1);
}

static size_t where(size_t at, IPTR addr)
{
    char *mod = NULL, *seg = NULL, *sym = NULL;
    void *symstart = NULL, *segstart = NULL;
    if (DebugBase && DecodeLocation((APTR)addr, DL_ModuleName, (IPTR)&mod, DL_SegmentName, (IPTR)&seg,
                                    DL_SegmentStart, (IPTR)&segstart, DL_SymbolName, (IPTR)&sym,
                                    DL_SymbolStart, (IPTR)&symstart, TAG_DONE) && mod) {
        if (sym && symstart) return put(at, "  0x%016lx %s %s+0x%lx\n", (unsigned long)addr, mod, sym,
                                        (unsigned long)(addr - (IPTR)symstart));
        return put(at, "  0x%016lx %s %s+0x%lx\n", (unsigned long)addr, mod, seg ? seg : "segment",
                   (unsigned long)(addr - (IPTR)segstart));
    }
    return put(at, "  0x%016lx (not in a loaded module)\n", (unsigned long)addr);
}

static void crash_user(void)
{
    struct Task *me = crashed;
    const struct ExceptionContext *c = &saved;
    if (!DebugBase) DebugBase = OpenLibrary((CONST_STRPTR)"debug.library", 0);
    size_t at = 0;
    at = put(at, "*** %s %s crash report\n", app_name, app_version);
    at = put(at, "task \"%s\", trap 0x%08lx\n", me->tc_Node.ln_Name ? me->tc_Node.ln_Name : "?", (unsigned long)saved_code);
    at = put(at, "rip 0x%016lx rsp 0x%016lx rbp 0x%016lx rflags 0x%lx\n", (unsigned long)c->rip,
             (unsigned long)c->rsp, (unsigned long)c->rbp, (unsigned long)c->rflags);
    at = put(at, "rax 0x%lx rbx 0x%lx rcx 0x%lx rdx 0x%lx rsi 0x%lx rdi 0x%lx\n", (unsigned long)c->rax,
             (unsigned long)c->rbx, (unsigned long)c->rcx, (unsigned long)c->rdx, (unsigned long)c->rsi, (unsigned long)c->rdi);
    at = put(at, "r8 0x%lx r9 0x%lx r10 0x%lx r11 0x%lx r12 0x%lx r13 0x%lx r14 0x%lx r15 0x%lx\n",
             (unsigned long)c->r8, (unsigned long)c->r9, (unsigned long)c->r10, (unsigned long)c->r11,
             (unsigned long)c->r12, (unsigned long)c->r13, (unsigned long)c->r14, (unsigned long)c->r15);
    at = put(at, "where:\n");
    at = where(at, c->rip);
    /* the frame-pointer chain, kept inside the task's stack */
    IPTR lo = (IPTR)me->tc_SPLower, hi = (IPTR)me->tc_SPUpper, fp = c->rbp;
    for (int i = 0; i < 24 && fp >= lo && fp + 16 <= hi && !(fp & 7); i++) {
        IPTR *f = (IPTR *)fp;
        if (!f[1]) break;
        at = where(at, f[1]);
        if (f[0] <= fp) break;
        fp = f[0];
    }
    at = put(at, "*** end of report\n");
    for (size_t i = 0; i < at; i++) RawPutChar(report[i]);
    if (me->tc_TDNestCnt < 0 && me->tc_IDNestCnt < 0) {     /* not in Forbid()/Disable(): DOS is safe */
        char path[96];
        snprintf(path, sizeof path, "T:%s.crash", app_name);
        BPTR fh = Open((CONST_STRPTR)path, MODE_NEWFILE);
        if (fh) { Write(fh, report, (LONG)at); Close(fh); }
    }
    __builtin_trap();                       /* back to crash_trap, which hands over the real crash */
}

void oc_crash_task(void)
{
    if (!sys_trap) return;
    struct Task *me = FindTask(NULL);
    Forbid();
    me->tc_TrapCode = (APTR)crash_trap;
    Permit();
}

/* The main task is the shell's process: it outlives the program, so its handler goes back. */
static void crash_uninstall(void)
{
    if (main_task && sys_trap) {
        Forbid();
        if (main_task->tc_TrapCode == (APTR)crash_trap) main_task->tc_TrapCode = (APTR)sys_trap;
        Permit();
    }
    if (DebugBase) { CloseLibrary(DebugBase); DebugBase = NULL; }
}

void oc_crash_install(const char *name, const char *version)
{
    if (sys_trap) return;
    struct Task *me = FindTask(NULL);
    if (name) snprintf(app_name, sizeof app_name, "%s", name);
    if (version) app_version = version;
    sys_trap = me->tc_TrapCode ? (void (*)(ULONG, void *))me->tc_TrapCode
                               : (void (*)(ULONG, void *))SysBase->TaskTrapCode;
    main_task = me;
    atexit(crash_uninstall);
    oc_crash_task();
}
#endif
