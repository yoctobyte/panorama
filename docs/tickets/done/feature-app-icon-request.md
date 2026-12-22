# Panorama's apps: ask for an icon that is not in the cache

Created: 2026-12-04
Ideas: 98, 105
Blocked-by: -
Owner: -
Summary: An app that draws an icon by name only reads the icon cache; let it ask the compositor to fetch one.

The apps' canvas (src/apps/canvas_app.c) finds icons in the cache the
icons helper fills. The compositor asks for an icon only when it draws it
(a tray entry, a tile). A notification icon the compositor never drew
shows as a letter in the notifications app. A state API request
(`icon <px> <name>`, answered by a `icon` line when it is there) would let
the app ask, then redraw.

## Log
- 2026-12-04 filed (from feature-theme-icon-themes).
- 2026-12-04 done: apps send `icon <px> <key>` on the state connection (once per key); panorama-state forwards it; the compositor fetches it through the icons helper (icon_fetch) and bumps `icons generation=N` when it is there; the apps redraw on that line. Test: tray.sh (notify-send -i foot).
