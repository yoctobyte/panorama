# Panorama on a console in QEMU, scripted

Created: 2026-11-29
Ideas: 91, 92
Blocked-by: -
Owner: -
Summary: Boot a VM with plexus's own kernel and userland (read-only share), virtio-gpu; run panorama-session on its console; drive and check it over a socket: start, keys, crash/restart, safe mode, GPU reset trigger.

The console path (DRM/KMS, libseat, libinput) without risk, before each
spare-VT test on plexus. Borg's VirtualBox (used for the live ISO project) is the second
choice.

## Log
- 2026-11-29 filed: the user agreed to QEMU
- 2026-11-29 first runs: tools/qemu-console.sh (build/run) + tools/qemu-guest.sh. Panorama runs on the VM's DRM console (virtio_gpu, Virtual-1 1280x800, libseat builtin, udev, the session wrapper, clean poweroff); QEMU screendump shows the help and clock tiles. Gotchas: glvnd tries NVIDIA's EGL first (10 s; __EGL_VENDOR_LIBRARY_FILENAMES=.../50_mesa.json), no virgl -> WLR_RENDERER=pixman; foot needs >3 s on first start (font cache on an empty overlay). Left: scripted keys (monitor sendkey) and the crash/restart/reset cases as a test script.
- 2026-11-30 theme run: host-side screendump at guest marks (work/qemu/theme*/host.sh); win95 on the DRM console and a live switch to ubuntu both shown. Theme on the 9p share is not reloaded (bug-theme-reload-netfs); on the guest RAM disk it is.
- 2026-12-04 tools/qemu-check.sh: one boot covers start (state API on DRM, win95 taskbar screendump), a real key through libinput (monitor sendkey MOD+T opens foot), a crash and restart, a second crash and safe mode, Ctrl+Alt+Backspace as a clean end (no restart). All six ok on today's build (about 2-3 min; pixman, Mesa's EGL vendor first). Left: the GPU reset trigger case.
- 2026-12-05 tools/qemu-check.sh now 8 cases: also a touch tap on Start (virtio-multitouch-pci through QMP) and a real keyboard switching layout (us,de; MOD+Shift+Space); the guest waits up to 30 s for foot (bug-qemu-foot-flaky). 8/8 on 999cf91.
- 2026-12-09 the GPU reset case: PANORAMA_TEST_GPU_RESET=signal makes SIGRTMIN+3 lose the renderer once; tools/qemu-check.sh case 7 does it on the DRM console with foot up: a new renderer (CPU here), foot still listed, the screen 99.1% the same as before (the difference is the notice "The graphics were reset and recovered"). 10/10 on this build. All cases of the ticket now covered; a real GPU reset (amdgpu) stays for test-ford-alpine / the owner's console test.
