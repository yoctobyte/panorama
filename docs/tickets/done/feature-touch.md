# Touch screens

Created: 2026-12-04
Ideas: 47
Blocked-by: -
Owner: -
Summary: Touch goes to the app under the finger as touch; on Panorama's own parts (bars, tiles, popups, the desktop) and while locked a tap acts as a click and a drag as a drag.

## Log
- 2026-12-04 filed from IDEAS 47 (an open question, never ticketed). Default taken without the owner: yes, touch, as pointer emulation on Panorama's own parts.
- 2026-12-04 built (input.c touch_*): a touch screen is a seat capability; on an app the fingers go to it as wl_touch (multi-finger, the window's scale kept per point) and it gets the keyboard; on Panorama's own parts, while locked, and with search, a menu or a bar open the first finger is the pointer (tap = click, drag = drag). Tested in QEMU (virtio-multitouch-pci, QMP input-send-event): a tap on win95's Start opens the start menu (tools/qemu-check.sh case 5). Not tested: a real app's wl_touch (no touch client in the tests).
