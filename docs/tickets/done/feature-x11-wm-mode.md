# Fallback B: a window-manager mode on a plain X server

Created: 2026-11-28
Ideas: -
Blocked-by: -
Owner: -
Summary: Manage a plain X server's own windows (XComposite, ICCCM/EWMH); needs the layout core split from wlroots.

From TODO.md (bigger, later). window.c is the first step.

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 first version built: panorama-x11 (src/x11wm.c, docs/TECH.md "Fallback B").
  - The layout core needed no split: layout.c was already pure.
  - The auto grid places a plain X server's windows: newest or focused is the big block; a click brings a window to the front.
  - ICCCM/EWMH as ordinary apps need them. Dialogs float.
  - Super keys: terminal, close, next, full screen, end.
  - Windows are sized to their blocks, not scaled; scaled tiles need a compositing manager and input redirection, which is not done.
  - Not done either: bars, the overview and the state API on X.
  - Defaults taken without the owner: a separate binary, no session entry installed.
  - tests/x11wm.sh.
