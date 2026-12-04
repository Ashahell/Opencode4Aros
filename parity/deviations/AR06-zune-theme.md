# AR06: Zune prefs instead of OpenCode themes

TypeScript: the app paints with OpenCode's own themes (`packages/theme`), chosen in the app.

AROS: the transcript and the changes viewer draw their backgrounds with `MUIM_DrawBackground` and `MUII_ReadListBack`,
so they follow the user's Zune prefs like every other Zune list. The transcript and code text keep the Vera fonts the
app ships. OpenCode themes are not offered.

Reason: AROS users set the look of every program in Zune prefs. A second theme system inside one program would
clash with the rest of the screen.
