# Panorama on its own console on plexus, next to GNOME

Created: 2026-11-29
Ideas: 101, 100
Blocked-by: -
Owner: user
Summary: Prepared (tools/plexus-vt); the install and the first start wait for the owner.

User 2026-11-29: "another virtual console. on plexus. next to gnome. don't install
it yet, but we can prepare it."

GNOME on tty2 (GDM tty1), Panorama on tty3 from a text login. NVIDIA GTX
1660 SUPER: nvidia-drm modeset=Y and the NVIDIA GBM backend are there, so
Panorama draws on the GPU like GNOME does. GPU memory: an image service holds ~3 GB
of 6; Panorama needs little, and draws on the CPU when the GPU is full.

Steps when the owner says go:
1. `tools/plexus-vt check` (read-only; "ready" on 2026-11-29)
2. `tools/plexus-vt install` (only ~/.local/lib/panorama and ~/.local/bin/panorama-vt)
3. Ctrl+Alt+F3, log in, `panorama-vt`; Ctrl+Alt+F2 back to GNOME
4. While in use: `tools/plexus-vt update` (build, install, MOD+U-style update); `back` for the build before

Open for the owner: a GDM session entry instead of a text login (needs
root); whether the local AI services stop while Panorama is in daily use.

## Log
- 2026-11-29 prepared and tried in a scratch HOME, headless: install, start through panorama-vt and panorama-session, update in place (same pid, new build, layout kept). check on the real plexus: ready. Nothing installed in the real HOME.
- 2026-11-29 owner: GDM entry yes (feature-gdm-entry, built); the GPU: later (feature-gpu-coadapt), not a blocker.
- 2026-12-29 owner: plexus is not a test target; the target is real hardware with Panorama as the only window manager. The locker and the GPU questions are for later development steps; now: polish, use as is (experimental desktop, hopefully stable).
