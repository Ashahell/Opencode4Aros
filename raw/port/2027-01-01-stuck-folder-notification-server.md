# The app's folder stays "in use": AROS's notification server sits in it

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

After the Blood app ran on the Dell, its empty folder `RAM:bl` could not be deleted, although the Dell by then had a Shell in which the earlier lock leak ([the stuck folder and the AROS Shell](2027-01-01-stuck-folder-aros-shell.md)) did not show in QEMU. This is a second, separate cause. The earlier record stands: the Dell's process list of that morning has no notification server.

## Cause

The app calls `NotifyA()` of application.library when a reply arrives. If the server is not running, `ntf_StartServer()` (`workbench/libs/application/application_notify.c`) starts `SYS:System/Notifications` with `SystemTagList()` and `SYS_Asynch`, and gives no `NP_CurrentDir`. `SystemTagList()` then duplicates the caller's current directory for the new process. The server keeps running after the app ends, so the folder that was the app's current directory stays locked. Upstream master `89c69bf03c` (2027-01-01) still starts it that way.

## Tests in QEMU

Two VMs ran the Blood app and the C app at the same time, each in its own folder.

| | Result |
|---|---|
| The app starts the server | `RAM:a` "object is in use"; a process lister shows `SYS:System/Notifications` with `cur=RAM Disk:a` |
| Then the server is stopped with `Break` | `RAM:a` deletes |
| The server was started from `SYS:` before the apps | both apps' folders delete |

In an earlier run of the same script the C app's folder was the one held, so this is not about Blood: whichever app shows the first pop-up is hit.

Our own task code was ruled out with a probe that starts and ends a task in 8 ways (none, as in `oc_sys.c`, with a delay in the parent or the child, without a home folder, with `malloc`, and through `oc_task_start` itself): 12 runs each started directly and 6 each through `Run` and a script, 0 stuck. `locktest` in 3 folders: 0 stuck.

A false lead: the lock test's folder was also stuck in three runs because it was named `RAM:c`, and the VM's start script keeps the system commands in `RAM:C`. AROS ignores case.

## What it means

- One folder is held, until the server stops or the machine restarts. It matters only to someone who deletes or moves the folder the app was started from.
- No change in our app. The fix belongs in AROS: start the server with a system folder as its current directory. Nothing was prepared or sent.
- On the Dell: the server was in the process list right after the app's run and not before it. Its current directory there was not read, so that it held `RAM:bl` is very likely, not proven.
