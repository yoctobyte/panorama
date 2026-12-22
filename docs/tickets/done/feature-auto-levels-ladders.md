# Auto levels as fixed front sizes; auto the default layout

Created: 2026-11-28
Ideas: 81
Blocked-by: -
Owner: -
Summary: Three levels, each a ladder with a fixed front (2x2, 3x3, 4x4 on 5x5); the front never grows as apps open. Auto is the default layout.

The first auto picked among "best" layouts per app count: everything and
optimal were the same for 2-8 apps, and a fewest-empty-cells rule made the
front change size with every app (tried in a table, 2026-11-28). Claude's
take, at the user's invitation: predictable beats optimal per count.

- everything: 2x2 front; grid 3, 4, 5 so every app keeps a whole cell (up to 20 others)
- optimal: 3x3 front on 4x4 (up to 7 others), then 5x5 (16), then shared cells
- compact: 4x4 front on 5x5; the strip shares cells when needed
- three levels only (the in-between ones went); MOD+= / - on the front steps them

## Log
- 2026-11-28 done; test: tests/layout_test.c test_auto_pick (incl. "the front never grows"), tests/state.sh (auto by default); screenshots of all three levels with 6 apps
