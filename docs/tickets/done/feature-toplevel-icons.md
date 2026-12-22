# Toplevel icons

Created: 2026-11-28
Ideas: 72
Blocked-by: -
Owner: -
Summary: Use the xdg-toplevel-icon protocol for app icons in the bars, before desktop-file lookups.

From TODO.md (smaller gaps).

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 done: xdg-toplevel-icon-v1 (protocols.c), preferred sizes 48/96/192; the bars use the app's own pixels (shm buffer -> texture, nearest size at or above), else its icon name through the icons helper, else the desktop-file lookup as before. Textures dropped on a GPU reset. Built and the bars test passes; not yet seen with an app that sets an icon (no such client on plexus's test path).
