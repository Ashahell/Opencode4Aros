# AR01: at most eight session tabs

TypeScript: the app keeps an open tab for every session the user opens (`packages/app/src/shell/state/session-tabs.ts`);
the list has no fixed limit.

AROS: `oc_app` keeps at most `OC_APP_TABS_MAX` (8) tabs. Opening a ninth closes the oldest tab that is not selected.
The open tabs are saved per server and come back after a restart.

Reason: each tab is a Zune button in one row, which cannot scroll, and every change to the row relays out the whole
window. A fixed cap keeps the row readable and the relayouts cheap on the target hardware.
