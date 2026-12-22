# Decide: the settings portal when GNOME runs for the same user

Created: 2026-12-04
Ideas: 105, 109
Blocked-by: -
Owner: user
Summary: xdg-desktop-portal is one per user bus; with GNOME logged in on another VT it is GNOME's, and Panorama's settings portal stays unused. Restart it for Panorama, or leave it?

Built (feature-theme-settings-portal): panorama-bus is a Settings backend
when it owns the session's names; the GDM entry (tools/plexus-vt
gdm-install) installs panorama.portal and panorama-portals.conf, so a
session with DesktopNames=Panorama has its apps follow the theme's colour
scheme, accent, GTK/icon/cursor themes and fonts (tests/portal.sh).

The catch: systemd --user gives one session bus per user, and one
xdg-desktop-portal on it, started with the first session's
XDG_CURRENT_DESKTOP. With GNOME on tty2 and Panorama on another VT, the
portal (and its config) is GNOME's; and panorama-bus does not get the
notification name either, so it does not offer the backend.

Choices:
1. leave it (default now): Panorama's portal only when it is the user's
   only desktop; apps started by Panorama still get GTK_THEME, cursors and
   ADW_DEBUG_COLOR_SCHEME from their environment;
2. Panorama restarts xdg-desktop-portal with XDG_CURRENT_DESKTOP=Panorama
   while it runs (GNOME's apps on tty2 would then see Panorama's settings);
3. a separate bus for Panorama's session (dbus-run-session): its own
   portal, but its apps lose the user services on the shared bus.

## Log
- 2026-12-04 filed with the portal work; default: choice 1.
- 2026-12-04 owner (via poke): choice 1, leave it. Advice for testing GNOME and Panorama side by side: a second user account (its own systemd --user bus and portal for free), not modes 2 or 3; not created yet (the owner has not asked for it).
