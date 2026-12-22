# Drag a quarter tile out of a shared cell

Created: 2026-11-28
Ideas: 68
Blocked-by: -
Owner: -
Summary: MOD+drag of an app that shares a cell.

From TODO.md (smaller gaps).

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 done: MOD+drag of a quarter already worked (the layout keeps a dragged app whole, layout.c). The gap was the plain drag: a press on a tile acted at once (unpack/promote/focus), so a quarter could not be dragged. Now a press on a tile waits: moved, it is a drag like MOD+drag; released in place, the old click. tests/quarters.sh: 6 apps on 2x2, a quarter dragged takes a whole cell, a click opens the shared cell.
