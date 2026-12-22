# Power buttons without systemd too

Created: 2026-11-29
Ideas: 97
Blocked-by: -
Owner: -
Summary: Power off, restart, suspend and hibernate through panorama-power: systemd, logind, or a passwordless doas/sudo rule; only what the machine can do is shown.

User 2026-11-29 (after trying the ford demo): "what are missing are the power buttons. power off, restart, sleep/suspend, hibernate"

## Log
- 2026-11-29 done: tools/panorama-power (check: what works; failures print a reason that Panorama shows as a notice); status helper reports a mask; east bar: Suspend / Hibernate on one row, Log out / Restart / Shut down below, each asks "Sure?" first. Demo: doas + /etc/doas.d/panorama.conf. Not pressed for real on plexus; to try on ford.
- 2026-11-29 Alpine VM (demo overlay): check as demo = "poweroff reboot suspend" (no swap: no hibernate); doas -C: poweroff, reboot, tee /sys/power/state permitted, other tee targets and sh denied; panorama-power reboot as demo rebooted the VM cleanly through OpenRC.
