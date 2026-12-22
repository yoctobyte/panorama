# Continue the desktop from GNOME

Created: 2026-11-29
Ideas: 104
Blocked-by: -
Owner: -
Summary: Moving GNOME's apps into Panorama is impossible; starting the same apps anew in Panorama (from their command lines) could be done.

User 2026-11-29: "we can't take over applications registered and managed by gnome..
not sure if we could hack that (continue desktop from...). it's ok if that's
impossible feature, also i'd be mostly for testing and devving."

A Wayland app's connection lives in its compositor; only Qt apps can
reconnect to another one (feature-restart-keeps-apps). What could work:
list the apps of the GNOME session (processes with its WAYLAND_DISPLAY)
and offer to start the same ones in Panorama, as update in place does.
Firefox cannot open the same profile twice.

## Log
- 2026-11-29 filed
- 2026-12-04 built: tools/panorama-continue. Run from search as "> panorama-continue --start".
  - It finds this user's processes in another graphical session: another WAYLAND_DISPLAY or DISPLAY, not Panorama's.
  - It matches them to desktop files by program name (gnome-terminal-server counts as gnome-terminal). The desktop's own helpers (gnome-shell, gsd-*, portals ...) are left out.
  - It lists them, or starts them anew here with --start.
  - Apps with one instance per profile (Firefox, Thunderbird, Chromium, Code, ...) are listed as "close it in GNOME first".
  - On plexus (list only) it found Ptyxis, foot, Files and RustDesk, and Firefox to close first; about 6 s.
  - Defaults taken without the owner: a tool, not offered automatically at start; window places are not carried over.
  - tests/continue.sh.
