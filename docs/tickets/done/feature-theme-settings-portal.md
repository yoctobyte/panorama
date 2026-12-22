# Theme wishes: offer the colour scheme and icon theme to all apps

Created: 2026-12-04
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: A settings portal (org.freedesktop.impl.portal.Settings) and xsettings, fed by the theme, for apps Panorama starts.

Started apps get the theme through their environment (appearance.c), but
Firefox, Chromium, Qt 6 and GTK 4 read the colour scheme and much of their
look from the settings portal (org.freedesktop.appearance color-scheme,
accent-color; org.gnome.desktop.interface icon-theme, gtk-theme,
cursor-theme), and X11 apps from xsettings. A small portal backend in
panorama-bus could answer Read/ReadAll from the theme and send
SettingChanged on a theme generation; xdg-desktop-portal must pick it for
the Panorama session (a portals.conf for XDG_CURRENT_DESKTOP=Panorama)
without touching the host GNOME when nested. Decide first whether nested
sessions should do this at all (they share the host's portal).

## Log
- 2026-12-04 split from feature-theme-toolkit-appearance.
- 2026-12-04 done: panorama-bus offers org.freedesktop.impl.portal.Settings (name org.freedesktop.impl.portal.desktop.panorama, only when it owns the notifications: never nested, the host's portal stays) with ReadAll/Read/SettingChanged/version, fed by appearance.c (setting lines, resent to a new helper): org.freedesktop.appearance color-scheme and accent-color, org.gnome.desktop.interface color-scheme, gtk-theme, icon-theme, cursor-theme/size, font-name, monospace-font-name (installed themes only). data/xdg-desktop-portal: panorama.portal and panorama-portals.conf (Settings: panorama;gtk), installed and removed by tools/plexus-vt gdm-install/gdm-remove. tests/portal.sh runs a real xdg-desktop-portal on a private bus: read, then a live theme edit changes the value and signals. Nested: decided no (the host's portal). xsettings for X11 apps: not done (Xwayland apps read GTK_THEME etc. from their environment). Same-user GNOME on another VT: decide-portal-shared-bus.
