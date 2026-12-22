# Accessibility: at-spi, screen readers, high contrast

Created: 2026-12-04
Ideas: 111
Blocked-by: -
Owner: -
Summary: Apps' at-spi works under Panorama (the bus address reaches them; Orca can be started); Panorama's own notices and search results are spoken when a screen reader runs (via speech-dispatcher, cheap); a high-contrast large-text theme; GNOME's a11y settings (text scaling, high contrast) honoured.

## Log
- 2026-12-04 filed from IDEAS 111
- 2026-12-05 built (src/a11y.c): at-spi left on for apps (NO_AT_BRIDGE and GTK_A11Y=none cleared; Qt's at-spi switched on while a reader runs); MOD+Alt+S starts or stops Orca, as GNOME's Super+Alt+S (not with MOD=Alt); while a screen reader runs, notices, the search selection and the bars-by-keyboard items are spoken through spd-say (the newest cuts the one before); themes/contrast (white on black, yellow focus, larger sizes), picked by itself when GNOME's high contrast is on and no theme was chosen. Found on the way: the settings tile's save wrote every default (so a default looked chosen) and dropped lines it does not own (keyboard_layouts); now it writes only chosen settings and keeps the rest. tests/a11y.sh 4 ok. Not done: search and the bars size their text by the screen, not by the theme's size.text, so the contrast theme's large text reaches widgets but not those (a theming ticket); GNOME's text-scaling-factor is not read; Orca with real apps not tried (no audio in the tests).
- 2026-12-05 the contrast theme now sets the widget metrics search and the bars read (row height/text_size/icon_size, item height/text_size, tile text_size): rows no longer overlap and their text is about 1.45x the default. Still not reached: the search field's own text and GNOME's text-scaling-factor.
