# Theme wishes: a theme's own icon theme

Created: 2026-12-04
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Look icons up in the icon theme a theme asks for (apps.icon_theme), then hicolor.

The icons helper searches hicolor, pixmaps and two symbolic folders only.
A theme that names an icon theme (Chicago95, Yaru) should get its icons
from there first, with the index.theme Inherits chain, in the compositor
(the helper) and the apps (they read the same cache). Also: an app that
draws an icon by name reads the cache only; when the compositor never drew
that icon, the app shows a letter. The app could ask (a state API request
that makes the compositor fetch it).

## Log
- 2026-12-04 split from feature-theme-artwork (images and 9-slice done there).
- 2026-12-04 done: the helper reads index.theme (Directories, Size/Type/Min/Max/Threshold, @2x skipped), tries folders by the spec's size distance, then Inherits, then hicolor. Requests are `icon <px> <theme>/<name>`; icon_key() in icon_cache.h makes the same key in the compositor and the apps (from apps.icon_theme). Theme images: cached pixels older than the file are decoded again, and a theme load re-reads them. Test: theme.sh (Yaru). The app-side gap (an icon the compositor never drew) moved to feature-app-icon-request.
