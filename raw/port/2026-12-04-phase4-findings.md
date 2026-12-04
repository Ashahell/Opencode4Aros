# Phase 4 findings: Zune, application.library, locale.library and upstream behaviour

> Source: project work log (this repository) and upstream sources in `upstream/packages`
> Collected: 2026-12-04
> Published: 2026-12-04

## AROS and Zune

- `MUIM_List_Clear` on a list with a `MUIA_List_Active` notification sends that notification with no row active. A refresh that clears and refills a list must not treat it as a user choice; on the Dell it deselected the open session. The fix acts only on a real row that differs from the current selection.
- Group `MUIM_Group_InitChange` / `MUIM_Group_ExitChange` triggers RecalcDisplay, which calls WindowResize with Zune's own window width. Relayouts of a button row raced with a `ChangeWindowBox` that had just maximized the window and shrank it again. Opening the window full size through Zune (no `MUIA_Window_ID`) avoids the race.
- `MUIM_DrawBackground` with `MUII_ReadListBack` makes a custom Area class paint the list background the user chose in Zune prefs.
- A window with `MUIA_Window_AppWindow` delivers a dropped file to `MUIA_AppMessage` notifications on the object under the drop; the hook's `params[0]` is the `struct AppMessage *`.
- `application.library`: `RegisterApplicationA`, then `NotifyA` with `APPNOTIFY_Title` (max 64 chars), `APPNOTIFY_Text` (max 160), `APPNOTIFY_PubScreenName` "FRONT", `APPNOTIFY_BackMsg` and `APPNOTIFY_CloseOnDC`. A double-click on the pop-up arrives on `APPATTR_Port` as `APPLIBMT_CustomMsg`, whose `customMsg` is the BackMsg.
- The QEMU image has no `application.library`; the Dell has `LIBS:application.library` (90656 bytes). A program must open it optionally and fall back.
- `locale.library` catalogs are IFF `FORM CTLG` with `FVER`, `LANG` and `STRS` chunks; each `STRS` entry is the id, the length (string plus NUL), then the string padded to 4 bytes. Strings are ISO-8859-1. A program finds its catalog in `PROGDIR:Catalogs/<language>/<name>.catalog`.

## Upstream (TypeScript app and cli-rs)

- `packages/app/src/composer/attachments/attachments.ts`: media the model reads natively goes inline up to `MAX_INLINE_BYTES` (`20 * 1024 * 1024`); everything else reaches the model as a path, a local one when the server is local, else uploaded by `destination.upload`.
- `packages/app/src/composer/attachments/destination.ts`: the upload writes the file with `api.experimental.file.write` to `${info.paths.tmp}/uploads/${uuid()}/${file.name}` and uses the returned path.
- `packages/app/src/runtime/platform/web.ts` (`notify`): a browser Notification is shown only when the page is not visible or not focused; clicking it focuses the window and runs the click handler.
- `packages/locale/src/index.ts` `LOCALES`: en, zh, zht, ko, de, es, fr, it, da, ja, pl, ru, uk, ar, no, br, th, tr (no Dutch).
- `packages/cli-rs/AGENTS.md`: "Record each deviation from the TypeScript client in `parity/deviations/`. A difference without a file is a failure." Notes have a title line, then TypeScript, Rust and Reason paragraphs; upstream had 137 notes.
- The port keeps its own notes in `parity/deviations/` with an `AR` prefix (AR01 to AR07) and an "AROS:" paragraph in place of "Rust:".

## Session-list API facts

- `GET /api/session?limit=200` once returned a bare array of 100 sessions.
- A session's messages (`GET /api/session/{id}/message`) are `{data:[...], cursor:{previous,next}}`, newest first, with types `user`, `assistant` and `idle`; an assistant message has `content` parts, `model {id, providerID}`, `finish` and `tokens`.
