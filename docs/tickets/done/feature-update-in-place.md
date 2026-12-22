# Update in place, keeping the layout

Created: 2026-11-29
Ideas: 100
Blocked-by: -
Owner: -
Summary: MOD+U / SIGUSR2: try the new build headless, save the layout and the apps, close them, exec the new build, start the apps again in their cells.

User 2026-11-29: "some update feature - replace self by a new built, keep current
layout. that way, we could iterate trough it while using it live. only daily
use will tell us what we actually want."

## Log
- 2026-11-29 done: src/update.c. The path it was started by (links unresolved), so an install that turns ~/.local/lib/panorama/current is followed. Saved per screen: mode, level, grid; per app: command line (/proc), folder, cell, size, quarter, free place, focus, full screen. Restarted apps carry PANORAMA_SLOT, so each window goes back to exactly its place. One app that does not close (unsaved work) stops it for the user; MOD+U again goes on. App scopes are named with the time too (same pid after exec). Also fixed: no Wayland socket (path too long) aborted in wlroots instead of ending with an error. tests/update.sh (same cells, same front app, broken build refused); end to end with panorama-session and tools/plexus-vt in a scratch HOME (same pid, new build folder, layout kept).
- Known limits: apps restart (a terminal's shell starts fresh; tmux keeps its sessions); Firefox closed this way restores its tabs only if set to; an app started without a readable command line (gone pid) cannot come back (the notice counts them).
