# Theming plan (IDEAS 105)

Current implementation on `theming`: [branch progress](theming/PROGRESS.md).
The owner's platonic theme/branch rule is IDEAS 109; pending core features
remain declared in theme files and tracked as wishes.

User 2026-11-29: "prepare for theming. so, we already have freestyle mode.
we also have a set of common widgets/functionality... so, what i'd like is,
a sis agent put on the artistic job. mimic ubuntu+gnome ui, mimic windows
95, etc. but for that we need some abstractions. ... just plan and prepare
for it, at least write down the plan."

The aim: an artist (a sister agent) can make Panorama look like Ubuntu with
GNOME, like Windows 95, or like anything else, **by editing theme files
only**, and can see the result headless without touching C. This plan gives
the abstractions that make that possible and the order to build them in.

## Where we are (2026-11-29)

- **Colours:** about 130 ARGB values written into the code, in 13 files
  (bars.c 39, notify.c 15, apps/clock.c 14, monitor.c 11, search.c 9,
  apps/notify.c 9, apps/help.c 8, config.c 7, menu.c 6, tasks.c 5, ui.c 4,
  render.c 4 as float colours, apps/client.c 2). Sizes are worked out
  separately in each file (`u = height / 2160` or `/ 1080`).
- **Drawing:** two paths that know nothing of each other:
  - the compositor draws with wlroots render passes (`ui_rect`, `ui_text`,
    `ui_icon` in ui.c, plus local copies in bars.c and render.c);
  - Panorama's own apps draw CPU pixels (`app_fill`, `app_text` in
    apps/client.c).
- **One look:** flat dark rectangles with a blue accent. There are no
  bevels, rounded corners, shadows, gradients or images anywhere.
- **No window frames:** apps draw their own title bars (client-side
  decoration); Panorama draws only a focus outline. A Windows 95 look
  needs Panorama's own title bars.
- **Places are fixed:** the edge bars (west: files and running apps,
  south: favourites, east: system), the grid tiles (clock, help,
  notifications, monitor, settings, tray), popups (search, window menu),
  notices. Nothing stays on screen: a taskbar or a dock cannot exist yet,
  and nothing takes screen space away from the layout.
- **One font file**, no font sizes per role, the default xcursor theme. The
  apps get no theme settings.

## The abstractions

Five layers. Each lower layer knows nothing of the ones above it.

### 1. Tokens: what a theme is made of

