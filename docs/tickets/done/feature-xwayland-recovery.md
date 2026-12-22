# Xwayland crashes without taking the desktop

Created: 2026-11-28
Ideas: 91
Blocked-by: -
Owner: -
Summary: If Xwayland dies, X11 apps are gone but Panorama stays, and a new Xwayland starts on the next X11 app (DISPLAY stays valid).

Check what wlroots' xwayland server does on a crash; test it (kill -9
Xwayland with an X11 app open).

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done, nothing to build: wlroots' lazy Xwayland starts again on the next X11 client after a crash (same DISPLAY); Panorama lives; the dead app's window goes. Test: tests/robust.sh case 9 (kill -9 Xwayland with xterm open, then a new xterm).
