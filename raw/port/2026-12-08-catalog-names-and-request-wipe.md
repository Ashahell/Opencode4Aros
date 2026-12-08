# Catalog names german/dutch, and request bodies wiped in oc_net

> Source: project work log (this session); AROS source tree build/aros-core (workbench/libs/locale, workbench/system/Wanderer/Catalogs); CoolCat's two points of 2026-12-07
> Collected: 2026-12-08
> Published: 2026-12-08

## Catalog names

- AROS's own catalog sources are named by the on-disk language name (Wanderer: `german.ct`, `dutch.ct`) and keep the native name inside: `## language deutsch`, `## language nederlands`. Language drivers are `german.language`, `dutch.language`; `german.c` has `#define NLANGSTR "deutsch"`.
- locale.library (initlocale.c): "Configuration contains on-disk language names" (`lp_PreferredLanguages`), and `BuildPreferredLanguages` fills `loc_PrefLanguages` with native names. `_OpenFile` (opencataloga.c) tries `<root>/<language>/<name>` with the native name first, then `Preferred2OnDisk` maps it to the on-disk name and tries again. Roots: `PROGDIR:Catalogs`, then `LOCALE:Catalogs`.
- So with Locale prefs set to German, both `Catalogs/deutsch` and `Catalogs/german` are found. With `OC_Language` (the app's `LANG`), the given name is used as it is, and only the on-disk alias of a preferred language is tried.
- Change: `app/aros/catalogs/deutsch.ct` -> `german.ct`, `nederlands.ct` -> `dutch.ct` (git mv), language lines left `deutsch` and `nederlands` as AROS does. The build makes `Catalogs/german` and `Catalogs/dutch`; the Makefile now removes a catalog folder in the build output that has no .ct any more. The user guide says "German and Dutch"; `dist/contrib/OpenCode.readme` "German and Dutch". The Ports copy of the recipe (`dist/ports/network/opencode`) is unchanged: it builds the 1.0.0 tarball, which has the old names, and its pull request is closed.
- The app's unattended summary now reports `lang <catalog language>: <New session label>` whenever a catalog is open, not only with `LANG`.

## Lane test (QEMU, lane engine v2.4.5, 2026-12-08)

- The lane had no `ENV:Sys/locale.prefs`. A German one was written into ENV: only (IFF FORM PREF: PRHD from `LOCALE:Countries/germany.country`, LCLE 860 bytes, region name `germany`, preferred language `german`, region data from the country file's CTRY chunk of 504 bytes). IPrefs applied it: `GetEnv Language` gave `deutsch`.
- New build, `Catalogs/german`, no LANG: `PASS desktop: connected, 18 sessions, ... server 2.4.5 in range, lang deutsch: _Neue Sitzung`.
- Control, the folder renamed back to `deutsch`, no LANG: also `lang deutsch: _Neue Sitzung`. The old names worked from Locale prefs.
- With the prefs file deleted again: `LANG=german` gave `lang deutsch: _Neue Sitzung`; `LANG=dutch` gave `lang nederlands: _Nieuwe sessie`.
- Lane stopped afterwards; all changes were in RAM: and ENV:.

## Request bodies (ocore/src/oc_net.c)

- New helpers: `wipe` (volatile stores), `free_wiped`, `slist_free_wiped`.
- Wiped before free: the `json_dumps` body in `oc_net_transport`; the job's copy of the body (`blen + 1` bytes) when a job finishes and when queued jobs are dropped at stop; the job's header lists (`hdr`, `extra`); the stack buffer that formats an extra header; the stored password when it is replaced (`oc_net_set_auth`) or freed (`oc_net_free`).
- `make test`: rc 0, catalog checks run for german.ct and dutch.ct. `make aros` and `make aros-dell`: no warnings; `ci/aros-gates.sh`: PASS, r12=0, libpthread absent.
