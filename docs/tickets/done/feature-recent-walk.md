# MOD+P held: walk the recent-use order

Created: 2026-12-04
Ideas: 32
Blocked-by: -
Owner: -
Summary: Alt+Tab as people know it: MOD+P swaps with the previous app; pressed again while MOD is held it walks further back in the recent-use order, and letting MOD go settles it.

## Log
- 2026-12-04 filed from IDEAS 32 (never ticketed; the swap with the previous app was built, the walk was not)
- 2026-12-04 built (shell.c shell_walk_recent/shell_walk_end): the order is taken when the walk begins; MOD+Shift+P goes back; letting MOD go makes the chosen app the most recent and the one in front before it the previous; the ones passed over keep their order. tests/walk.sh.
