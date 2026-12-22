# Real fractional scale; nested blur on a 200% host

Created: 2026-11-28
Ideas: 67
Blocked-by: -
Owner: -
Summary: Scale is 1 today; a nested Panorama on a 200% GNOME is upscaled and blurry.

From TODO.md; IDEAS 67 (user: later).

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 done. Nested blur: deps/patches/wlroots-0.20.2-nested-scale.patch (feature-nested-host-scale). Real scale (main.c shell_client_scale, surface_scale, window_scale): an app is told the canvas (<= 1920x1080) as its size and its screen's pixels per canvas pixel as its scale (wp_fractional_scale_v1 exactly, wl_surface v6 preferred buffer scale rounded up), per window when its screen changes (shell_arrange); Xwayland keeps 1. On 4K foot draws 3840x2108 for its 1920x1054: sharp, nothing upscaled. PANORAMA_APP_SCALE=canvas: scale 1 as before. Test in tests/nested.sh.
