# Building Panorama

Panorama is C on wlroots (TECH.md). Two builds of the same source:

- **pxx**: the shipped build. Not there yet; gaps go to pxx as repros
  (TECH.md, the no-workaround rule).
- **gcc reference**: the labelled oracle, used meanwhile to develop the
  shell. Never the shipped path.

## Reference build

    tools/ref-deps.sh     # pinned upstream (deps/pins), sha256-checked, static, into work/ref/prefix;
                          # then our patches (deps/patches/<name>-<ver>-*.patch), each once
    make                  # -> work/build/ref/panorama
    make run ARGS="-s 'gnome-text-editor --standalone'"

Inside GNOME it runs nested, as a window. `WLR_BACKENDS=headless
WLR_RENDERER=pixman` runs it without a screen (tests).

On an X server (the design, user 2026-11-27): Panorama is then a window,
or fullscreen and the only X client (`xinit`). Inside a Wayland desktop,
force it with `env -u WAYLAND_DISPLAY WLR_BACKENDS=x11 make run`; test
with Xvfb: `Xvfb :77 & DISPLAY=:77 WLR_BACKENDS=x11 WLR_RENDERER=pixman ...`.

On its own console, next to GNOME (the testing set-up, user 2026-11-27):
Ctrl+Alt+F3, log in, then `~/panorama/tools/panorama-session [minutes]
[startup command]`. Ctrl+Alt+F2 / F3 switch between GNOME and Panorama,
Ctrl+Alt+Backspace ends Panorama. The script is the way out: a hang (no
heartbeat for 8 s) kills Panorama, and it always ends after [minutes]
(default 5; 0 = no limit). After a crash or a hang it starts Panorama
again (from the second time in safe mode), at most 3 times in 2 minutes.

On the development machine (an Ubuntu 26.04 GNOME desktop, IDEAS 101),
next to GNOME: `tools/plexus-vt check` (changes
nothing), `tools/plexus-vt install` (a copy of the build under
~/.local/lib/panorama and `~/.local/bin/panorama-vt`), then Ctrl+Alt+F3,
log in, `panorama-vt`. While it runs, `tools/plexus-vt update` builds,
installs and makes it update in place; `tools/plexus-vt back` returns to
the build before.

Update in place (IDEAS 100): MOD+U (or SIGUSR2) restarts Panorama into the
build at the path it was started from and keeps the layout. The new build
is tried headless first (a broken one is refused); the apps close (one
asking about unsaved work stops the update until MOD+U again) and come back
in their cells, the one in front with the focus. Apps restart: a shell in a
terminal starts fresh.

X11 apps run inside Panorama through Xwayland (started on the first X11
app; Panorama sets DISPLAY for what it starts). Each X11 window is a tile.

## Dependencies, kept minimal

Built from pinned source: wlroots 0.20.2 (static; nested, X11 and
headless backends, Xwayland, GLES2 + pixman renderers).

Taken from the system for now: libwayland, libdrm, xkbcommon, pixman,
EGL/GLES (NVIDIA or Mesa), gbm, libffi; for X11 and Xwayland the xcb
libraries (Ubuntu: libxcb-dri3-dev libxcb-present-dev libxcb-xfixes0-dev
libxcb-xinput-dev libxcb-render-util0-dev libxcb-composite0-dev
libxcb-res0-dev libxcb-icccm4-dev libxcb-ewmh-dev) and, at run time, the
Xwayland program; for the own console libseat-dev, libinput-dev,
libdisplay-info-dev (from the system for now, to be pinned). Build tools: gcc, make, ninja,
wayland-scanner, pkg-config; meson only for upstream, from a venv in
work/tools.

Left out until needed: the Vulkan renderer (needs glslang). Each of these
becomes a pinned source when its stage comes.

## Keys

MOD is Super; nested inside a desktop that keeps Super (GNOME), Alt
(`PANORAMA_MOD=super|alt`). `PANORAMA_SIZE=WxH` sets the nested window
(default 1920x1080), `PANORAMA_TERM` the terminal (foot).

