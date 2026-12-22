# Survive a GPU reset

Created: 2026-11-28
Ideas: 70, 91
Blocked-by: -
Owner: -
Summary: When the renderer is lost (driver reset, wlroots "lost" event), make a new renderer and allocator, re-init the outputs and drop every texture (halvings, icons, text) instead of drawing garbage or dying.

Panorama does not listen for the renderer's lost event today. Fall back
to the CPU renderer when a new GPU one cannot be made (IDEAS 70).

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: the renderer's lost signal -> (idle) a new renderer (GPU, else the CPU one) and allocator; mips, text and icon textures dropped; wlr_compositor_set_renderer; outputs re-inited; each surface's last buffer uploaded to the new renderer (wlroots 0.20 has no public call: the texture goes back into the client buffer and wlroots' private renderer_destroy listener is re-hooked; re-check on a wlroots update), plus a configure; a notice. No renderer at all: Panorama ends and panorama-session restarts it in safe mode. PANORAMA_TEST_GPU_RESET=<s> loses the renderer every s seconds. Test: tests/robust.sh case 8 (5 resets, the app still drawn, a new app starts). Not seen on a real GPU reset yet (needs the console test).
