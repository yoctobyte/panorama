# Side bars stole the pointer from the app underneath

Created: 2026-11-29
Ideas: 103
Blocked-by: -
Owner: -
Summary: A drag that started in an app and reached the edge opened the bar, which took the pointer (the app never saw the release); a click outside all bars was swallowed.

User 2026-11-29: "once side panels are opened, events don't get relayed to any
(focused) app underneath. like window resizing. so, side bars should not
per se steal that focus."

## Log
- 2026-11-29 done: with a button held for an app (not pressed on a bar), the bars neither open nor take the pointer; the edge dwell does not fire during it; a click outside the all-bars view closes them and goes on to the app. tests/bars.sh.
