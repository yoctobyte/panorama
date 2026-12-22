# Frames: hover and pressed buttons, X11 frames in real apps

Created: 2026-12-04
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Panorama's frame buttons draw only their normal state; X11 framing is untested with real apps.

frame.c draws WK_FRAME_BUTTON in W_NORMAL: no hover (the theme's
`danger` close colour needs it) and no pressed look; a press acts at once,
not on release over the same button. X11 windows get frames when their
Motif hints allow (protocols.c), never tried with real X11 apps here (an
xterm, a game that asks for none). Also check title text size in small
free-layout windows (the frame scales with the picture).

## Log
- 2026-12-04 filed (from feature-theme-server-frames).
- 2026-12-04 done: buttons hover (frame_pointer on motion) and press (W_PRESSED while held; acts on release over the same button, nothing when released elsewhere); X11 windows get their frame decision at creation and on set_decorations (xwayland.c), sized for it; xterm framed and closed in tests/frames.sh. win95's frame buttons have no hover look on purpose (Win95 had none). Small free-layout windows show a small title (the frame scales with the picture): by design.
