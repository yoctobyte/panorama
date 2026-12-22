# Touchpad gestures: pinch to grow, swipe for the overview

Created: 2026-12-04
Ideas: 26
Blocked-by: -
Owner: -
Summary: Gestures reach apps (pointer-gestures-v1: browsers zoom); MOD+pinch grows or shrinks the window under the pointer; a three-finger swipe up shows the overview, down goes back.

## Log
- 2026-12-04 filed from IDEAS 26 (the pinch half of it; the wheel half was built)
- 2026-12-04 built (input.c swipe_/pinch_/hold_*): pointer-gestures-v1 offered, gestures forwarded to the app under the pointer; a 3+ finger swipe up (60 units) shows the overview, down leaves it; MOD+pinch: each quarter wider grows, each fifth narrower shrinks the window under the pointer. tests/gestures.sh checks the global only: neither headless nor QEMU gives a touchpad. Owner: try on a laptop.
