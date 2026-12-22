# Auto-recover: restart Panorama after a crash, within limits

Created: 2026-11-28
Ideas: 91
Blocked-by: feature-safe-mode
Owner: -
Summary: panorama-session restarts a crashed or hung Panorama (at most 3 times in 2 minutes; the second time in safe mode), then gives the console back with the log.

Today it never restarts ("a crash loop must not hold the console"). Keep
that promise with a limit: count the restarts, back off, and stop.
Keep the last 5 logs (not one overwritten file); note where core dumps
go (coredumpctl). Apps are lost on a restart until
feature-restart-keeps-apps.

## Log
- 2026-11-28 filed for the robustness goal (IDEAS 91)
- 2026-11-29 done: panorama-session restarts after a crash or a hang, at most 3 times in 120 s (PANORAMA_RESTARTS), safe mode from the second restart; no restart after a clean end, the time limit or status 3; keeps panorama-session.log.1..5. Test: tests/robust.sh (crash loop: 4 runs then gives up; hang once: killed, restarted, clean end). Core dumps: coredumpctl (systemd-coredump), not handled here.
