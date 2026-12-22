# MOD+B: the edge bars by keyboard

Created: 2026-12-04
Ideas: 41
Blocked-by: -
Owner: -
Summary: After MOD+B shows all bars, an arrow key picks that side's bar; arrows then move through its items, Enter takes one, Escape closes.

## Log
- 2026-12-04 filed from IDEAS 41 (never ticketed; MOD+B was built, the arrows were not)
- 2026-12-04 built (bars.c bars_key): after MOD+B an arrow picks the south, east or west bar (no north bar exists); the arrows along it move a highlight (focus.outline), Enter clicks the item, Escape closes; pointer motion away ends it as before. tests/barkeys.sh (its own HOME: favourites only foot and a harmless app; the default list has Firefox).
