# s18: AROS calls straight from Blood

Can Blood use AROS without C of our own? Yes, for what `main.blood` tries: files (`dos.library`), a
window with text, keys and a close gadget (`intuition.library`, `graphics.library`), and a Blood
function that AROS calls back (`RawDoFmt` in `exec.library`).

An `extern service` names a function in AROS's own link libraries (`libdos.a` and so on), and
`package.blood` lists those names and libraries. Structures that AROS owns are copied out with
`CopyMem`, so nothing reads through a raw pointer.

`build.sh TARGET` builds and lints. Run it on AROS from a Shell with `Stack 1048576`: it prints four
lines, and the window one needs its close gadget clicked within about 30 seconds.
Result: `raw/port/2027-01-01-blood-calls-aros.md`.
