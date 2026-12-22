# Users: own scenes and preferences, switching, a guest

Created: 2026-11-28
Ideas: 29, 42, 43
Blocked-by: -
Owner: -
Summary: App switching and users designed in from the start: each user their own settings; switching by VT with a fade; a guest.

IDEAS 29 (user): "App switching (and users) must be designed in from the
start." 42, 43 (Claude): per-user scenes and sizes; each session its own
Panorama on its own VT.

## Log
- 2026-11-28 filed from IDEAS.md
- 2026-12-04 built.
  - Own settings and scenes per user: already so, everything lives in the user's own config folder, and each session is its own Panorama on its own VT.
  - New, needed before switching: the screen lock (src/lock.c, ext-session-lock-v1). Any Wayland locker works: swaylock, gtklock, waylock, hyprlock; PANORAMA_LOCKER overrides.
    - MOD+L, or Lock in the start menu and the power popup.
    - While locked only the locker is drawn and gets the pointer and keys. App focus is blocked; Ctrl+Alt+T is off; Ctrl+Alt+Backspace is off while a locker is up; VT switching still works.
    - A locker that dies leaves the screen locked: black, and it says so; MOD+L starts a locker again.
  - Switch user (start menu, power popup) locks first. Once locked it asks the display manager for a greeter: LightDM `dm-tool switch-to-greeter`, or GDM's CreateTransientDisplay over busctl; PANORAMA_SWITCH_USER overrides. Not tried for real (it would open a greeter on plexus); only the lock part is tested.
  - Defaults taken without the owner:
    - No locker is installed: the entries show only where one is. Plexus has none yet: `apt install swaylock` would be the owner's call.
    - Guest: left to the display manager, no account made.
    - The fade when switching: not done.
    - logind's lock-session signal: not hooked yet.
  - tests/lock.sh (a test locker, tests/lock_client.c).
