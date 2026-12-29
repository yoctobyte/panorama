# Decide: children remembered per focus window

Created: 2026-12-04
Ideas: 23
Blocked-by: -
Owner: user
Summary: Should a focus window remember its children (its own dialogs and documents first, then apps kept beside it) and bring them back when it is in front again?

Today scene 3 shows the focus window with marked children (MOD+K); the
marks do not follow which window is in front. Choices: 1 leave it; 2 marks
per focus window, restored with it; 3 also its own secondary windows
(same app id) as children by themselves.

## Log
- 2026-12-04 filed from IDEAS 23 (an open question, never ticketed)
- 2026-12-04 ready as a setting: children = shared (today, default) | per_window (choice 2: a MOD+K mark belongs to the window in front before; scene 3 shows that window's children only) | per_window_app (choice 3: its own other windows too). tests/decide.sh.
- 2026-12-29 owner: needs user testing and feedback; later.
