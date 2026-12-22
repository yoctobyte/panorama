# Window sets (workspaces), behind a setting

Created: 2026-12-04
Ideas: 45
Blocked-by: -
Owner: -
Summary: Choice 2 of decide-workspaces built in full behind workspaces = off (default) | on, so the owner's yes is one config line: sets 1..4 per screen, MOD+F1..F4 shows one, MOD+Shift+F1..F4 sends the window in front there, new windows join the shown set, the overview, taskbar and search per set, the set shown in the state API.

## Log
- 2026-12-04 filed (poke: finish workspaces behind an off-by-default setting); decide-workspaces stays open for the yes or no
- 2026-12-04 built behind workspaces = off (default) | on (settings tile: "Window sets (F1-F4)"): four sets per screen; MOD+F1..F4 shows one (notice "Set n"), MOD+Shift+F1..F4 sends the window in front; new windows join the shown set, a window moved to another screen joins that screen's set; layout, scenes, overview, the MOD+P walk and the win95 taskbar see the shown set only; the west bar's running list dims the others; a window of another set brought forward (search, the bar, a click) shows its set; MOD+U keeps sets; state API: set=n on the layout and win lines (only when on). With it off nothing changes (tests/workspaces.sh checks both). The owner's yes: workspaces = on.
