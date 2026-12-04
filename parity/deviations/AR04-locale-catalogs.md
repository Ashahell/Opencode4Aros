# AR04: locale catalogs for the AROS UI; core notices stay English

TypeScript: `packages/locale/src/index.ts` lists the app's languages (English, German and 16 more, no Dutch); the
user picks one in the app, and every string, server errors included, goes through the app's own dictionaries.

AROS: the window strings live in `app/aros/catalogs/OpenCode.cd` and load through `locale.library` from
`PROGDIR:Catalogs/<language>/OpenCode.catalog`, following the system's Locale prefs (or `LANG=`). Dutch and German
catalogs ship. Notices made by the shared C core (`app/oc_app.c`, also used by the host tests) stay English.

Reason: `locale.library` catalogs are how AROS programs are translated, and Locale prefs is where AROS users choose a
language. The core is shared with non-AROS builds and has no catalog access.
