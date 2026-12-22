# A runaway app must not freeze the desktop

Created: 2026-11-28
Ideas: 91
Blocked-by: -
Owner: -
Summary: Apps in panorama.slice get a memory ceiling (MemoryHigh) and a higher oom_score_adj than the compositor, so the kernel or systemd-oomd takes an app, not Panorama.

Through panorama-prio (it already manages the scopes). No root needed:
the user manager owns the slice; raising one's own processes'
oom_score_adj is allowed. Also: the compositor's own memory (mips,
snapshots) has a budget (71).

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: apps start with oom_score_adj = Panorama's + 200 (spawn, inherited by everything they start; no privileges needed); panorama-prio sets MemoryHigh=90% (PANORAMA_APPS_MEMORY, 'off') and ManagedOOMMemoryPressure=kill on panorama.slice (systemd-oomd runs here). Seen: slice properties set, app 300 vs Panorama 100. Test: tests/robust.sh case 7. Left: the compositor's own memory budget (71) stays its own ticket area.
