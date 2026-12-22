# Grid state API: native mirrors (Wayland protocol, X11 property)

Created: 2026-11-28
Ideas: 89
Blocked-by: -
Owner: -
Summary: Repeat what $PANORAMA_STATE says through each display system natively; the socket stays the reference.

User 2026-11-28 chose "both" (socket and a protocol), with: "please don't tie
into wayland. we should be able to run without/also on X/or even anything
else". The socket is built (07d896e). Left: a Wayland protocol
(panorama-tile-v1, per window, exact for processes with several windows)
and an X11 window property for X apps, both optional, both fed from
src/state.c.

## Log
- 2026-11-28 filed: the second half of the user's "Both now" answer
- 2026-12-04 done: protocol/panorama-tile-v1.xml (manager global, get_tile(xdg_toplevel) -> tile with a `state` event: the socket's own `win ...` line), the X11 `_PANORAMA_TILE` STRING property; both fed from send_state (src/state_mirror.c), only on a change, and also while the state helper is down. Test: tests/mirror.sh (tile client: front, full screen, front; xterm via xprop).
