# Apps get a 1080p canvas (the safe fallback)

Created: 2026-11-28
Ideas: 10, 51, 53, 90
Blocked-by: -
Owner: -
Summary: Every app is told the screen's shape at most 1080p (4K: 1920x1080), buffer scale 1; Panorama scales it into tiles and up to the screen.

User 2026-11-28, after the demo: "the terminal looks like it's actually in
4k mode. the design was, windows get 1080p by default. (however obviously
a video player or web browser could run full resolution)".

Found: every app is configured to the whole output size at scale 1 (51).
Nested on the 200% GNOME the output is 1853x1048, so foot draws ~1080p and
is shrunk to its tile (73% in a 3x3 of 4x4); on the real 4K console it
would be told 3840x2160: truly "4K mode", tiny text.

Plan (Claude):
- canvas = screen / n, n = round(height / 1080): 4K -> 1920x1080. Apps
  are configured to the canvas; Panorama keeps drawing in screen pixels
  and scales each app's texture into its tile, as now.
- default: buffer scale 1 (a 1080p buffer, 1/4 of the memory; soft when
  big on 4K). Full resolution: preferred buffer scale 2 (and the
  fractional-scale notice), so the app draws 3840x2160 for the same
  canvas: sharp. Defaults by app id (mpv, vlc, celluloid, firefox,
  chromium...), a key and a settings row to change it per app.
- input and popups: map through the canvas, not the screen.
- the memory estimate (52) follows the real buffers.
- see also feature-nested-host-scale (the demo shows it like the console).

## Log
- 2026-11-28 filed: checked the terminal in the demo (foot 1853x1048 buffer, 23 MB; tile 1359x769)
- 2026-11-28 user, on the three ways out (front block 1:1, bigger fonts, bigger front): "i'm in doubt ... maybe all 3. be able to select. my guts say, KISS, everything 1080p. stable, predictable, easy rescales ... right now i'd say everything 1080p (or less) a safe choice.. and we will see how we scale and adapt later.. but first a sane and safe fallback."
- 2026-11-28 done: shell_canvas() (min(1, 1920/w, 1080/h) of the screen) for Wayland and X11 apps; the state API shows buffer=WxH. Seen: on a 3840x2160 headless screen foot draws 1920x1054 (+26 title), lines 26 px apart full screen (13 when it was told 4K). Nested on 200% GNOME nothing changes: the nested output is already 1853x1048. Full resolution etc. moved to feature-canvas-choices.
