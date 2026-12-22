# Theme wishes: draw and operate window frames

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Draw the titlebar/frame widgets where frame policy requests them, and wire their controls.

Frame policy already exists; `FRAMES_DRAWN` still prevents server-side
decoration negotiation without actual frames. Draw scaled frames, hit test
min/max/close, move/resize from captions/borders, and honour requested
button order and side. Win95 requests auto framing and title double click.
Keep app headerbars where required by the existing intelligent policy.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 done: src/frame.c draws the frame widgets (WK_TITLEBAR, WK_FRAME_BUTTON in frame.buttons order and side, WK_FRAME_BORDER) for windows frame_wanted picks; FRAMES_DRAWN is true (foot etc. are told server side). The frame is part of the window's picture: configure_size leaves its room at full-screen scale (frame_room), window_transform fits the app below it (frame_inner), and tiles show it scaled (tile render mode: full size). Hits: buttons (close/minimize/maximize; behaviour close_button and title_double_click now supported), title and edge press like a tile (drag moves, click focuses/promotes); the free layout's resize band stays mostly outside a framed window. Not on full screen, maximized, or tiles narrower than frame.min_tile. Test: tests/frames.sh (sizes, close, double click, drag). Left: hover/pressed states and X11 frames on real apps, see feature-theme-frame-states.
