# Robustness checks in make check

Created: 2026-11-28
Ideas: 91
Blocked-by: -
Owner: -
Summary: Headless cases: Panorama killed (SEGV) and hung (STOP) under panorama-session; no font; a broken settings file; no terminal installed; a helper that crashes in a loop.

Each case says what must happen (restart, safe mode, a notice, a
default) and runs in a few seconds without a GPU.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: tests/robust.sh in make check, headless on the CPU renderer: crash loop (restarts, safe mode, gives up, logs kept), a hang, a clean end, safe mode, terminal fallback and none, oom scores, 5 GPU resets, Xwayland killed, no font (PANORAMA_FONT=none), a garbage settings file, a helper that crashes at once (backoff).
