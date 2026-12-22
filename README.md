# Panorama

A desktop for large screens and many apps: a Wayland compositor built on
[wlroots](https://gitlab.freedesktop.org/wlroots/wlroots), written in C,
with a shell of its own. Every running app stays in view as a live tile.
The app you work in gets the big block of a grid shaped like the screen,
and the others sit around it, small but live. A key or a click swaps them.
There is also a free layout, where windows overlap as on any other desktop.

**Status: experimental.** This is a study project, not a product. It was
written with heavy AI assistance (Claude, by Anthropic), steered and
reviewed by its owner. Expect rough edges and changes without notice. It
is also a stress test for [pxx](https://github.com/yoctobyte/pxx), the
compiler that is meant to build it in the end. Today it is developed and
tested with gcc.

## What it does

- **Layouts:** an auto grid, a free layout, five scenes (full screen, focus,
  focus with children, selected, overview), edge bars, and search
  (MOD+Space) for apps, windows, files, sums and commands.
- **Apps:** they draw at one fixed size, and Panorama scales the picture
  into the tile. X11 apps run through Xwayland.
- **Never stuck:**
  - Ctrl+Alt+T always opens a terminal.
  - Under its session script, Panorama restarts after a crash or a hang,
    in safe mode from the second time on.
  - After a GPU reset it draws again.
  - A new build can take over in place, keeping the layout.
- **More:** notifications, a tray, a clock with agenda, several screens and
  hot-plug, touch and touchpad gestures, keyboard layouts and input
  methods, a screen reader hook and a high-contrast theme, screen lock, and
  themes (including look-alikes of Windows 95 and Ubuntu).
- **panorama-x11:** the same grid as the window manager of a plain X server.
  It is simpler, with no scaled tiles, bars or overview.

How to use it: [docs/GUIDE.md](docs/GUIDE.md). The design log:
[docs/IDEAS.md](docs/IDEAS.md) (every idea, numbered),
[docs/CONCEPT.md](docs/CONCEPT.md) and [docs/TECH.md](docs/TECH.md). The
work log: docs/tickets/ (BOARD.md is the overview).

## Where it has been tested

- **Nested**, as a window inside GNOME (Ubuntu 26.04, NVIDIA): day-to-day
  development.
- **Headless**, in its own test suite (`make check`: about 35 scripts).
- **QEMU**, on the virtual machine's console (DRM/KMS, libinput, libseat):
  start, real key presses, touch, keyboard layouts, crash restart, safe
  mode, a simulated GPU reset, a clean exit (tools/qemu-check.sh).
- **Real hardware, briefly:** an AMD desktop running Alpine Linux, on the
  GPU through Mesa (radeonsi), including a real GPU reset. Not as a daily
  desktop yet.
- **panorama-x11:** on a virtual X server (Xvfb) only.

## Building (gcc, from a fresh clone)

Tested on Ubuntu 26.04 in a clean container. Other distributions need the
same libraries under their own package names.

```sh
sudo apt install build-essential pkg-config ninja-build python3-venv curl \
  wayland-protocols libwayland-dev libxkbcommon-dev libpixman-1-dev \
  libdrm-dev libgbm-dev libegl-dev libgles-dev libinput-dev libseat-dev \
  libdisplay-info-dev libudev-dev hwdata libfreetype-dev libpng-dev \
  libharfbuzz-dev xwayland libxcb1-dev libxcb-dri3-dev libxcb-present-dev \
  libxcb-shm0-dev libxcb-xfixes0-dev libxcb-xinput-dev libxcb-render-util0-dev \
  libxcb-composite0-dev libxcb-res0-dev libxcb-icccm4-dev libxcb-ewmh-dev
git clone https://github.com/yoctobyte/panorama.git && cd panorama
tools/ref-deps.sh   # fetches the pinned sources (deps/pins), checks each sha256,
                    # patches and builds wlroots 0.20.2 into work/ref/prefix
make                # -> work/build/ref/panorama and its helpers
```

- `tools/ref-deps.sh` gets meson from a Python venv under work/tools, so
  no system meson is needed.
- harfbuzz is optional: without it, text is drawn without shaping.
- libsystemd-dev is optional: it adds a small D-Bus helper.

**Run it:**

- Nested, inside a Wayland or X11 desktop: `make run`. Use
  `make run ARGS="-s 'foot'"` to start an app with it. Nested, MOD is Alt.
- With no screen at all (as the tests do):
  `WLR_BACKENDS=headless WLR_RENDERER=pixman work/build/ref/panorama`.
- On its own console: from a text login,
  `tools/panorama-session [minutes]`. This is the session script that
  restarts Panorama after a crash; Ctrl+Alt+Backspace ends it.

A terminal (foot, kitty, alacritty, xterm, ...) is the one runtime program
you will want. **Tests:** `make test` (unit tests) and `make check` (the
headless suite; it wants foot, xterm, xdotool, Xvfb and grim for some
scripts, and skips what is missing).

Building with pxx, and on site for the Nodisx installer, is described in
[docs/BUILD.md](docs/BUILD.md) and [nodisx/README.md](nodisx/README.md).

## Licence

MIT, see [LICENSE](LICENSE). Some parts keep their own licence:
- deps/patches/: patches to wlroots, under wlroots' MIT licence.
- nodisx/fetch.sh and nodisx/lib/units-from-make.sh: from pxx, MPL-2.0
  (marked in each file).
- The theme files: CC0 (marked in each).
- src/main.c started from wlroots' tinywl, which is CC0.

The sources fetched at build time keep their upstream licences.
