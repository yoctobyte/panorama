# Panorama: technical base

Settled with the user (2026-11-26). The user interface itself is worked
out in IDEAS.md and CONCEPT.md.

## Ground rules (2026-11-26)

- A project of its own. The aim is the user interface: the desktop we
  want, designed without restrictions.
- It uses everything modern: the GPU, Wayland, Mesa/Vulkan, 3D. A
  "brainless" fallback (software rendering, no effects) only has to work,
  not shine.
- It ignores what Rainyday and Nodisx can do today; they catch up. That
  makes the desktop a stress test for pxx and Rainyday.
- Developed on one desktop machine, nested inside its running desktop;
  also run on other hardware (an AMD Radeon box on stock Alpine) and in
  QEMU and VirtualBox VMs. The target is real hardware with Panorama as
  the only desktop.

## Development machine

- An NVIDIA GTX 1660 Super (driver 580, with nvidia_drm modesetting), one
  4K screen at 60 Hz; Vulkan (libvulkan 1.4) and Mesa 26 are there.
- Ubuntu 26.04 running GNOME (Mutter) on Wayland, with Xwayland.
- gcc and clang; no wlroots installed and no Rust.

Living next to GNOME, in two stages:

1. **Nested**: the compositor runs as a window inside the GNOME
   session (a Wayland client of Mutter) and its apps open inside that
   window. All daily development happens there, with nothing to switch.
2. **Own session**: on a VT of its own (Ctrl+Alt+F3), straight on
   DRM/KMS through logind, so the screen is really its own. The same code
   with another backend; GNOME keeps running on its VT.

## Architecture

It is a Wayland compositor: apps draw into their own buffers (GPU memory)
and the compositor composes the screen. On a GPU, scaling, animating and
live tiles cost almost nothing, so the "real size vs scaled" problem
mostly becomes a design choice instead of a performance problem.

| Part | Choice (proposal) |
|---|---|
| Base | **wlroots** (C): backends for nested Wayland, DRM/KMS, headless; renderers for Vulkan, GLES2 and **pixman** (the software fallback, for free); Xwayland; layer-shell for our own bars |
| Renderer | Vulkan first; GLES as an alternative; pixman as the brainless fallback |
| Shell | our own C on top: layouts, focus, edge bars, status tile, animations |
| X apps | Xwayland |
| Video | a full-screen video goes straight to the display (direct scanout), skipping the compositor's GPU pass |

Not chosen:
- Smithay (Rust): pxx doesn't compile Rust yet.
- Our own compositor: we don't reinvent the wheel. We stay compatible
  (Wayland, Xwayland, the usual protocols), and what we make is the
  desktop on top.
- An X11 window manager: the scaling and input transforms fight X.

The UI (shell) stays its own layer over the compositor core, so it could
later move to another base.

## X: on an X server, and X11 apps (user, 2026-11-27)

The design (option A): Panorama runs on an X server through wlroots' X11
backend, as a window or fullscreen as the only X client; X11 apps run
inside it through Xwayland and are tiles like any app. A graceful
fallback that may come later (option B): an X11 window-manager mode that
manages a plain X server's own windows (XComposite, ICCCM/EWMH). B needs
the layout core split from wlroots, so wlroots-specific code stays at the
edges: window.c is the one place that knows whether a window is Wayland
(xdg) or X11 (xwayland.c); the rest asks it.

Notes from building it:
- SIGCHLD stays default: Xwayland waits for its own children (xkbcomp),
  and SIG_IGN is inherited. Apps are started with a double fork (init
  reaps them); scripts stop Panorama with `kill $PANORAMA_PID`.
- X11 apps are pinged only if they list _NET_WM_PING: wlroots pings any
  window, and xterm takes an unknown WM_PROTOCOLS message as "close".
- Every X11 window is told it sits at its screen's corner, full size; an
  X11 menu (override redirect) is drawn with its window at its X position
  minus the window's.

## No monolith: helpers are processes (user, 2026-11-27)

"One bug in a helper app should not crash the desktop." The compositor
keeps what only it can do: windows, input, drawing its own UI. Whatever
gathers data, parses outside input or may hang runs as a small separate
process, talking to the compositor in text lines over a socket
(src/helper.c supervises: restart with backoff 1 s .. 30 s; while one is
down its part of the UI shows "-"). Actions run as spawned commands.

