# Hot reload of the shell: apps survive a Panorama update

Created: 2026-12-29
Ideas: 100
Blocked-by: -
Owner: -
Summary: A small core keeps the clients; the shell (layout, bars, menus, search, own UI) is panorama-shell.so, reloaded on MOD+U.

Option 2 of decide-live-reload. Mostly for testing: shell changes without
losing the apps. Not for crashes (a crash ends the process, core included).
Cost estimate: a few days; every listener and timer the shell owns goes
through a table the core swaps; state that must survive moves into core
structs; the headless test before loading stays.

## Log
- 2026-12-29 owner: do it if doable; low priority, after the pxx + Rainyday release.
- 2026-12-29 owner: no live reload: it only complicates; built once development needs it.
