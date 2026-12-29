# The by-hand tests in the VirtualBox demo VM

Created: 2026-12-23
Ideas: 116
Blocked-by: -
Owner: -
Summary: One sitting at the VM covers most blocked by-hand tests: real DRM, two screens, demo apps.

The VM (owner-only tools/vbox-demo.sh, on the owner's test PC): stock
Alpine 3.24, diskless, Panorama on tty1 as user demo, VMSVGA with two
1280x800 screens (vmwgfx; a small layout helper lights the second, as
Alpine has no VBoxDRMClient), a USB tablet, packages cached on its disk
(boots without network in ~75 s). No 3D: EGL fails and Panorama draws
with pixman (the fallback, as designed).

Covers, in the VM:
- test-app-min-max-buttons (Firefox, mousepad, pcmanfm: GTK)
- test-attention-pulse (apps other than foot)
- test-quick-settings-clicks
- test-launch-from-search-nested (here on DRM, not nested)
- test-x11-apps-nested (xterm, xeyes, xclock; on DRM)
- test-slow-render-mode (pixman in a VM is slow already)
- two screens on DRM (test-two-screens-nested covers nested only)

## Log
- 2026-12-23 owner: the test VMs live on the test PC. VM built and checked headless: both screens in Panorama's layout, foot/clock/help drawn, offline boot from the cache. Found on the way: the Alpine build failed on musl (shape.c lacked stdint.h), and GitLab now serves libinput's archive bzip2-compressed (pins for generated archives now check the tar stream). Waiting for a sitting by the owner.
- 2026-12-29 a first pass by keyboard (the owner: polish, use as is): fixed Escape in the overview, the hole MOD+O left in it, app names (desktop Name=) in the overview and bars, the snapshot pill on every CPU-drawn tile, the settings tile at 1280x800, labels cut mid-letter (now an ellipsis), the system line. The pointer parts (min/max buttons, quick settings clicks, edge bars by pointer) still want a person.
