# Theme wishes: toolkit and cursor appearance

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Apply apps.* requests to launched programs and expose scheme/accent to toolkits.

Win95 requests Chicago95; Ubuntu requests Yaru-dark, Yaru icons/cursors and
a dark colour scheme. These values were parsed but not applied: the checker
now explicitly reports them as wishes. Implement GTK_THEME, QT_STYLE_OVERRIDE,
icon/cursor lookup, portal appearance and X11 xsettings as appropriate.
Missing packages must keep a usable fallback. Do not change the host
GNOME session's global settings when testing nested.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 done: src/appearance.c after every theme load sets GTK_THEME, XCURSOR_THEME, XCURSOR_SIZE, QT_STYLE_OVERRIDE, ADW_DEBUG_COLOR_SCHEME for the apps Panorama starts (installed only: theme_gtk_installed / theme_cursor_installed in theme.c; otherwise the values Panorama started with). The compositor's xcursor manager is swapped to the theme's cursors (Xwayland's default pointer too). Checker: a missing GTK/cursor theme is a wish; icon_theme and color_scheme stay wishes for other apps. Host settings untouched. Test: theme.sh (ubuntu: Yaru-dark/Yaru; win95: Chicago95 missing keeps GTK_THEME). Portal and xsettings: feature-theme-settings-portal.
