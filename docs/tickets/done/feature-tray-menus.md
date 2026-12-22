# Tray menus and notification images

Created: 2026-11-28
Ideas: 78, 79
Blocked-by: -
Owner: -
Summary: Right click on a tray icon shows its com.canonical.dbusmenu menu (now only SecondaryActivate); notifications show image-data pixels.

From TODO.md (desktop functions batch). In panorama-bus.

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 done: panorama-bus reads an item's Menu path; a right click in the tray tile asks for its com.canonical.dbusmenu layout (AboutToShow, GetLayout, nested entries flattened up to 3 deep, mnemonics stripped, separators, toggles, disabled) and the compositor draws it with the menu widgets; a click sends Event clicked; Escape or a click elsewhere closes. No menu: SecondaryActivate as before. Notifications: image-data (iiibiiay) goes into the icon cache (spec order image-data > image-path > app icon), shown by the built-in tile. tests/tray.sh with a Gio test tray app. Left: the notifications app (98) draws no icons at all until the app canvas can draw images (feature-theme-artwork).