| Keys | What |
|---|---|
| MOD+1..5 | Scenes: fullscreen, focus, focus with children, selected, overview |
| MOD+Space | Search: windows, apps, files (home, 4 levels), `2*(3+4)` sums, `> cmd` runs; Enter, Up/Down, Esc |
| MOD+Tab | Overview and back; click a tile there to bring it forward |
| MOD+P / ` | Swap with the previous app |
| MOD+= / MOD+- | Grow / shrink (hidden .. 4x4 .. fullscreen) |
| Ctrl+Alt+T | A terminal, in every state (the chosen one, else the next installed; none: a notice) |
| MOD+F | Full screen: the window alone, no edge bars (MOD+B still shows them); the app is told, as with its own F11 |
| MOD+Enter, MOD+click | Promote |
| MOD+drag | Move: snaps to the grid; drop on the main window to swap |
| MOD+wheel | Grow / shrink the window under the pointer |
| MOD+arrows | Move one cell |
| MOD+[ ] \ | Grid N down / up / automatic |
| MOD+C | Main block centred / top-left |
| MOD+S / MOD+K | Mark selected (scene 4) / child (scene 3) |
| MOD+T, MOD+Q | New terminal, close (MOD+Shift+Q: kill its process) |
| MOD+B | All edge bars: west (files, running), south (favourites), east (system); also a circle with the pointer; Esc hides. One bar: rest the pointer at its edge (1/4 s) |
| MOD+G | Grid / free layout (free: drag anywhere, wheel scales at the pointer) |
| MOD+A | Auto layout (the default) on / off: the grid follows the apps; on the front app MOD+= / MOD+- step everything (2x2 front) / optimal (3x3) / compact (4x4 on 5x5) |
| East bar (right edge) | Layout of this screen by mouse: Grid / Auto / Free; in auto also Everything / Optimal / Compact. The one at start: settings tile (MOD+,) |
| click a smaller tile | Swaps it with the big one (grid, auto); the app does not get that click |
| click a shared cell | Its apps come out side by side; setting "Open a shared cell": smart, repack (the least recent share a cell), grow (bigger grid) |
| MOD+M | Render mode of the focused app: default, full, tile, slow, snapshot |
| MOD+Shift+M | Default render mode: full, tile, slow, snapshot |
| App minimize / maximize | Down to a miniature / into the big picture, then maximized (the screen, edge bars reachable) |
| MOD+, | Settings tile: terminal, file opener, network/audio/task-manager apps, small-tile render, tiles at start; a click cycles the installed options; saved to ~/.config/panorama/config |
| MOD+U | Update in place: the new build, the same layout (the apps restart; a broken build is refused) |
| MOD+O | App to the next screen (Shift: the one before); MOD+drag across works too |
| MOD+N | The notifications app (panorama-notify) to the front; again: closes it. A new notification brings it up as a tile without taking the focus; in front: click opens (the app's default action), × dismisses, Clear all. Without the app: the built-in tile |
| MOD+Y | Tray tile (click: activate, right click: secondary); tray icons also in the east bar |
| MOD+I | Monitor tile (a click opens the task manager app): CPU, memory, GPU, network (2 minutes) |
| MOD+H | The help app (panorama-help) to the front; again: closes it. Without the app: the built-in key tile (`PANORAMA_NO_HELP=1` skips it at start) |
| MOD+Esc | Quit |

Render modes (51-58): *full* is told the screen size and scaled; *tile* is
told its tile size (reflows, less memory); *slow* draws ~2 frames/s while
small; *snapshot* sleeps while small and shows its last frame with its age.
The focused, fullscreen or big window is always live.

Tests: `tools/headless-test.sh '<client script>'` runs Panorama headless;
drive it with `wtype -M alt -k g -m alt` and take shots with `grim shots/x.png`.
System packages used: freetype (text), harfbuzz (optional: shaping for text beyond Latin, src/shape.c; without it such text still gets fallback fonts, unshaped), plus wtype/grim for tests only.

## Source

- `src/main.c`: setup, outputs, windows, popups (started from tinywl).
- `src/shell.c`: scenes, sizes, focus, promote; the layout glue.
- `src/layout.c`: the grid engine, pure C; `make test`.
- `src/render.c`: Panorama composes the screen: every app at full size,
  scaled into its tile; only what is on screen gets frame callbacks.
- `src/input.c`: keys, pointer, hit-testing through the scale, drag.

Notifications and the tray need the session-bus names, which a desktop
around a nested Panorama already owns. To test them, give the test its own
bus: `dbus-run-session -- tools/headless-test.sh 'notify-send hi; ...'`.
panorama-bus is only built where libsystemd (sd-bus) is installed.

No GPU: wlroots falls back to its pixman (CPU) renderer by itself; then
small tiles default to snapshots and there are no halvings. Try it with
`WLR_RENDERER=pixman tools/headless-test.sh '...'`.

Several screens: each has its own grid, scene, free mode and tiles; the
screen under the pointer is the current one (keys act there, the edge
bars and search show there). Headless: `WLR_HEADLESS_OUTPUTS=2`; nested:
`WLR_WL_OUTPUTS=2` (two windows).
