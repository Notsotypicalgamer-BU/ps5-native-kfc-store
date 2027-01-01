# KFC Store on PS5 14.42 — working configuration

This branch carries the backend changes that were verified on-console against
the retail Store on firmware 14.42. It is branched from the v0.2.0 release
(`8a51898`) on purpose: that is the backend the current client pairs with.

## Why v0.2.0 and not `main`

With `main` (`c7e6df8`) the client's preflight passes (projection present,
212 stages) but the stage-3 adapter eval fails with `code=4`, which leaves the
Store rendering the stock catalogue. The v0.2.0 backend produces the 243-stage
projection the client applies cleanly, and installs complete.

Keep `main` pristine for upstream PRs; run this branch in production.

## What this branch changes

`backend/src/store-ems-projection.js`
- `packageIdentityLine()` — one description line per product:
  `45.83 GB • EU • FPKG • v01.018.000 • FW 9.00+ • <content id> • <path>`
  - `FW` is only printed when the PKG declares a minimum firmware; otherwise
    `FW 9.00+ (est)` (or `4.03+ (est)` for PS4) marks an inferred value.
  - `FPKG` replaces the raw `fake` package type.
- `consoleMark()` — prefixes `INSTALLED` or
  `ORPHANED - files remain, not registered` when a registry view is supplied.
- base-package-only tiles, so a large library fits the projection limit.

`backend/src/store-projection.js`
- `storeProjection()` accepts the console registry view and forwards it to
  `projectCatalog()`.

`backend/src/server.js`
- `publicPackage()` keeps a relative `displayPath` (folder/file.pkg) so the
  description can show where a package lives without exposing absolute paths.
- `projectedGames()` prefixes that path with the library root relative to
  `/mnt/user` (e.g. `Repos/PS5/FPKG/...`).
- `consoleRegistryFor()` reads `http://<console>:19183/registry` (client
  endpoint) with a 15 s cache, and `projection()` memoises the built envelope
  for 2.5 s and gzips it when the client accepts it.
- `dbg()` structured log at `data/debug/kfc-backend.log`
  (`console_status`, `projection`, `registry`).
- ETag / `304 Not Modified` on `/api/store/projection`.

`backend/src/catalog-scan.js`
- records `displayPath` on each package.

## Console-side expectations

- Recommended config: `defaultSpeedLimitMbps: 10000` (per-console value, still
  editable in Administration → Consoles). At the shipped 10 Mbps default a LAN
  install runs at ~1.25 MB/s; uncapped the same package measured ~60 MB/s.
- `packageDirectories` with a single root, e.g.
  `{"id":"fpkg","path":"/mnt/user/Repos/PS5/FPKG"}` — the display path is
  prefixed with that root relative to `/mnt/user`.

## Pitfalls confirmed the hard way

- **Do not put package text in the client overlay.** Building the detail text
  in `full-overlay.js` kills startup: the overlay is constructed at Store
  mount and a throw there leaves the live bridge dead while the probe still
  reports healthy preflight, then fails at stage 3 with `code=4`.
- **Do not call `sceAppInstUtil*` without a verified prototype.** The payload
  SDK ships stubs without headers; a wrong signature aborts ShellUI
  ("Something went wrong with the system software"). Layout inspection only.
- **A stalled job blocks publication.** Handled by
  `PR #8` upstream; until that lands, clear `data/state.json` `jobs` if
  `/api/health` reports `games: 0` while the scan is healthy.
