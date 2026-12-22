# Bars: the top bar goes; running apps west; favourites south; narrower, calmer side bars

Created: 2026-11-29
Ideas: 95, 96
Blocked-by: -
Owner: -
Summary: No north bar (it blocks window moves at the top); the running list moves to the bottom of the west bar under the folders; the south bar launches favourites; side bars about 2/3 as wide and slower to open.

User 2026-11-29: "the top bar is hindering. it blocks window management like moving
or maximizing ... in general, top bar goes"; "side bars ... spawn just a tad
too aggresive (just moving to a grid already pops them) ... too wide - they
overlap full grid items ... crop that width ... to about 3/4 or 2/3";
"the info in top bar was the running apps ... move that to the bottom of the
left toolbar. so, left would be folders+running, bottom would be: launch one
of the new favorites."

## Log
- 2026-11-29 filed
- 2026-11-29 done: bars.c: NORTH_BAR 0 (the code stays for a later thin top line); west = files, then RUNNING (icons, current marked, click = to front + focus); south "FAVOURITES" (the launch list, ~/.config/panorama/launch); east 520, west 470 (were 760, 700, at 4K units); EDGE_DWELL_MS 250 with a timer, so a resting pointer opens it without moving. Checked headless (pass-by: no bar; rest: bar; top: none).
