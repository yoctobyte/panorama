# Theme wishes: component layout and type metrics

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Make the remaining adaptive component geometry consume theme metrics without moving default pixels.

Shell/app surfaces now use widget bodies and theme colours, while custom
text layouts and adaptive sizes still largely belong to their renderers.
Move those onto shared widget content/layout primitives and size keys:
search's stacked detail rows, settings value controls, west-bar rows,
quick-settings slider and notification cards. The snapshot dimming/age
marker and generated fallback-icon palette still use their original
render paths as well. Draw the slider through the
shared widget while preserving default proportions. Extend the catalogue
for missing properties rather than embedding theme-specific conditionals.

Verify default screenshots and hit boxes at 720p, 1080p and 4K. Ensure the
small classic font choice does not make large app canvases unreadable.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 the quick-settings slider is drawn by widget_slider (bars.slider.*; a slider height of 0 = the track fills its box; the bars' defaults: flat, no knob). Pixel-identical at 720p/1080p/4K against the build before (masked clocks).
- 2026-12-04 wmetric() (widget.c): a size a renderer computes today is the theme's when the theme sets it (place or widget key), else unchanged. Used by the west bar rows (bars.row.icon_size/text_size/pad_x), search rows (search.row.height/icon_size/text_size/pad_x; the detail line in proportion), settings values (settings.row.text_size, settings.button.text_size/height) and notification cards (notify.row.text_size scales the card; height, icon_size). Default pixels identical at 720p/1080p/4K (bars, search, settings, a note; PANORAMA_FIXED_TIME for the clocks). Left: the snapshot dimming/age marker and the fallback-icon palette.
- 2026-12-04 done: snapshot.dim/bg/fg (the sleeping tile's dimming and age pill; unthemed: the exact colours of before) and icon.fallback_palette (a list of colours behind an app's letter; empty: Panorama's palettes), theme_list_color(). Default pixels still identical at all three sizes (bars, search, settings, note). Hit boxes follow the same sizes, so unchanged by default. Small classic fonts: the apps' canvases size text per 1080 lines of the canvas, so a 13 px theme font stays proportional on large canvases; W95FA itself is not installed here, not seen.
