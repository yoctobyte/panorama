# Resizing by the window's border

Created: 2026-11-29
Ideas: 102
Blocked-by: -
Owner: -
Summary: Free layout: Panorama's own borders (8 px at 1080, in or out) scale the window, the opposite side staying; app resize requests: free scales, grid steps.

User 2026-11-29 (Panorama on plexus's console): window resizing did not work.

Apps under Panorama draw no shadows, so GTK's resize grips (in the shadow)
are not there: the border has to be Panorama's.

## Log
- 2026-11-29 done: input.c edge_at / scale_*: resize cursor on hover, CURSOR_SCALE while held; the shape stays (apps keep their canvas, 90); a single edge keeps the top-left. xdg request_resize (an app's own grip): the same, or in the grid a grow/shrink step when pulled 1/30 of the screen. tests/bars.sh; tests/vptr.c (a virtual pointer that can press, move and release).
