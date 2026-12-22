# Always a terminal

Created: 2026-11-28
Ideas: 91
Blocked-by: -
Owner: -
Summary: MOD+T and an emergency key always open some terminal: the chosen one, else the next installed, else say so and point to the text console.

- A chain: the setting, then every installed terminal in config.c's list,
  xterm last. A launch that fails at exec (missing, crashes at start within
  a second) tries the next one and shows a notice.
- An emergency key that works in every state (search, overview, locked
  input, fullscreen, an app holding the keyboard): Ctrl+Alt+T.
- Nothing installed: a notice "no terminal: Ctrl+Alt+F3 for a text
  console". Later perhaps a tiny built-in terminal (a pty and our own text
  drawing) as the last resort.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: launch_terminal (MOD+T, Ctrl+Alt+T as a system key that works in every state): the chosen terminal if installed, else the first installed of config.c's list (xterm last), with a notice; none: notice 'No terminal installed. Ctrl+Alt+F3: a text console'. New: notice() (top centre, 8 s, over full screen too). Not done: a terminal that is installed but dies at start does not try the next one (filed: feature-terminal-dies-at-start); no built-in terminal. Test: tests/robust.sh cases 5, 6.
