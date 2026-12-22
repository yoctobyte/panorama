# Nested: use the host's scale, so the demo looks like the 4K console

Created: 2026-11-28
Ideas: 67, 90
Blocked-by: -
Owner: -
Summary: wlroots' Wayland backend ignores the host's scale; on the 200% GNOME the nested window is drawn at 1x and upscaled (blurry, and not what the console shows).

wlroots 0.20.2 backend/wayland never sets a buffer scale on its host
surface. Patch it (pinned source, fair game): follow the host surface's
preferred buffer scale (wl_compositor v6) or the host output's scale,
set it on the host surface, and give Panorama an output of the window's
real pixel size (3706x2096 for 1853x1048 at 200%). Then the nested demo
is a small 4K screen, and feature-app-canvas-1080p shows as it will on
the console.

Also seen: after a while in the demo the nested output had no size and
no wl_output global (grim: "no wl_output"); a log line for the host's
resize requests is in (main.c output_request_state) to catch it.

## Log
- 2026-11-28 filed while checking the terminal in the demo
- 2026-12-04 done: deps/patches/wlroots-0.20.2-nested-scale.patch (applied by tools/ref-deps.sh): the Wayland backend binds wl_compositor v6, follows the host surface's preferred_buffer_scale, sets that buffer scale on its surface (when the size divides), turns the host's logical sizes into pixels, and maps pointer, touch and tablet coordinates and the cursor hotspot back. Panorama's own output scale stays 1: nested at 200% it is a small 4K screen (1920x1080 window: 3840x2160 output), as on the console. Panorama now offers wl_compositor v6 and tells clients buffer scale 1 (PANORAMA_CLIENT_SCALE=n, tests only, plays a scaled host). Test: tests/nested.sh. Not tried on the real 200% GNOME here (it would open a window on the owner's screen): the first nested demo will show it. The output-lost note stays with bug-nested-output-lost.
