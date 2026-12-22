# The canvas, intelligently: full resolution, per-grid sizes, apps with their own ratios

Created: 2026-11-28
Ideas: 10, 51, 53, 90
Blocked-by: -
Owner: -
Summary: Beyond the 1080p fallback: selectable canvas policies (front block 1:1, bigger front, fonts), full resolution for video and browsers, apps that keep their own maximum size or ratio.

User 2026-11-28: "apps rescaling sometimes has artifacts. and now we have
different resolutions per app or grid. so, maybe all 3. be able to select
... there's stuff to note about apps that do not obey full screen but just
have their on max ratio's. so. this is really something that will need a
lot of thought later how to deal with this. intelligent, it seems."

The three ways discussed (2026-11-28):
1. canvas = the front block's size (1:1 in front, sharp at buffer scale 2;
   apps reflow when level or grid changes);
2. keep the canvas, bigger default fonts for apps Panorama starts;
3. a bigger front block.
Plus: full resolution (preferred buffer scale 2, fractional-scale notice)
by app id for video players and browsers, or per app by the user; apps
with a max size or a fixed ratio (they ignore the configure); rescale
artifacts (54 has the filters).

## Log
- 2026-11-28 filed: the user chose the 1080p fallback first (feature-app-canvas-1080p)
- 2026-12-04 built. The setting "canvas" (settings tile: "App canvas"; shell.c canvas_cap, configure_size) takes these values:
  - 1080p (default, as before).
  - 900p and 720p: way 2, everything in apps larger.
  - screen: the screen's own pixels.
  - front: way 1. The window in front is told its block's size in app pixels, so it is 1:1 and reflows when the block changes; the others keep the 1080p canvas.
  - Way 3 (a bigger front block) is the grid's own levels already.
- Full resolution: done for every app by feature-fractional-scale (apps get the screen's scale over the canvas), so there is no per-app list.
- Apps with their own ratio or maximum size: render already fits the app's geometry into its tile, keeping its shape and centring it (window_transform).
- Fixed on the way: render "tile" told the tile size in screen pixels while the scale was 2, so 4K buffers were twice too big. The size is now divided by the scale.
- shell_front() is shared with state.c.
- Default taken without the owner: 1080p stays the default.
- tests/nested.sh.
