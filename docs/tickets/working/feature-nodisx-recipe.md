# Nodisx: panorama-x11 as a pinned-source recipe, built on site by pxx

Created: 2026-12-22
Ideas: 115
Blocked-by: -
Owner: panorama
Summary: nodisx/ in pxx's tools/nodisx form builds panorama-x11 on the target with pxx for Nodisx's from-source userland (done, tested); the Wayland Panorama optional, later.

The owner's Nodisx plan (Nodisx docs/DESIGN.md 140c832, "Frankenstein
principle"): only pxx, the Rainyday core, busybox, Limine and a Linux
fallback kernel ship as binaries; everything else is built on the user's
machine from pinned sources. The ISO session (2026-12-22): Panorama is one of the
desktop choices, optional, not on the critical path; a Nodisx desktop is
X plus a window manager (Rainyday runs X fully). So the piece is
panorama-x11. Form (the ISO session): nodisx/ in the panorama repo, laid out like
pxx's tools/nodisx; Nodisx pulls it in by a pinned commit. Details:
nodisx/README.md.

Open:
- Path B (pxx tools/pathb) builds libxcb into its programs but exports no
  headers or archives and has no xcb-util-wm, so this recipe carries its
  own libXau, libxcb and xcb-util-wm at Path B's pinned versions
  (the ISO session's fallback). If Path B later exports a dev tree at /usr, the
  recipe can build against that instead.
- Later, optional: the Wayland Panorama (wlroots without Xwayland and
  gles2, pixman). Stand-in headers for a wlroots without Xwayland are
  drafted in work/noxwayland-wip (not committed).

## Log
- 2026-12-22 filed (the ISO session relaying the owner's plan).
- 2026-12-22 nodisx/panorama-x11: record.sh (host: configure + make V=1 of libXau 1.0.12, libxcb 1.17.0 core only, xcb-util-wm 0.4.2, xorgproto 2024.1 headers, xcb-proto 1.17.0's generated code; PKG_CONFIG_LIBDIR limited to what it built), onsite.sh (pxx only: 24 units --threadsafe, one static 233 KB panorama-x11 in /usr/bin), test.sh (tests/x11wm.sh on the pxx build under Xvfb: 5/5 ok, as gcc). xcb-util-wm's sha512 matches Arch's signed package.
- 2026-12-22 the owner: MIT ("as all our other projects"); LICENSE in from 5ee0ffc, record.sh copies it as COPYING.panorama.
