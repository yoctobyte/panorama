# Remember "this window this big" per app

Created: 2026-11-28
Ideas: 17, 21
Blocked-by: -
Owner: -
Summary: An app reopens at its last size (and place), plus pinning a preferred size.

IDEAS 17 (user): "Preferences: this window this big". 21 (Claude):
learnt from use, plus pinning. Per screen and per layout mode.

## Log
- 2026-11-28 filed from IDEAS.md (in, not built)
- 2026-12-04 done for the free layout: src/prefs.c learns an app's place and size (screen fractions, per app id) when it closes and after a move or resize, and a new window of that app (none open yet) opens there; window menu "Keep size and place" pins it ("Forget" unpins). File: $XDG_CONFIG_HOME/panorama/apps. State API: at=x,y. tests/prefs.sh: moved, closed, reopened at the same place and size. Not done: per screen (one memory per app), the grid (a new app takes the front, 34; a preferred grid size would need a decision). Pinning via the menu not covered by a test.
