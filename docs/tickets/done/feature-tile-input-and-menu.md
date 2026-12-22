# Tiles out of focus take no app input; right click = Panorama's menu

Created: 2026-11-29
Ideas: 93
Blocked-by: -
Owner: -
Summary: Only the focused window (and its dialogs) gets pointer, wheel and clicks; a left click on another focuses or swaps it in; a right click opens the window menu: bring to front, duplicate, full screen, close.

User 2026-11-29 (after trying the ford demo): "small grids should not
receive any user input.. instead, we could even use a right-mouse button
for some option menu. close, for example. or duplicate. ... on some grids,
2x2 in particular, 2 or more grid items could be equal sized. in which
case we just move focus ... any non-focused window can have our own
right-mouse-click handler."

## Log
- 2026-11-29 done: src/menu.c (keys: arrows, Enter, Escape; Duplicate runs the app's /proc cmdline again; Close becomes Kill when it does not answer); input.c takes_input(); free layout keeps click-through (left), right click on an unfocused window = menu there too. Test: tests/input.sh in make check.
