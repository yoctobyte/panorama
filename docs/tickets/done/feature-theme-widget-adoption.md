# Theme the shell and bundled apps

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Move shell surfaces and bundled apps onto shared widget bodies, refine Win95/Ubuntu, and verify default pixels and live reload.

User 2026-11-29: "platonic coding. a theme will assume the feature is there"
and "we branch off in git, branch theming". Work stays on `theming` for review.

Use widget bodies for surfaces; keep existing layout and hit testing. Add the
pixel canvas to clock/help/notifications, and send theme generations on the
state API so existing apps repaint on edits or selection changes.

Retain unsupported requests in the themes. Follow-up tickets cover skins,
frames, fonts, artwork, toolkit appearance and geometry.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-11-29 completed in 2396029 on `theming`. `make test` and `make check` passed. Default desktop/menu/settings/bars/search/tray and full help/notification app screenshots match the pre-branch build; monitor differences are live data. Win95/Ubuntu galleries and actual shell scenes inspected. Remaining composite layout/type metrics are explicitly tracked in feature-theme-component-metrics.
