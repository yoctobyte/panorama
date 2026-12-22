# Nested: the output lost its size and its wl_output

Created: 2026-11-28
Ideas: -
Blocked-by: -
Owner: -
Summary: Seen 2026-11-28 in the demo after a while: no wl_output global (grim: "no wl_output") and no layout line from the state API, while frames still drew.

Likely a host configure that the request_state commit turned into a 0
size (wlroots destroys the global when the output has no mode). A log
line for every host request is in (main.c output_request_state). Reproduce
by resizing, maximizing, moving the nested window between workspaces.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-12-04 guard in (main.c output_request_state): a host request with a 0 size is refused, and if the output loses its size anyway it goes back to the last good one; output destruction is logged. wlroots 0.20 drops the wl_output global only for a size-less output or a removed/destroyed one, so the log now tells which. Blocked: needs a long nested run by the user to see whether it comes back.
- 2026-12-09 tried to reproduce inside a headless Panorama (a nested Panorama under churn): the host never resizes it (apps keep their canvas), so no host request at all; wlroots 0.20 sends request_state only for a size > 0 or a host scale >= 1, and drops the global only for a size-less output, one removed from the layout (Panorama: only the lid code, newer than the bug) or a destroyed one. Still blocked on a long nested run by the user. Found on the way: when the host went away the nested Panorama aborted (wlroots asserted on our backend listeners); now it ends cleanly (tests/nested.sh checks it).
