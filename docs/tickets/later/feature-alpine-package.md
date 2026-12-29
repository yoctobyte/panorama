# The Wayland Panorama as an Alpine package

Created: 2026-12-29
Ideas: 117
Blocked-by: -
Owner: -
Summary: An APKBUILD: Alpine supplies Mesa, libinput, seatd, Xwayland; the patched wlroots 0.20.2 stays static; session script and a terminal included.

After the pxx + Rainyday release (31 December / 1 January); Panorama is at
most a preview there.

- APKBUILD: depends on Alpine's Mesa, libinput, seatd, Xwayland, xkeyboard-config,
  fonts, a terminal (foot); builds wlroots 0.20.2 with deps/patches static, as
  tools/alpine-build.sh does now (it runs rootless too, so seven can build it).
- Installs panorama, its helpers and panorama-session.
- Test on Linux first (QEMU, tools/qemu-console.sh / the VirtualBox demo VM),
  then on Rainyday with virtio-gpu.
- Heavy builds on seven during the holidays; plexus below 100% CPU.

## Log
- 2026-12-29 owner (via poke): direction approved; file only, work after the release.
