# AR03: notifications through application.library, or the notice line

TypeScript: `packages/app/src/runtime/platform/web.ts` (`notify`) shows a browser `Notification` when the page is not
visible or not focused; clicking it focuses the window and opens the session. The desktop shell uses the system
notifications (`packages/desktop/src/main/notifications/index.ts`).

AROS: alerts (a run finished, a permission or a question waits) go to `application.library` `NotifyA` when the
library is present. A double-click on the pop-up brings the window to front and selects the session. Without the
library (QEMU images ship without it) the alert text goes to the window's notice line. Alerts stay quiet for the
first 5 seconds after connecting, so a reconnect does not replay old states. The title is cut to 64 characters and
the text to 160, the library's limits.

Reason: AROS has no other notification service, and not every install has `application.library`.
