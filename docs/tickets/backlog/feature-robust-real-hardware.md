# Robust on real hardware: safe fallbacks everywhere (umbrella)

Created: 2026-11-28
Ideas: 91
Blocked-by: feature-always-a-terminal, feature-session-recovery, feature-safe-mode, feature-gpu-reset-recovery, feature-memory-protection, feature-xwayland-recovery, bug-nested-output-lost, test-robustness-headless
Owner: -
Summary: The goal: a featured window system that never leaves the user stuck: always a terminal, recovery from crashes, hangs, GPU resets and memory pressure.

User 2026-11-28: "i didn't set another goal but - featured window system but
with safe fallbacks. i.e. always allow terminal, auto-recover, etc.. if we
are to run this on real hardware, it should be robust".

Already there: panorama-session (watchdog on a heartbeat, time limit,
Ctrl+Alt+Fn back to GNOME, Ctrl+Alt+Backspace), helpers restart with
backoff, GPU memory full -> CPU drawing or exit 3, unresponsive apps
marked and killable, foreground priority in scopes.

This ticket is done when the ones it is blocked by are; the console tests
on real hardware wait on it.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