A theme is a folder: `~/.config/panorama/themes/<name>/` (the user's),
`<build>/themes/<name>/` (shipped next to the binary) or the source tree's
`themes/`. In it, `theme.yaml`: a YAML subset (decision 1) with nested
maps, lists (`[a, b]` or `- a` lines), quoted or plain values and
comments. Not supported, and reported: anchors, block text, lists of maps.
`inherit: <theme>` starts from another theme.

Every value has a name for its **role**, never for where it is used
(`color.surface`, `size.text`, `shape.bevel`). Component keys follow their
role: when a theme sets `color.surface` and not `menu.surface`, the menu
takes `color.surface`; a theme that sets neither gets today's menu. A few
roles restyle everything, and one component can still be tuned.

```yaml
inherit: panorama
color:
  desktop: "#008080"
  surface: "#c0c0c0"
  accent: "#000080"
  text: "#000000"
shape:
  bevel: raised          # none | raised | sunken
  radius: 0
  shadow: none           # none | hard | soft
frame:
  mode: auto             # app | auto | panorama
  title_bg: { gradient: ["#000080", "#1084d0"] }
desktop:
  background: { gradient: ["#77216f", "#2c001e"], direction: vertical }
```

Colours: `"#rgb"`, `"#rrggbb"`, `"#rrggbbaa"`, `"#rrggbb 70%"`. Write them
quoted (YAML reads an unquoted `#` as a comment; Panorama is lenient and
says so). Sizes are pixels **at 1080 lines**, scaled to the screen. A
paint is a colour, a gradient (`{ gradient: [a, b], direction: vertical }`)
or an image (`{ image: file.png }`, beside theme.yaml).

`panorama-theme schema` lists every key with its default and role; the
defaults are the built-in `panorama` theme, which is today's look exactly.
The full example themes are `themes/win95` and `themes/ubuntu`.

### 2. A canvas: one drawing interface, two backends

A small interface, `struct canvas` (src/canvas.h): `rect`, `rect_rounded`,
`gradient` (vertical or horizontal), `line`, `bevel(box, raised|sunken)`,
`shadow(box)`, `text(font role, size, colour, max width, align)`,
`text_width`, `image(name or icon, box)`, `clip`.

- **Backend 1:** a wlroots render pass (the compositor). Rounded corners and
  shadows come from small textures, cached per size, made once on the CPU:
  wlroots' GLES2 and pixman renderers draw only rectangles and textures.
- **Backend 2:** a pixel buffer (Panorama's own apps, through client.c).

The same widget code then draws in the compositor and in the apps, so the
clock app and the east bar look like one system.

### 3. Widgets: drawn by the theme, used by the shell

A widget is a function `widget_<kind>(canvas, theme, box, state, content)`;
state is one of normal, hover, pressed, active (selected or on), disabled,
focused. The shell code says *what*; the widget code, following the tokens,
says *how*:

| widget | where it is used today |
|---|---|
| panel | the bar backgrounds, tiles of Panorama's own, menus |
| button | power, layout mode, Clear all, launchers in the clock |
| toggle / segmented | Grid / Auto / Free, the levels |
| list row (icon, label, detail) | files, running apps, notifications, search results |
| tile (icon over a label) | favourites |
| slider | volume, brightness |
| menu: item, separator, title | the window menu, later the start menu |
| text field | search |
| badge / pill | the snapshot age, counts |
| notice / toast | notice() |
| tooltip | (new) |
| frame: title bar, border, buttons | window frames (layer 4) |
| focus mark, drop target | the focus outline, the drag swap hint |

A `bevel = raised` theme makes every button and panel edge Win95 3D,
`radius = 12` with `shadow = soft` makes it Adwaita-like, with no change to
the shell. A theme may also ship **images for widgets** (9-slice PNGs:
`widget.button.png`, `widget.button.pressed.png`, ...): an artist can then
copy a look pixel for pixel without new code. Images, when present, win
over the drawn style.

How a 9-slice image is cut: the corners are a third of the image's
shorter side, drawn at their own size times the screen scale (a 30 px
image at 1080 lines keeps 10 px corners); the edges stretch along, the
middle both ways. Write it on a widget and state:
`panel: { image: panel.png }`, `button.pressed: { image: down.png }`.
PNG and SVG are read; until the compositor has a picture decoded it draws
the widget's style for a frame.

### 4. Skins: where things live

Today's places become one skin among others. A skin says, for each
**component**, which **container** shows it and where:

Components (what Panorama offers):
- running apps
- favourites / launcher
- files
- system (quick settings, power)
- clock
- search
- notifications
- tray
- the window menu
- workspaces / scenes
- the start menu (new: launcher, files and power in one menu)

Containers (how a component shows):
- `edge` (slides in when the pointer rests at a screen edge, as now)
- `dock` (always shown; takes a strip of the screen away from the layout)
- `popup` (opened from a button or key, closes on a click elsewhere)
- `tile` (a grid cell, or an app of its own, as the clock is)
- `none`

```
skin = panorama           # today
running   = edge west bottom
favourites= edge south
files     = edge west top
system    = edge east
clock     = app
search    = popup centre (MOD+Space)

skin = win95
taskbar   = dock south 30           # one strip: start, running, tray, clock
start     = popup from taskbar.start (favourites, files, system, power)
running   = taskbar middle (buttons with icon and title)
tray      = taskbar right
clock     = taskbar right
layout    = free                    # with frames from the theme
frame.mode= panorama                # title bars with min / max / close

skin = ubuntu
topbar    = dock north 32           # activities left, clock centre, system right
dock      = dock west 64            # favourites + running (Ubuntu's dock)
activities= topbar left -> overview
clock     = topbar centre -> popup (calendar, notifications)
system    = topbar right -> popup
layout    = free or auto
frame.mode= app                     # GNOME apps draw their own header bars
```

What this needs in the core:
- **Reserved edges:** a dock takes a strip off `shell_box()` so tiles and
  free windows avoid it; maximize and full screen respect it (full screen
  covers it, as now with the bars).
- **Components with their own state** (lists, the selection, the clicks)
  separated from their container (geometry, showing and hiding). bars.c
  holds both today: it splits into components + an edge container, with the
  dock and popup containers new.
- **Rules that hold in every skin:**
  - IDEAS 93: tiles out of focus take no app input; the right-click menu.
  - IDEAS 95 and 103: nothing steals an app's drag.
  - IDEAS 64 and 91: full screen is full; there is always a way out
    (Ctrl+Alt+T, the session).

  A skin chooses places, not behaviour.

### 5. Frames (server-side decoration) and the apps' own look

- **Frames:** `frame.mode = panorama` answers the xdg-decoration protocol
  with server-side decoration, so the apps stop drawing their own title
  bars. Panorama draws a frame with the theme's title bar, buttons and
  border around each window, at the window's scale: the frame belongs to
  the tile, so a small tile has a small frame or none. The buttons map onto
  what Panorama already does:
  - minimize: down to a miniature;
  - maximize: into the big picture / maximized (64);
  - close: close, or kill when it does not answer.

  Dragging the title moves (25); the border resizes (102). Apps that insist
  on their own decoration (GTK header bars) keep it; X11 apps get the frame
  too.
- **The apps' look:** themes set what toolkits read, for the apps Panorama
  starts:
  - GTK_THEME, the icon theme, XCURSOR_THEME and XCURSOR_SIZE;
  - an xsettings daemon for X11 apps;
  - the `org.freedesktop.appearance` colour scheme, through the portal;
  - QT_STYLE_OVERRIDE, or kvantum when installed.

  Done (2026-12-04, src/appearance.c): GTK_THEME, XCURSOR_THEME,
  XCURSOR_SIZE, QT_STYLE_OVERRIDE and ADW_DEBUG_COLOR_SCHEME (libadwaita)
  for the apps Panorama starts, set only when installed, else the values
  Panorama was started with; Panorama's own pointer follows the cursor
  theme. Apps already running keep their look until they restart. Still
  wishes: the settings portal (colour scheme, icon theme for other apps)
  and xsettings.
  Panorama's own icons (tiles, tray, notifications, its apps) already
  follow `apps.icon_theme` (done 2026-12-04): the icons helper looks there
  first (index.theme, what it inherits), then in hicolor.

  libadwaita apps follow only light or dark and the accent. That is a limit
  of GNOME, so a Win95 look stops at their window contents (the frame and
  the rest of the desktop still match).

## Making it artist-friendly (for the sister agent)

1. **Live reload:** Panorama watches the theme folder (inotify) and
   redraws at once; no restart, no build. On filesystems where inotify
   is blind (9p, NFS, sshfs) a 2 s stat poll catches the edit instead. MOD+U stays for code changes.
2. **A gallery:** `panorama --gallery` (headless) draws every widget in
   every state, every component in its skin, a frame active and inactive,
   in a light and a dark sample. Then `tools/theme-shot <theme>` writes
   `gallery.png`, and a desktop scene (`desktop.png`: a few apps, the bars,
   a menu open) with the real apps, all on the CPU. The artist works from
   these images and compares them with reference screenshots.
3. **A checker:** `tools/theme-check <theme>`:
   - unknown keys (typos);
   - text contrast (WCAG AA for `text` on `surface`, `text` on `accent`);
   - missing images;
   - sizes that do not fit at 720p and at 4K.
4. **A brief** for the sister agent (docs/theming/HANDOVER.md, an internal
   file that is not in the public repository; written when
   layers 1-3 exist):
   - what they may touch (themes/ only; new widget images; no C);
   - how to test (gallery, check, live on plexus via MOD+U only for code);
   - the references to match;
   - what not to copy (below).
5. **Look, not trademarks:** mimic the style (colours, bevels, layout,
   proportions), never ship logos, the Windows flag, Canonical's marks or
   Microsoft's fonts. Free stand-ins exist for each:
   - fonts: a free sans in place of MS Sans Serif, e.g. the "W95FA" font
     (OFL), Ubuntu font (UFL);
   - icon and cursor themes: e.g. Chicago95 (GPL), Yaru (CC-BY-SA, GPL).

   A theme names them as dependencies; it does not bundle anything with an
   unclear licence.

## Order of work

| step | what | changes on screen | size |
|---|---|---|---|
| 1 | tokens: theme.yaml loader; the built-in `panorama` theme = today's values; every colour and size in src/ and src/apps/ read from it | none (same look) | 1-2 days |
| 2 | canvas, with the two backends; ui.c, the local helpers in bars.c and render.c, and client.c move onto it | none | 1 day |
| 3 | widgets; the shell and the apps draw through them | none, then bevel, radius and shadow work | 2 days |
| 4 | live reload, gallery, theme-shot, theme-check | the artist can start (first themes: only tokens and widget images) | 1 day |
| 5 | components split from containers; reserved edges; dock and popup containers; skins | taskbars, docks, top bars become possible | 3-4 days |
| 6 | frames (server-side decoration) | Win95-style title bars | 2 days |
| 7 | the apps' look (env, xsettings, portal) | app contents follow where toolkits allow | 1 day |
| then | the sister agent: `ubuntu`, `win95`, and more | | theirs |

Steps 1-3 are a refactor with the same look: tests stay green; a headless
before/after screenshot compare (the gallery once it exists, the existing
tests' screenshots until then) shows that nothing moved. The sister agent
can start after step 4 on colours, fonts, shapes and widget images, and
after steps 5-6 on the full mimicry.

## Decisions (owner, 2026-11-29)

1. **Format:** "no css. rather yaml or so." A YAML subset, parsed by
   theme.c (no library).
2. **Behaviour:** "yes, behaviour changes where practical. also, a theme
   could request a behaviour we don't support yet." A theme says
   `behaviour.<key>: <value>` and `skin.<component>: <place>`. What
   Panorama can do, it does. A known key with a value it cannot do yet,
   or a key it does not know at all, is a **wish**:
   - logged;
   - noticed once on screen ("Theme win95: 14 wishes Panorama cannot do
     yet");
   - listed by `panorama-theme wants <theme>`, which is the backlog for
     the core.

   Panorama keeps today's behaviour for a wish.
3. **Frames:** "be intelligent about this." With `frame.mode: auto`
   (protocols.c `frame_wanted`):
   - `frame.never` / `frame.always` lists of app ids come first;
   - X11 apps get a frame (no window manager draws their title), unless
     their Motif hints ask for none (games, splash screens, browsers with
     their own);
   - Wayland apps that do not speak xdg-decoration (GTK, libadwaita) draw
     their own header bars and keep them;
   - apps that ask for server side, or have no preference (Qt, foot,
     kitty), get Panorama's frame;
   - apps that ask for client side keep theirs.

   `frame.mode: panorama` also asks the client-side ones to stop drawing
   their own; `app` is today. Full screen, maximized and small tiles
   (`frame.min_tile`) show no frame. The decision is made and logged per
   window now; frames are drawn in step 6.

## Built (2026-11-29): the groundwork

The owner: "only ground work. let sis fill in the rest ... rather we have
all preset widget stuff defined well", "laying out all foundations".

| part | where |
|---|---|
| YAML subset, inherit, role fallbacks, a value cache | src/theme.c/h |
| the schema: roles (color, size, shape), desktop, focus, drag, frame policy, apps | theme.c `schema[]` |
| **the widget catalogue**: 17 widgets (panel, title, item, button, row, tile, toggle, slider, field, badge, notice, tooltip, separator, scrollbar, titlebar, frame_button, frame_border) × their states (normal, hover, pressed, active, disabled, focused) × 22 properties (bg paint, fg, fg_dim, danger, accent, border, border_width, radius, bevel, light, dark, shadow ..., pad, height, text and icon size, align, image); about 500 keys, each following a role | src/widget_def.h, theme.c `catalogue[]`, `state_roles[]` |
| per place: `<place>.<widget>[.<state>].<prop>` (menu, settings, bars, search, notify, monitor, tasks, status, help, clock, desktop); today's values kept per place until the theme sets the widget or its role | theme.c `component_defaults[]`, `resolve()` |
| behaviour and places (skin): what Panorama does today, what it can do; the rest are wishes | theme.c `behaviours[]`, `comps[]` |
| checker: typos, bad values, missing files, contrast of every widget state with text, wishes | `panorama-theme check / wants / dump / schema / list` |
| the compositor: the theme from the settings (Theme row) or PANORAMA_THEME; live reload; safe mode = built-in; PANORAMA_THEME_DIR for the apps | src/theme_live.c |
| canvas: rect / text / image backends; gradient, rounded, bevel, border, shadow on top | src/canvas.c/h, src/canvas_wlr.c |
| every widget drawn from its keys (bevels sink when pressed or chosen) | src/widget.c/h |
| the widget gallery: every widget in every state, by the real compositor | src/gallery.c, PANORAMA_GALLERY=1, `tools/theme-shot THEME [out.png]` |
| frame policy (decision 3) | protocols.c `frame_wanted`; drawn by frame.c |
| in use: the window menu (widgets), the desktop, focus and drag (tokens), the settings tile (tokens) | menu.c, render.c, config.c |
| test themes: win95, ubuntu (the owner: "a good pair of testing") | themes/ |
| tests | tests/theme.sh (checker, wishes, inherit, desktop colour, live reload, gallery, schema) |

Same look: the default theme was compared pixel for pixel with the build
before (desktop, focus outline, window menu); the settings tile differs only
by its new Theme row.

Left open on purpose (stubs, each says so where it is):
- the apps' pixel canvas (src/apps): theme.c links into them as is;
- (done 2026-12-04) widget images (9-slice) and theme images on both
  canvases; rounded gradients;
- fonts per theme (font.ui);
- (done 2026-12-04) frames drawn (frame.c): the title bar, buttons and
  border from the theme's frame widgets. A frame is part of the window's
  picture: the app is sized as if framed on the whole screen, and a tile
  shows it scaled, frame and all (in tile render mode at full size).
  Buttons act (close_button and title_double_click behaviours honoured),
  the title and edge drag like a tile; none on full screen, maximized, or
  tiles narrower than frame.min_tile;
- (done 2026-12-04) docks, popups and taskbar containers (skins):
  `skin.taskbar: dock south|north N` (src/dock.c) is a strip that is
  always there and takes its room from the windows (full size, and an
  app's size, is the screen less the dock; bare full screen covers it,
  maximize leaves it). It holds Start (today: the edge bars, which hold the
  start menu's parts), a button per window in opening order (click: focus
  and back from minimize; on the active one `taskbar_click_active`), the
  tray and the clock; styled as the `taskbar` place (taskbar.panel.*,
  taskbar.button.*, taskbar.field.* for the clock). The edge bar on its
  side stays away. `skin.start_menu: popup south left` (src/startmenu.c):
  over Start, the favourites, Files, Find, Settings, then log out /
  restart / shut down (each asks "Sure?" first); keys Up/Down/Enter/Escape;
  styled as the `start_menu` place. `behaviour.mod_tap`: the modifier
  pressed and let go alone (under 600 ms, nothing else between) opens the
  start menu, the overview or search. `skin.topbar: dock north|south N`
  (GNOME): Activities (the overview), the date and clock in the middle
  (with `skin.notifications: in clock` a click opens the notifications),
  the tray and a system button (the edge bars' quick settings and power)
  right. `skin.sidebar: dock west|east N` (Ubuntu's dock): the favourites,
  then a button per running window with a dot (clicks as the taskbar's).
  Docks stay in the overview; side docks sit between the horizontal ones;
  styled as the `topbar` and `sidebar` places. `behaviour.desktop_icons:
  files` (src/desktop_icons.c): Home, then the XDG desktop folder's files,
  in columns from the work area's top left; a click selects, a double click
  opens with the "files" opener; styled as desktop.tile.*.
  `behaviour.clock_click: calendar` (src/calendar.c): a month popup at a
  dock's clock (arrows or Left/Right change the month, Escape closes);
  styled as the clock place.

## The sister's part

The brief (docs/theming/HANDOVER.md, internal, not in the public
repository): move the components onto the widgets, then make
themes. The foundations are there; everything drawn goes through
widget.c, every value through a theme key.
