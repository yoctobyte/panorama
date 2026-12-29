# Decide: keep the apps alive across an update?

Created: 2026-11-29
Ideas: 100
Blocked-by: -
Owner: user
Summary: Update in place restarts the apps; keeping them alive needs the shell as a reloadable module inside a core that never restarts. Worth the refactor?

The question for the owner: is "apps restart, layout kept" (built, MOD+U)
enough for daily use, or should the apps survive an update?

Why they restart: a Wayland (and Xwayland) app's connection lives in the
compositor process; libwayland cannot hand its objects to a new process.

Options:
1. Keep it as built. Cheap; every change can be tried. Terminals lose their
   shells (tmux helps), editors ask about unsaved work, Firefox restores
   tabs only when set to.
2. Hot reload of the shell. A small core (wlroots set-up, protocols, the
   clients, all listeners) stays; layout, bars, menus, search, drawing of
   Panorama's own UI move into panorama-shell.so, reloaded with dlopen on
   MOD+U. Apps stay alive for shell changes (most of the iteration); core
   changes still use option 1. Cost: a few days; every listener and timer
   the shell owns goes through a table the core swaps; state that must
   survive moves into core structs. Risk: a bad module crashes the core
   (the headless test before loading stays).
3. Qt/KDE's reconnect protocol (apps reconnect to a new compositor): only
   Qt apps; GTK has none yet (feature-restart-keeps-apps).

Recommendation: 1 now; 2 once daily use shows that restarts hurt (the
split also helps pxx and an X11 mode later: feature-x11-wm-mode).

## Log
- 2026-11-29 filed with update in place (feature-update-in-place)
- 2026-12-29 owner: do it if doable, but it is mostly for testing; once stable it is not needed. Decided: option 1; option 2 (feature-shell-hot-reload, later) only once development needs it (owner, same day: "this only complicates"). Notes for the owner: crashes are already caught (panorama-session restarts, then safe mode), but a crash kills the apps either way, so hot reload helps updates, not crashes. In the X11 mode (panorama-x11) the apps belong to the X server: that WM restarts and takes its windows back already.
