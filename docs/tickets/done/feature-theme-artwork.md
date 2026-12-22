# Theme wishes: artwork and widget images

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Implement theme images and nine-slice widgets through the helper boundary.

`WP_IMAGE` and image paints currently have graceful labelled fallbacks.
Decode/cache images in a helper, support nine-slice widget assets and icon
lookup from requested icon themes in compositor and pixel canvas backends.
Keep unavailable image features visible in `panorama-theme wants`. The new
pixel canvas currently uses labelled icon stand-ins. Round gradients are
implemented on the shared canvas; they no longer need a fallback.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 also: the notifications app (src/apps/notify.c) needs canvas images to show notification pictures (image-data is already in the icon cache as PIC1, see feature-tray-menus)
- 2026-12-04 done: src/image_load.h (PNG/SVG decode, shared by the icons helper and the apps); canvas ops image_size/image_part; cv_picture (image paints) and cv_nine (9-slice, corners a third of the image times u) in canvas.c; widget_box draws a widget's image instead of bg/border/bevel; theme_image() resolves a key's image beside the layer that set it. Compositor: icon_get(path, 1024) through the helper (a frame of style until decoded). Apps: decode in-process, icons from the cache; the notifications app shows pictures (state `note ... icon=..`). The checker no longer reports images as a wish; non-PNG/SVG is a warning. Tests: theme_canvas_test 9-slice, tray.sh note icon. Icon themes split to feature-theme-icon-themes.
