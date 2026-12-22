# Panorama next to GNOME shared its session bus

Created: 2026-11-29
Ideas: 106
Blocked-by: -
Owner: -
Summary: panorama-session starts a bus of its own when this user has another desktop session (or none was given); PANORAMA_OWN_BUS=yes|no.

On plexus tty3 the log said "bus: notifications taken by another desktop, tray taken by another desktop": GNOME owns those names on the user bus both sessions share.

## Log
- 2026-11-29 done: tools/panorama-session other_desktop() (loginctl: another wayland/x11 session of this uid) -> dbus-run-session. Checked: systemd-run --user still works on a private bus (it uses systemd's own socket); the Notifications name is free there.
