# OpenCode for AROS

OpenCode for AROS brings the OpenCode AI coding agent to AROS. The agent itself (the
OpenCode engine) runs on another computer, the host: a Linux or macOS machine, a box on
your network or a server in the cloud. AROS gets three native programs:

- **OpenCode**, a Zune desktop app: sessions, streaming replies, tool calls, permission
  questions, changes with revert, a file browser and an ARexx port.
- **ocworker**, the machine worker: it lets the agent read and write files on AROS volumes
  and run AmigaShell commands there.
- **OCUpdate**, which keeps the install up to date from signed releases.

All three are written in C for AROS. This guide covers version 1.0.

## Requirements

- AROS for x86-64 with Zune (MUI), TCP/IP (AROSTCP) and a network card AROS supports.
- About 30 MB of free disk space.
- A host that runs `opencode serve` from OpenCode 2.4 to 2.7 (2.4.0 or newer, older than 2.8.0).
  The app tells you when the host is too old or too new.
- An account with a model provider on the host (or one of OpenCode's free models).

There are two builds. Pick the archive that matches your AROS:

| Archive | For |
|---|---|
| `OpenCode-1.0.3-aros-x86_64.lha` | AROS x86-64 ABI v1 systems whose `struct Task` ends with `tc_SpinLock` |
| `OpenCode-1.0.3-aros-x86_64-dell.lha` | AROS x86-64 SMP systems built from AROS sources after commit `21200a1a87`, which removed it |

If OpenCode fails right at start with a "Program failed" requester, you have the other
layout: install the other archive. See [Troubleshooting](#troubleshooting).

## The host

Install OpenCode on the host (see https://opencode.ai) and start its server so that AROS
can reach it over the network:

```
OPENCODE_PASSWORD=choose-one opencode serve --hostname 0.0.0.0 --port 4096
```

- The user name is always `opencode`; the password is the one you set.
- The connection is plain HTTP. Use it on a network you trust only.
- To let the agent work on AROS files with the machine worker, start the server with
  `OPENCODE_FLAGS=machines` as well (see [The machine worker](#the-machine-worker)).
- Under QEMU with user networking, AROS reaches the host as `10.0.2.2`.

## Installing

Unpack the archive anywhere, for example in `RAM:`, with LhA (on Aminet as `util/arc/lha`
if your AROS has none):

```
lha x OpenCode-1.0.3-aros-x86_64.lha RAM:
```

This gives a drawer `RAM:OpenCode`. The drawer itself has no icon yet, so open it from the
Shell or with Show all files in Wanderer. Then either:

- double-click **Install-OpenCode** in that drawer. The AROS Installer asks where to put
  OpenCode (`SYS:Utilities` by default; it makes an `OpenCode` drawer there) and copies the
  programs, the catalogs, the icons and this guide. Files of an older version are replaced
  without asking. This needs Installer 44 or newer; an older Installer stops with a note
  that tells you to copy the drawer by hand; or
- copy the drawer yourself: `Copy RAM:OpenCode SYS:Utilities/OpenCode ALL CLONE`.

Your settings in `ENVARC:OpenCode` are kept when you install over an older version. The
Installer does not set up the machine worker; see [The machine worker](#the-machine-worker).

To remove OpenCode, delete its drawer, and `ENVARC:OpenCode` if you want the settings gone.
If you turned on the worker autostart, turn it off first (see
[The machine worker](#the-machine-worker)).

## First start

Double-click **OpenCode**. The first time, the connect window asks for:

- **Server**: the host's address, for example `http://192.168.1.10:4096`;
- **Password**: the server password;
- **Pair code**: instead of a password, a one-time code: on the host, `opencode pair`
  prints links that end in `/auth/connect/<code>`; OpenCode turns the code into a token
  and keeps that;
- **Remember**: save the server, so the next start connects straight away.

From the Shell:

```
OpenCode [URL] [PASSWORD=pw] [SAVE]
```

`SAVE` stores a working address and password as the default server.

## The main window

- **Sessions** are on the left. Pick one to see its transcript, or start a new one with
  New session (Amiga-N).
- **The transcript** shows your prompts, the model's replies as they stream in, its
  reasoning and each tool call with its result. Long tool output is folded; Full output
  opens it.
- **The permission bar** appears when the agent asks to do something: Once, Always or
  Reject. Questions from the agent get their own form.
- **Ask OpenCode**: type a prompt and press Send. Abort stops a run. A prompt sent while
  the session is busy waits and runs next.
- Below the prompt: **Agent** and **Model** choose what the next run uses (the choice
  stays until you change it), **/** lists the server's commands, **@** finds a file to
  mention, and **History** brings back earlier prompts.
- **Tabs** above the transcript keep up to eight open sessions.
- Drop a file from Workbench on the window to attach it (4 MB at most).
- When a run finishes or the agent waits for you, a pop-up says so where AROS has
  `application.library`; otherwise the status line does.

## Menus

| Menu | Item | Key |
|---|---|---|
| Project | New session | Amiga-N |
| Project | Changes... | Amiga-D |
| Project | Files... | Amiga-F |
| Project | Status... | Amiga-T |
| Project | Check for updates... | |
| Project | Quit | Amiga-Q |
| Edit | Copy transcript | Amiga-Y |
| Edit | Copy last reply | Amiga-L |
| Session | Abort run | Amiga-B |
| Session | Find file (@)... | Amiga-@ |
| Session | Next tab | Amiga-. |
| Session | Previous tab | Amiga-, |
| Session | Close tab | Amiga-W |

## Other windows

- **Changes** shows what the session changed, as a diff for the last turn or the whole
  working copy, unified or side by side. Revert turn puts the files back as they were
  before that turn; Undo revert brings the changes back.
- **Files** browses the project on the host and shows a file's text. Find searches by
  name.
- **Status** has pages for the overview (MCP servers with Connect and Disconnect, changed
  files), providers (and their keys: Set key and Remove key; the key is stored on the
  server), plugins (with updates) and git worktrees (create, open, remove).

## ARexx

OpenCode opens the ARexx port `OPENCODE.1`. Commands:

| Command | Template | Does |
|---|---|---|
| PROMPT | TEXT/F/A | sends a prompt to the open session (a new one if none is open) |
| NEWSESSION | TITLE/F | starts a new session |
| OPEN | SESSION/A | opens a session by its id |
| ABORT | | stops the open session's run (warns when none is open) |
| GETSTATUS | | returns the connection, `running` or `idle`, and the session id |
| LASTREPLY | | returns the open session's last reply, whole |
| COPY | REPLY/S | copies the session's transcript to the clipboard, or its last reply with REPLY |
| QUIT | | ends the app |

LASTREPLY returns the whole reply. One ARexx string holds at most 65535 bytes; a longer
reply makes LASTREPLY fail with 10 and an empty result. COPY REPLY puts the whole reply on
the clipboard whatever its length.

To run ARexx scripts, AROS needs an ARexx interpreter: Regina (`regina.library`) with
`RexxMast`, from the AROS contrib collection. Not every AROS system includes it. If `rx`
says "Could not start RexxMast", it is missing. OpenCode itself works without it.

Example:

```
/* ask.rexx */
OPTIONS RESULTS
CALL ADDLIB('rexxsupport.library', 0, -30, 0)
ADDRESS 'OPENCODE.1'
PROMPT 'Explain what S:Startup-Sequence does'
CALL Delay(100)
GETSTATUS
DO WHILE WORD(RESULT, 2) = 'running'
  CALL Delay(50)
  GETSTATUS
END
LASTREPLY
SAY RESULT
```

## The machine worker

The worker lets the agent use an AROS machine: it reads and writes files in one folder (its
home) and runs AmigaShell commands there. It connects out to the host, so nothing on the
network can connect in to AROS.

1. Start the host's server with `OPENCODE_FLAGS=machines`.
2. On the host, add the machine: `opencode machine add amiga`. It prints a one-time join
   string that starts with `ocjoin_`.
3. On AROS, pair the worker once:

```
CD SYS:Utilities/OpenCode
ocworker http://192.168.1.10:4096 ocjoin_... HOME=Work:Projects
```

The worker keeps its identity in `ENVARC:OpenCode/machine.key` (with `.home` and `.url`).
Later starts need no join string: `ocworker - - HOME=Work:Projects`.

To start the worker at every boot (once it is paired):

```
Execute SYS:Utilities/OpenCode/ocworker-autostart HOME=Work:Projects
```

It writes `S:OpenCode-Startup` and `S:OpenCode-Run` and adds three lines to
`S:User-Startup`. The worker waits for TCP/IP, logs to `T:ocworker.log` and reconnects when
the link drops. Turn it off with `REMOVE`:

```
Execute SYS:Utilities/OpenCode/ocworker-autostart HOME=x REMOVE
```

If OpenCode is not in `SYS:Utilities/OpenCode`, add `PROG=` with its drawer.

Commands run through the AmigaShell; their output and error output come back together, and
Ctrl-C stops a command. A paired machine shows in the agent's machine list on the host.

## Updates

OpenCode checks for a new version at start and once a day, and asks before it downloads
anything. An update is checked (SHA-512 and an Ed25519 signature) and put in place the next
time OpenCode starts; the files it replaced go to the `Previous` drawer. An update that
needs a newer host is not offered.

The same from the Shell:

```
OCUpdate STATUS
OCUpdate CHECK
OCUpdate FETCH
OCUpdate APPLY
OCUpdate ROLLBACK
```

Settings live in `ENVARC:OpenCode/update`, one `key=value` per line:

| Key | Meaning | Default |
|---|---|---|
| channel | `stable`, `beta` or `dev` | stable |
| check | `0` turns the checks off | 1 |
| feed | where the release feeds are | the project's GitHub releases |
| ca | certificate file for HTTPS | `cacert.pem` in the OpenCode drawer |

Version 1.0.0 and older cannot update themselves to 1.0.1 or newer ("feed: bad signature"):
the signing key changed. Install the newest version by hand once, as in [Installing](#installing).

OpenCode built by the AROS build (from AROS Ports) does not check for updates: AROS updates it.

## Settings

| File | Holds |
|---|---|
| `ENVARC:OpenCode/client.json` | saved servers (address, user, password or token), last model and agent, open tabs |
| `ENVARC:OpenCode/update` | update settings |
| `ENVARC:OpenCode/machine.key` | the worker's identity (`.home` and `.url` next to it) |

`client.json` holds the server password as plain text: keep the file to yourself.

OpenCode uses the language set in Locale prefs. It comes with English, German and
Dutch. Messages from the host stay English. Fonts and colours come from Zune
prefs.

## Troubleshooting

- **"Program failed" right at start**: the archive is for the other AROS task layout.
  Install the other one (see [Requirements](#requirements)).
- **No TCP/IP stack**: OpenCode, ocworker and OCUpdate start without one and say so. Start
  AROSTCP (Prefs/Network) and try again.
- **Cannot connect**: the connect window says what went wrong: the address, the password, or no
  server there. If no server answers, check that the host's server listens on an address
  AROS can reach (`--hostname 0.0.0.0`) and that the port is open in the host's firewall.
- **The host is too old or too new**: this release works with OpenCode servers from 2.4.0 to before 2.8.0.
- **A crash**: OpenCode, ocworker and OCUpdate write a report to `T:<program>.crash` and
  to the serial log before AROS shows its requester. Please attach it to a bug report.
- **Many open connections**: AROSTCP refuses connections past about 54 sockets; OpenCode
  keeps at most six per task.

Bugs and questions: https://github.com/Ashahell/Opencode4Aros/issues

## Differences from OpenCode

OpenCode for AROS follows the upstream desktop app with these differences:

- At most eight session tabs.
- Dropped files travel inside the prompt (4 MB at most), not as uploads.
- Alerts use `application.library` pop-ups, or the status line where it is missing.
- The AROS windows are translated with locale catalogs; messages from the host stay
  English.
- Provider keys are shown by their label only.
- Zune prefs decide fonts and colours, not OpenCode themes.
- The worker runs AmigaShell commands, merges output and error output, and stops a
  command with Ctrl-C; it does not link to other machines.

## Licence and credits

OpenCode for AROS is MIT-licensed, like OpenCode. OpenCode is made by the OpenCode team
(https://github.com/anomalyco/opencode). OpenCode for AROS uses curl, OpenSSL and Jansson
built for AROS. The source and the release archives are at
https://github.com/Ashahell/Opencode4Aros.