- panorama-status (src/helpers/status.c): quick settings (nmcli, wpctl,
  brightnessctl, /sys), the monitor (/proc, nvidia-smi or amdgpu sysfs),
  per-app process trees. Built.
- panorama-icons (src/helpers/icons.c): finding and rasterising icon
  files (PNG via libpng, SVG via nanosvg) into a cache of raw pixels in
  the runtime dir; the compositor only reads raw pixels with a checked
  header (src/icon_cache.h). Built.
- panorama-index (src/helpers/index.c): desktop files and the walk of
  home, as plain lists in the runtime dir (src/index_files.h) for search
  and the bars. Built.
- Still in the compositor, small and bounded: listing the home folder for
  the west bar; freetype for our own font.
- panorama-bus (src/helpers/bus.c, sd-bus): the notification server and
  the tray (StatusNotifierWatcher and host), when the names are free; it
  sends the compositor plain lines, tray pixmaps go through the icon
  cache. Built.
- panorama-prio (src/helpers/prio.c): foreground priority. Apps start in
  their own systemd user scope (panorama.slice/panorama-app-*.scope); the
  compositor says once a second which process is front, visible or hidden
  (only changes), and the helper sets the scope's CPUWeight and IOWeight
  through systemctl --user (400 / 100 / 25). Built.

## The app canvas (IDEAS 90, user 2026-11-28)

Every app is told one size, the canvas: the screen's shape, at most 1080p
(4K and 1440p: 1920x1080), buffer scale 1 (`shell_canvas()`). Panorama
scales it into tiles and up to the screen, so nothing reflows when a tile
changes size, and a 4K screen shows apps at 1080p proportions. The safe
fallback for now; smarter choices later (ticket feature-canvas-choices).

## Grid state for apps (IDEAS 89, user 2026-11-28)

Apps are told they are full screen size and scaled into tiles, so their
size says nothing about where they sit; old window states (minimized) do
not fit either. The API is plain text on a Unix socket, independent of
the display system (user: "don't tie into Wayland"; Panorama must also
run on X or anything else). The panorama-state helper serves it at
`$PANORAMA_STATE` (set for every app); the compositor sends it the whole
state when it changes (src/state.c), the helper sends each watcher only
what changed. Format: the top of src/helpers/state.c.

Settings portal (theme -> apps, feature-theme-settings-portal):
panorama-bus is an org.freedesktop.impl.portal.Settings backend when it
owns the session's names (not nested); appearance.c sends it the theme's
values as `setting` lines. xdg-desktop-portal picks it for
XDG_CURRENT_DESKTOP=Panorama through data/xdg-desktop-portal (installed
by tools/plexus-vt gdm-install on the development machine). tests/portal.sh runs a real portal on a
private bus.

Native mirrors (optional; the socket stays the reference,
src/state_mirror.c): a Wayland app can follow one of its toplevels
through Panorama's own protocol, panorama-tile-v1
(protocol/panorama-tile-v1.xml: `get_tile(xdg_toplevel)`, then a `state`
event with the same `win ...` line on each change); an X11 app finds the
line in its window's `_PANORAMA_TILE` property (STRING). Tested by
tests/mirror.sh.

    $ echo 'get self' | nc -U -q1 $PANORAMA_STATE
    layout screen=WL-1 size=3840x2160 mode=auto level=optimal n=4 front_k=3 scene=custom
    win id=2 pid=4242 app=foot screen=WL-1 state=front focus=1 tile=2860x1609 area=55 cell=0,0,3 sub=0 render=full asleep=0 suspended=0 at=0,0
    done

Theme changes (105, 109): every watcher also receives
`theme generation=N<TAB>directory`. A new generation means reload the
theme, even if the directory is unchanged; `builtin` selects the safe-mode
built-in theme. Bundled apps repaint without restarting. Paths may contain
spaces (the tab is the delimiter).

Requests: `watch self | pid <n> | app <id> | all`, or `get ...` once.
Add `notes` (`watch self notes`, or `watch notes` alone) for the
notifications as `note id=.. urgency=.. time=.. default=0|1 icon=.. app=..` lines
with the summary and body after tabs; on the same connection `dismiss <id>`,
`invoke <id>` and `clear` act on them (the notifications app, 98).
States: front, tile, shared (a quarter), hidden, fullscreen, window (the
free layout). Native mirrors (a Wayland protocol, an X11 property, the
honest standard states such as xdg "suspended") can repeat the same data
later; the socket stays the reference.

