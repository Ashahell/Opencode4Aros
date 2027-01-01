# Blood calls AROS without C of our own

> Source: project work log, 2027-01-01
> Collected: 2027-01-01
> Published: 2027-01-01

Spike s18 (`spikes/s18-blood-aros-calls`), one program of 178 lines of Blood. Built with the 0.0.27 fork for both targets: `aros_lint` 0 ERR, 0 range-limited relocations.

How it works: the SDK's link libraries (`libdos.a`, `libintuition.a`, `libgraphics.a`, `libexec.a`) hold an ordinary C function for each library call, which loads the library base and jumps to it. Blood's `extern service` calls those functions by name.

Run in QEMU, no network, 2 processors, one VM per target. Keys and mouse came from QEMU's monitor.

| Test | `aros-x86_64` | `aros-x86_64-dell` |
|---|---|---|
| `RawDoFmt` calls a Blood function for each of 5 characters | PASS | PASS |
| Write 100000 bytes to a file, read back, compare, delete, check it is gone | PASS | PASS |
| Opening a missing file is refused | PASS | PASS |
| Window: text, typed keys "blood 42" shown, closed by its gadget | PASS, 88 ticks | PASS, 88 ticks |
| Window without input | gives up after 300 ticks, as written | the same |

The structure offsets used (`struct Window`, `struct IntuiMessage`, `struct TagItem`) were measured with the C compiler; both SDKs give the same.

Not tested: Zune, menus, scrolling, resizing, sockets, a callback on another task, Blood's own file functions (they still return "function not implemented"), and the Dell.
