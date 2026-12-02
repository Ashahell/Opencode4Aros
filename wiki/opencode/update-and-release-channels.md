# OpenCode Update Feeds and Release Channels

> Sources: anomalyco/opencode services/update README @ 2.4.3, 2026-12-02; Layer3 Labs, 2026-10-14
> Raw: [update service README](../../raw/opencode/update-service-readme.md); [secondary coverage](../../raw/opencode/2026-10-14-opencode-2-0-secondary-coverage.md)
> Updated: 2026-12-02

## Overview

Upstream ships through a Cloudflare Worker at `opencode.ai/update/*` with channels (e.g. `beta`; `/api/next` is an alias for `/api/beta`) and timed rollouts. Desktop manifests are Electron-updater YAML carrying version, file URLs, SHA-512 checksums, sizes and release date. There is no AROS artifact; the port must run its own feed but can mirror the format and poll upstream for new versions.

## Endpoints useful to the port

- `https://opencode.ai/update/api/latest` and `.../latest/cli` — detect a new mainline release.
- `/api/<channel>/desktop/<distribution>/<filename>` — manifest shape to copy (`latest-linux.yml` etc.).
- Rollouts are hashed per IP; "All channels default to `0` (immediate)".

## Implications

1. A port CI job polls `latest/cli` (or GitHub tags) and triggers regeneration/build.
2. The AROS desktop polls the port's own feed using the same manifest fields, verifies SHA-512, and swaps the binary on next start.
3. The AROS client must also check the host server version and warn when it is outside the supported window.

## See Also

- [Upstream tracking](../port/upstream-tracking.md)
