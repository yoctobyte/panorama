# A dead GPU driver: tell the user and offer the way out

Created: 2026-11-29
Ideas: 91
Blocked-by: -
Owner: -
Summary: When the kernel's GPU driver itself stays broken after a reset, nothing on screen can work; panorama-session should notice (repeated hangs right after a reset), skip the useless restarts, and say "the graphics driver failed: reboot" on the text console (and in the log for ssh).

Seen on ford 2026-11-29 (amdgpu on a CIK card: reset, then "failed to send
message 15f"): three restarts that could not work, then giving up. Ideas:
read dmesg for the driver's reset failure; the text console may be dead
too, so also a wall message / a file for ssh users; on laptops perhaps a
second GPU.

## Log
- 2026-11-29 filed from the ford amdgpu test
- 2026-12-04 built (tools/panorama-session): after a crash or hang it reads the kernel log since the session started (journalctl -k, else dmesg; PANORAMA_KMSG for tests) for a failed GPU reset / a card off the bus / a wedged device (amdgpu, radeon, i915, xe, nouveau, NVRM Xid 79/119/154, ...), and Panorama's own "GPU reset: no new renderer". Then no restart: the message "the graphics driver failed: reboot" on the console, in the log, in ~/.cache/panorama/gpu-dead (for ssh) and by wall. A second GPU: not done. tests/robust.sh 3b.
