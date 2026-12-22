# A terminal that dies at start: try the next one

Created: 2026-11-29
Ideas: 91
Blocked-by: -
Owner: -
Summary: If the chosen terminal is installed but exits within a second without a window (broken GPU driver, missing library), start the next installed one.

Needs the launch to know its child (spawn double-forks today, apps are
not ours to reap): a pidfd, or the scope's state. Later, perhaps, a tiny
built-in terminal (a pty and our own text drawing) as the very last resort.

## Log
- 2026-11-29 filed from feature-always-a-terminal (what it left open)
- 2026-12-04 built (input.c): MOD+T's terminal is started on trial: its command is wrapped to write its exit status to a file in XDG_RUNTIME_DIR; a timer looks each second for up to 10 s while no window has come; an exit means the next installed terminal starts, with a notice ("X exited at start (status N): started Y"). No pidfd needed. A built-in pty terminal as a last resort: not done. tests/termfail.sh.
