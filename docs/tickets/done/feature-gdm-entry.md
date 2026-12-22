# A GDM login entry for Panorama (plexus)

Created: 2026-11-29
Ideas: 107
Blocked-by: -
Owner: -
Summary: tools/plexus-vt gdm-install / gdm-remove: /usr/share/wayland-sessions/panorama.desktop + /usr/local/bin/panorama-gdm (runs the user's installed build under panorama-session).

User: "yes a gdm login entry. so we can do further testing".

GDM autologin (the owner) starts the last chosen session: panorama-gdm resets the AccountsService Session to what it was at install ("") right away, so a boot still comes up in GNOME. GDM sends a user who is still logged in back to the running session: the entry is for when GNOME is logged out.

## Log
- 2026-11-29 done; installed on plexus (sudo). Not tried from the greeter yet: the owner's test.
