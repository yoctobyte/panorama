# Standard window states, where they honestly fit

Created: 2026-11-28
Ideas: 89
Blocked-by: -
Owner: -
Summary: Set the standard states that match what Panorama does (xdg "suspended" for snapshot/hidden tiles; X11 hidden only when hidden); never pretend "minimized".

User 2026-11-28: "and / or maybe read window state. but the old school was
like 'minimized' which not correcly reflects what we are doing". So only
states that are true: xdg-shell v6 "suspended" (we use v3 today), the
activated state for the keyboard focus (done), _NET_WM_STATE_HIDDEN for a
hidden X11 window.

## Log
- 2026-11-28 filed from the user's message of 2026-11-28
- 2026-12-04 done: xdg-shell v6; win_update_state (window.c) sends "suspended" to a Wayland window that is a snapshot tile or not on screen, and to an X11 window only when not on screen (_NET_WM_STATE_HIDDEN via wlroots' set_minimized, the only EWMH word for it). State API: suspended=0|1. tests/state.sh: a snapshot tile reads asleep=1 suspended=1.
