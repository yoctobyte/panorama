# Theme wishes: resolve and reload font roles

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Use W95FA/Ubuntu when installed, with a reliable system font fallback.

Both shipped themes declare `font.ui`. Resolve family names or paths, add
`font.mono` where used, reload compositor text caches and app faces on a
theme generation. Missing optional fonts must fall back without losing the
request. Font files are not bundled. Check readable proportions at 720p,
1080p and 4K after fonts and theme metrics both apply.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 font.ui done: fontpath.c font_find resolves a family by file name (Family, Family-Regular, Family[axes]) or a path, in the theme folder, ~/.local/share/fonts, ~/.fonts, /usr/local/share/fonts, /usr/share/fonts; compositor (text_set_font) and apps (client.c) switch on every theme generation; a missing font stays a wish, the system sans draws. PANORAMA_FONT still wins. On plexus: Ubuntu found, W95FA not installed (wish). Left: font.mono (nothing monospace yet) and the proportion check at 720p/1080p/4K.
- 2026-12-04 done: font.mono is the family of the terminal Panorama starts (foot `-o 'font=<family>:size=14'`, only without a foot.ini of the user's; a family name only: letters, digits, spaces, - _ .; anything else is a warning). Not installed: a wish, fontconfig's monospace draws. ubuntu declares Ubuntu Mono. Proportions checked at 1280x720, 1920x1080 and 3840x2160 (PANORAMA_SIZE, ubuntu, help app): identical layout, everything scales with the screen height; at 720p the smallest captions are about 11 px, readable. W95FA stays a wish where it is not installed (fonts are not bundled).
