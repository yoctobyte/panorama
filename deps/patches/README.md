# Patches to wlroots 0.20.2

tools/ref-deps.sh applies these to the wlroots source before it builds it.
They change wlroots' code, so they are under wlroots' licence (MIT,
wlroots' LICENSE), not Panorama's.

- wlroots-0.20.2-nested-scale.patch: when nested, follow the host's
  preferred buffer scale (feature-nested-host-scale).
- wlroots-0.20.2-xwayland-stacking.patch: pass stacking-only X11
  ConfigureRequests on to the compositor (feature-nnt-windows).
