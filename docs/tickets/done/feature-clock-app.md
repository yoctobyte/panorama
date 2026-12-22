# The clock as an app of its own

Created: 2026-11-28
Ideas: 3, 86, 88, 89
Blocked-by: -
Owner: -
Summary: A separate clock app that is a normal tile, adapts through $PANORAMA_STATE, and replaces the compositor-drawn clock in the free cell.

User 2026-11-28: the built-in panels (help, clock) "should also be allowed to
put in foreground"; "that's also why i said earlier to just keep them as
separate tasks". So: an app, a separate process, not compositor drawing.

- Small (tile/shared): time and date, like the free-cell clock today.
- In front: room for the time things (feature-clock-time-services).
- Learns its place from the state API (`watch self`, TECH.md).
- Panorama starts it by default; what happens to the free-cell clock then
  (gone? only when the app is not running?) is part of this ticket.
- Toolkit: whatever stays small and runs on Wayland and X (the API is not
  Wayland-bound; the app draws with something light).

## Log
- 2026-11-28 filed from the user's messages of 2026-11-28 (help and clock to the front; keep them separate tasks)
- 2026-11-29 done: src/apps/ (clock.c on client.c: shm + freetype, watch self on $PANORAMA_STATE); front = big view, tile = small view. Panorama starts it (setting clock_app); the compositor clock in the free cell is drawn only when the app is not there.
