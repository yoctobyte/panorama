# Theming branch: implementation and review

2026-11-29, IDEAS 105 and 109. Built on `theming`; reviewed and merged to
main 2026-11-30 (d32b960), also run on a QEMU DRM console (see below).
The theme describes the desired desktop, including features still to come.
Unsupported requests stay in YAML and in `panorama-theme wants`, with the
current desktop as fallback.

## What changed

- Settings controls, notices, search, edge-bar surfaces, notifications,
  monitor and task overlays now use shared widget bodies and theme colour
  keys. Existing geometry and hit testing stay with the components.
- Removed bars.c's duplicate rectangle/text renderer in favour of ui.c.
- Added `src/apps/canvas_app.c`: the same widgets, paints, gradients,
  rounded corners and bevels draw into the bundled apps' pixel buffers.
  Clock, help and notifications use it and share theme roles.
- Added `theme generation=N<TAB>directory` to the state socket. Existing
  apps reload/repaint when the compositor changes theme or reloads an
  edited file, including an atomic editor save. `builtin` represents safe
  mode. No app restart or polling is needed.
- Rounded gradients clip correctly on both canvas backends. Scrollbar
  thumbs have theme bevels and stay inside their tracks at the end.
- Refined Win95: classic flat captions, grey active buttons, square bevelled
  scrollbar thumbs, cream tooltips, readable selected/destructive labels.
- Refined Ubuntu: aubergine desktop, rounded dark surfaces, explicit active
  captions, bright orange focus/slider accents and a deeper orange behind
  white selected labels.
- Toolkit appearance requests (`apps.*`) and `font.mono` now join the wish
  report rather than silently appearing implemented.

## Preview

Use the labelled reference build (`nice -n 15 make -j6`). These commands
render with pixman headless, without touching a running desktop:

```sh
tools/theme-shot win95 "$PWD/work/theming/win95-gallery.png"
tools/theme-desktop win95 work/theming/win95
tools/theme-shot ubuntu "$PWD/work/theming/ubuntu-gallery.png"
tools/theme-desktop ubuntu work/theming/ubuntu
```

`theme-desktop` writes desktop, bars, settings and search scenes, plus a
log. It uses its own session bus and configuration. The build and images
are disposable under `work/theming/`, outside git.

## Validation

- `make test`: layout tests, rounded gradient pixel contracts and scrollbar
  bounds (horizontal, vertical and tiny tracks).
- `make check`: headless state/input, apps, recovery, update, bars and theme
  integration checks. The theme test now checks app pixels before/after an
  atomic save and verifies that the help app keeps its PID.
- `tools/look-compare work/theming/before/panorama`: desktop, menu, settings,
  bars, search and tray match the pre-branch default screenshots exactly.
  Monitor differences are in live numbers/graph data.
- Full app scenes for help and notifications also match their pre-branch
  screenshots pixel for pixel (`work/theming/compare-apps.log`).
- Gallery and real desktop scenes inspected for both themes.

- QEMU console (2026-11-30, virtio-gpu, pixman): win95 draws on DRM/KMS;
  an atomic save switches live to ubuntu, help app keeps its PID. Over a
  9p share the edit was not seen; fixed 2026-12-04 by a stat poll next to
  inotify (bug-theme-reload-netfs), rerun on 9p ok.

These checks use the gcc reference build. They do not establish pxx
buildability or physical display/GPU behaviour. No installed build or
running user session was changed.

## Remaining wishes

This is a themed rendering pass. It is not yet a complete replacement of
the shell's containers or its custom adaptive layouts. In particular:

- `feature-theme-skin-containers`: Win95 taskbar/start menu, Ubuntu top
  bar/dock/activities and their requested interactions.
- `feature-theme-server-frames` (done 2026-12-04): src/frame.c; left: `feature-theme-frame-states`.
- `feature-theme-fonts` (done 2026-12-04): font.ui for the shell and the apps, font.mono for the terminal Panorama starts.
- `feature-theme-artwork` (done 2026-12-04): theme images, 9-slice widgets,
  icons and notification pictures on the apps' canvas. Left:
  `feature-theme-icon-themes` (a theme's own icon theme, apps.icon_theme).
- `feature-theme-toolkit-appearance` (done 2026-12-04): env for started apps and the pointer; left: `feature-theme-settings-portal`.
- `feature-theme-component-metrics`: remaining renderer-owned sizes and
  content layouts, quick-settings sliders and other composite widgets.
  Theme metrics already apply to catalogue widgets; custom app/shell text
  still uses its existing adaptive sizing.

The existing snapshot dimming/age marker and generated fallback-icon
palette also remain on their original render paths. Do not call these
last custom renderers a completed conversion of every pixel to widgets.
