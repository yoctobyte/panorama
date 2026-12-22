# Panorama on fordprefect: stock Alpine, official kernel, real GPU

Created: 2026-11-29
Ideas: 91, 92
Blocked-by: -
Owner: -
Summary: Real hardware: ford (A10-7800, Radeon R7 360) with a plain Alpine install and its linux-lts kernel; Panorama (and wlroots 0.20.2) built there on musl; run from a VT, driven over ssh.

User 2026-11-29: "for real hardware testing on ford - yes, i think we
should focus on that, but also make ourselves easy - use a pretty
standard alpine install. official linux kernel even. and wire in
panorama. because that's the thing under test. later on the live ISO project can figure
out how to integrate it".

ford is shared (rainyday, the live ISO project); the ISO session schedules it and its reboots.
Asked the ISO session (2026-11-29) whether ford can netboot a stock Alpine so its
disk stays as it is. Package list sent there.

## Log
- 2026-11-29 filed; asked the ISO session for a turn
- 2026-11-29 the ISO session: ford netboots stock Alpine 3.24.4 (linux-lts 6.18.60, diskless; radeon+amdgpu modules, CIK on); ssh root with plexus's key; address from the latest "alpine up" report in the ISO session's ford cache; queue: rainyday, the live ISO project XFCE, then us; the ISO session reboots it.
- 2026-11-29 ready: tools/alpine-build.sh (Alpine 3.24.4 chroot on plexus: wlroots 0.20.2 + Panorama on musl, clean with -Werror; RUNTIME package list from ldd), tools/ford.sh (owner-only, not in the public repository) (vm | setup | run | stop | shot | log). Rehearsed on the same netboot in QEMU (overlay without the "alpine up" report): seatd + udev, DRM console, foot, Ctrl+Alt+T via a real key press, a SEGV restarted by panorama-session. Found and fixed: no font on Alpine (Noto lives in /usr/share/fonts/noto; now searched). Firmware: in the modloop already (Bonaire, radeon and amdgpu). Waiting for ford's turn.
- 2026-11-29 first run on ford (its LAN address, Alpine netboot, by ssh): Panorama on DRM, GPU drawing: radeonsi on bonaire (radeon kernel driver, GLES 3.2, Mesa 26.1.6), DVI-I-1 1680x1050, seatd + udev; auto layout with 5 foots (one in front, 4 tiles, help, clock); Ctrl+Alt+T via wtype; PANORAMA_TEST_GPU_RESET rebuilt the GLES renderer 3 times on the real GPU; a SEGV restarted by panorama-session. Found and fixed: foot's title bar blank after a renderer swap (its buffer already released, nothing to upload; now a moment inactive and back makes apps draw again). Screenshots work/ford/shot1-5.png, log work/ford/logs/. Not done yet: a real driver reset (radeon has no reset switch in debugfs; amdgpu has amdgpu_gpu_recover, needs radeon.cik_support=0 amdgpu.cik_support=1 on the kernel line: the ISO session's call), a human at the keyboard and mouse.
- 2026-11-29 amdgpu turn (the ISO session booted radeon.cik_support=0 amdgpu.cik_support=1): Panorama on amdgpu (DRM 3.64, R7 360) fine. Real reset via debugfs amdgpu_gpu_recover: the kernel reset the GPU (BACO, "VRAM is lost") but its resume failed ("failed to send message 15f", repeated): the driver itself stayed broken. Panorama: GL_CONTEXT_LOST seen, "GPU reset (innocent)", new GPU renderer made, then it hung (blocked in the broken driver); panorama-session killed it, restarted (safe mode from the 2nd), safe mode hung too (page flips go through the same driver), gave up after 3 restarts in 120 s and gave the console back, as designed. ssh kept working; ford needed a reboot. Logs: work/ford/logs-amdgpu/ (session logs, dmesg). So a real, *successful* driver reset is still untested (this card's amdgpu reset does not recover); our side did all it could.
- 2026-11-29 user: "prepare a user-testable install on ford. so, some demo applications, panorama. can be on default alpine." Built tools/ford-demo.sh (owner-only, not in the public repository) -> work/alpine-demo/ford.apkovl.tar.gz (the ISO session's ford overlay + Panorama's runtime + demo apps: firefox, mousepad, pcmanfm, imv, mpv, galculator, gnome-mines, htop, mesa-demos, xterm/xeyes/xclock; udev + seatd; user demo; Panorama autostarts on tty1 via inittab; text login on tty2, `panorama-start`; ~/Demo with a README of keys, a test video, screenshots; time zone Europe/Amsterdam). Rehearsed in QEMU (vm.apkovl, no report): boots in ~5 min (packages from the mirror), Panorama autostarts as demo; mousepad via Super+Space search with real keys; firefox, imv, galculator, xeyes (Xwayland) run. Found and fixed: Panorama never sent a fractional scale, so mpv computed a 0x0 viewport and died (now 1.0 for every surface at creation; test in robust.sh). VM-only: mpv's GPU output (no 3D in the VM).
- 2026-12-04 ford powered off by the owner for now; not needed at the moment.