Icons: any watcher may send `icon <px> <key>` (the key as `icon_key` in
src/icon_cache.h makes it) to have the compositor put an icon in the icon
cache; `icons generation=N` goes to every watcher and changes when one an
app asked for is there (or known missing). Panorama's apps do this for
icons they draw by name.

## Language: C (user, 2026-11-27)

**Panorama is written in C**, the same language as wlroots and the
rest of the stack. The earlier plan to mix Pascal, C and Nil Python is
dropped, at least for now.

Why:
- wlroots' API is C through and through (embedded `wl_listener`s,
  `wl_container_of`, macros); any other language needs a layer between.
- tinywl (wlroots' minimal compositor, ~1000 lines of C) is the starting
  point; the shell grows on it.
- A compositor runs every frame: no GC or interpreter pauses.
- Python would mean pywlroots (bindings, lagging wlroots, on CPython) or
  Nil Python (pxx: "python-ish, known to have plenty of issues").

Python may come back later for configuration or the bars' contents.

**pxx** builds the shipped Panorama: one language for the whole stack,
compiled from source. **gcc** builds the same source as a clearly
labelled reference (the oracle), so the shell can keep moving while a
pxx gap is with pxx. The source never changes to suit either compiler.

**All source is fair game.** Every upstream source can be pinned, compiled
in, changed, trimmed or merged where that suits the desktop: wlroots,
libwayland, the GPU stack (libdrm, Mesa, Vulkan loader), input
(libinput, xkbcommon), fonts (freetype, harfbuzz). No meson or autotools
needed in the end: the build is a list of sources for pxx. Where pxx
stops on a source, that is a pxx bug report (the stress test).

## The no-workaround rule (the owner, for every pxx project)

- Panorama's code stays as it should be written. When pxx can't compile
  something (wlroots, Mesa, libinput...), we don't rewrite around it,
  don't hand-patch, and don't fall back to gcc for the shipped path.
- The gap goes to pxx as a minimal repro (SendMessage; pxx files the
  ticket). Meanwhile, work on another part: never idle, never fake it.
- "All source is fair game" means changing upstream for the desktop's
  sake, never to dodge a pxx bug.
- gcc only as a clearly labelled reference (oracle), never shipped.
- Pins: pxx by commit, upstream sources by URL + sha256. Blockers and
  pins go to the coordinating session, which keeps the shared board.

## Track: pragmatic (the owner, 2026-11-26)

Panorama is tested the quickest way: on the development machine's Linux, with NVIDIA's
driver, Mesa, and GNOME next to it. "Pragmatic" is about the choice of
test environment only; the no-workaround rule still holds in the code.
(The purist track, Nodisx, takes the desktop later.)

## Build: prior art to start from (pxx master)

- `tools/nodisx/lib/units-from-make.sh`: a `make V=1` log -> per-unit
  compile lines.
- `tools/nodisx/curl/record.sh`: records a dependency plus a program in
  one recipe; the pattern for wlroots' dependency chain.
- `tools/nodisx/README.md`: each recipe described.
- meson isn't covered yet: go via compile_commands.json
  (`ninja -t commands`).
- Coming: `PXX_NO_HOST_INCLUDE=1`, which shows the headers pxx's crtl
  lacks, so nothing leans on the host's /usr/include.
- Recipe help: ask the pxx project.

## Fallback B: panorama-x11 (feature-x11-wm-mode)

`panorama-x11` (src/x11wm.c, built where xcb, xcb-icccm and xcb-ewmh are)
is the window manager of a plain X server. It is for machines where no
Wayland compositor runs: an old driver, a remote X display, a thin client.

- It places the X server's own windows on Panorama's auto grid, using the
  same layout.c. The window in front is the big block; the others take
  cells or quarters.
- Windows are told their block's size and are not scaled. Scaled tiles
  would need a compositing manager (XComposite, with input sent to the
  scaled windows); that is not done.
- Dialogs and transients float in the middle of the screen.
- A click focuses a window and brings it to the front.
- Keys:
  - Super+Return: a terminal (`PANORAMA_X11_TERM`, else
    `x-terminal-emulator`, else `xterm`)
  - Super+Q: close the window
  - Super+Tab: the next window to the front
  - Super+F: full screen
  - Super+Shift+E: end
- Start it from `~/.xinitrc` (`exec panorama-x11`) or with `-s 'cmd'`.
  Test: tests/x11wm.sh (Xvfb).
