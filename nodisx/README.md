# Panorama for Nodisx: built on the target by pxx

Nodisx (its docs/DESIGN.md, "the Frankenstein principle") ships
only a few binaries and builds everything else on the user's machine from
pinned sources. A Nodisx desktop is an X server plus a window manager the
user picks. Panorama's choice is **panorama-x11**: Panorama's grid as the
window manager of a plain X server (src/x11wm.c, src/layout.c).

The layout follows pxx's tools/nodisx. Nodisx pulls this directory in by a
pinned commit of the panorama repo.

| file | runs on | needs |
|---|---|---|
| `sources.lock` | | file, sha256, URL: the X libraries at the versions pxx's Path B pins |
| `fetch.sh` | the build host | curl (copied from pxx tools/nodisx, c8590b4ff3) |
| `lib/units-from-make.sh` | the build host | awk (the same copy) |
| `panorama-x11/record.sh` | the build host, once | gcc, make, python3, xz |
| `panorama-x11/onsite.sh` | the target | pxx, sh, xzcat, tar, sha256sum, cp |
| `panorama-x11/test.sh` | the build host | pxx, Xvfb, xterm, xdotool |

```
export NODISX_WORK=/data/tmp/nodisx
nodisx/panorama-x11/record.sh && PXX=pxx nodisx/panorama-x11/test.sh
# on the target:
DL=/sources PXX=pxx sh recipe/panorama-x11/onsite.sh /tmp/px11 /mnt/target
```

## panorama-x11

It is one program, linked from 24 units: libXau 1.0.12, libxcb 1.17.0 with
only its core protocol (every extension disabled), xcb-util-wm 0.4.2
(xcb-icccm and xcb-ewmh) and panorama-x11's own two files. It uses
xorgproto 2024.1's headers. xcb-proto 1.17.0 is in the list because
libxcb's protocol code (xproto.c, bigreq.c, xc_misc.c and their headers)
is made from its XML by a python generator. That happens at record time,
and the output travels in `gen.tar`, alongside each configure's config.h
and the headers the libraries make at build time.

- **Recorded:** `record.sh` runs each configure and one `make V=1` with gcc
  on the build host. It sees only the packages it built itself
  (PKG_CONFIG_LIBDIR), so nothing from the host leaks in.
- **On site:** `onsite.sh` unpacks the tarballs, checking their sha256 and
  reading them from DL, never the network. It puts the headers in place
  and compiles each unit with
  `pxx --emit-obj --function-sections --shared-runtime --threadsafe`
  (libxcb takes a pthread lock). `pxx --link` then makes a static
  `panorama-x11`, which is installed as /usr/bin/panorama-x11.
- **Tested:** `test.sh` runs Panorama's tests/x11wm.sh on the pxx build
  under Xvfb: the grid, click to front, Super+Q, a second WM refused,
  Super+Shift+E. All five checks are ok (2026-12-22, with pxx stable from
  pxx's stable_linux_amd64/default), the same as the gcc build.

**Runtime needs** on the installed system:
- an X server (Path B's Xorg);
- a terminal for Super+Return: `PANORAMA_X11_TERM`, else
  `x-terminal-emulator`, else `xterm`.

Nothing else is needed: no fonts, because panorama-x11 draws only
borders, and no D-Bus.

**Licences:** libxcb, libXau, xcb-util-wm and xorgproto are X11/MIT-style
(their COPYING files are copied into the recipe and installed under
/usr/share/licenses/panorama-x11). Panorama's own licence: see the
ticket feature-nodisx-recipe.

## Later, optional: the Wayland Panorama

Panorama itself, on wlroots 0.20.2 built without Xwayland and gles2: the
pixman renderer and DRM dumb buffers, so no Mesa. That needs wayland plus
libffi, libdrm, pixman, xkbcommon plus xkeyboard-config, libinput (with
libevdev, mtdev and a libudev), libseat, libdisplay-info and freetype.
harfbuzz is C++, so it would come from the gcc built on site; Panorama
builds without it. Not on Nodisx's critical path (2026-12-22).
