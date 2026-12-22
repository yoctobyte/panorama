# Safe mode

Created: 2026-11-28
Ideas: 91
Blocked-by: -
Owner: -
Summary: PANORAMA_SAFE=1 (or after crashes): CPU drawing, plain grid, no helpers but the essential, no Xwayland, the settings file ignored; a notice says so.

The smallest Panorama that still gives windows, a terminal and the way
out. panorama-session uses it after a crash; the user can ask for it.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: PANORAMA_SAFE=1: pixman, plain grid, settings file ignored, no helpers (helper_start returns NULL; every user copes), no Xwayland (DISPLAY unset), no scopes; the clock tile and east bar say SAFE MODE. Test: tests/robust.sh (make check).
