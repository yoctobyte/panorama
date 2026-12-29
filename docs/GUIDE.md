# Panorama: a user guide

Panorama is a desktop for Linux (a Wayland compositor) that keeps every
open app in view. The screen is a grid; the app you work in has a big
block, the others sit around it as live tiles, and a key or a click swaps
them. This guide is for using it day to day. Building it: BUILD.md. How it
works inside: TECH.md. Themes: THEMING.md.

Below, **MOD** is the Super key (the one with the logo). When Panorama runs
in a window inside another desktop, MOD is Alt instead.

The how-to answers the same questions from inside Panorama: MOD+Space,
then type `?` and your question.

## Starting it

- **As the only desktop, on its own console:** log in on a text console
  and run `tools/panorama-session 0` from the source folder (0: no time
  limit; without it, a first try ends after 5 minutes on its own).
  Ctrl+Alt+Backspace ends it; after a crash it starts again, the second
  time in safe mode. This is the main target: real hardware, Panorama
  alone.
- **Next to another desktop:** the same on a free console (Ctrl+Alt+F3);
  Ctrl+Alt+F2 and F3 switch between them.
- **From a login screen (GDM):** a *Panorama (test)* session entry;
  `tools/plexus-vt gdm-install` adds it (written for the development
  machine, an Ubuntu 26.04 GNOME desktop).
- **In a window inside another desktop:** `make run`. Good for trying things out.
- **On X11 (fallback):** put `exec panorama-x11` in `~/.xinitrc`. A simpler
  tiling window manager, without the Wayland-only parts.

Bringing over what you had open in GNOME: `panorama-continue` lists the
apps running in your other session; `panorama-continue --start` starts
them inside Panorama. Browsers and other single-instance apps are named
but not started; close them in GNOME first.

Ending: Ctrl+Alt+Backspace, or *Log out* in the power popup. Everything
Panorama started ends with it (`PANORAMA_KEEP_APPS=1` keeps the apps).

## The screen

- **The grid.** The screen is split into N × N cells that have the
  screen's shape. Each app covers a square block of cells. The app in
  front has the big block; MOD+= and MOD+- grow and shrink a window, and
  so does the scroll wheel with MOD held.
- **Layouts.** *Auto* (the default) picks the grid for you from the number
  of apps; MOD+A turns it on. MOD+[ and MOD+] make the grid smaller or
  larger by hand, and MOD+\ goes back to automatic. MOD+G switches to the
  *free* layout, where windows float and overlap, and back.
- **Scenes** (MOD+1 to MOD+5): 1 full screen, 2 focus (one big, the rest
  around it), 3 focus with children, 4 selected, 5 the overview.
  - Mark windows with MOD+S (selected, scene 4) and MOD+K (children,
    scene 3).
- **The overview** (MOD+Tab, or rest the pointer in the top-left corner):
  every window as an equal tile; click one to bring it forward.
- **Switching apps:** MOD+P swaps the app in front with the previous one.
  Hold MOD and press P again to go further back through the apps you used
  recently (Shift+P goes the other way), then let go.
- **When the grid is full**, cells are shared: four small apps share one
  cell. Clicking a shared cell opens it up (the *unpack* setting decides
  how).
- **Panorama's tiles**: the clock, notifications (MOD+N), the tray (MOD+Y),
  the monitor (MOD+I) and settings (MOD+,) are tiles in the grid like apps.

## Keys

| Keys | What they do |
|---|---|
| MOD+Space | Search: apps, windows, files, sums, `>` commands, `?` how do I |
| MOD+Shift+Space | Next keyboard layout |
| MOD+Tab | Overview and back |
| MOD+P or MOD+\` | Swap with the previous app (held: further back) |
| MOD+Enter, or a click | Swap into the big block |
| MOD+= / MOD+- / MOD+wheel | Grow / shrink |
| MOD+F | Full screen |
| MOD+drag | Move; drop on the big one to swap |
| MOD+arrows | Move one cell |
| MOD+[ / MOD+] / MOD+\ | Grid smaller / larger / automatic |
| MOD+C | Big block centred or top-left |
| MOD+1 .. MOD+5 | Scenes: full, focus, children, selected, overview |
| MOD+S / MOD+K | Mark selected (scene 4) / child (scene 3) |
| MOD+G / MOD+A | Layout: grid or free / automatic |
| MOD+M / MOD+Shift+M | Render mode: this app / back to the default |
| MOD+B | All edge bars; then the arrows and Enter |
| MOD+T | A new terminal |
| MOD+Q / MOD+Shift+Q | Close the app / kill it |
| MOD+H / MOD+I / MOD+, | Key help / monitor / settings |
| MOD+N / MOD+Y | Tiles: notifications / tray |
| MOD+O | The app to the next screen (or drag it there) |
| MOD+U | Update to a new build, same layout (apps restart) |
| MOD+L | Lock the screen |
| MOD+Alt+S | Screen reader on / off |
| MOD+F1 .. F4 | Window sets, when turned on (with Shift: send the app there) |
| Ctrl+Alt+T | A terminal, always, whatever state the screen is in |
| Ctrl+Alt+Backspace | End Panorama |

MOD+H shows this list on screen.

## Mouse, touch and touchpad

- **Click a tile** to focus it; a smaller one swaps into the big block.
- **Right-click a tile** for its menu: to front, duplicate, full screen,
  close.
- **Drag a window's edge** to resize it, or drag it with MOD to move it.
- **Edges:** push the pointer against an edge and rest it there to bring
  out that edge bar.
- **Corners:** rest the pointer in a corner.
  - Top left: the overview.
  - Top right: the power popup (lock, switch user, suspend, restart,
    shut down, log out).
  - Bottom right: the calendar.
  - Bottom left: the start menu (in themes that have one) or search.
  - A theme can turn corners off (`corners: off`).
- **Touch screens:** apps get touch as they would anywhere. On Panorama's
  own parts (bars, start menu, tiles, the desktop) a tap is a click and a
  drag is a drag.
- **Touchpad:** a three-finger swipe up shows the overview, down leaves
  it. Hold MOD and pinch out or in to grow or shrink the window under the
  pointer. Without MOD, pinches go to the app (browsers zoom).

## The edge bars

MOD+B brings out all of them, or push the pointer against an edge.
- **Bottom:** your favourites. The list comes from
  `~/.config/panorama/launch`, one app id per line (e.g. `firefox`,
  `org.gnome.Nautilus`).
- **Right:** the system bar. It has quick settings (volume, brightness,
  network), the layout choices and power.
- **Left:** places and files, and the apps that are running.

From the keyboard: after MOD+B, press Down, Right or Left to pick a bar.
The arrows then move along it, Enter opens the item, and Escape closes the
bar.

## Search, how-to and the local AI

MOD+Space opens search. Type to find:
- apps and open windows;
- files;
- sums (`12*7`);
- `>` followed by a command, to run it;
- `?` followed by a question, for answers from the how-to.

Questions starting with "how" also get how-to answers. The last row of a
`?` search asks a local AI model, when one runs on this machine. It finds
one by itself, in this order:
- `PANORAMA_AI_URL`;
- a local broker running as a systemd service, named by `ai_unit = NAME.service` in the config;
- Ollama;
- llama-server.

## Clock, agenda, notifications, tray

- **The clock** sits in a free cell. Click it for the full view: the
  month, uptime and load, and what is coming up. That is your agenda, the
  next systemd timers and cron jobs, the running services and any failed
  ones.
- **The agenda** is `~/.config/panorama/agenda`, one entry a line:

      2026-12-24 18:00 Dinner      (a date; the time may be left out)
      Mon 09:00 Stand-up           (every week; Mon .. Sun)
      daily 13:00 Walk
      # a comment

- **Notifications** collect in the notification tile (MOD+N). A normal or
  urgent one opens the tile by itself; it closes again when the last
  notification is gone.
- **Tray icons** live in the tray tile (MOD+Y). A right-click opens an
  icon's own menu.

## Window sets (workspaces)

Off by default. Turn them on with `workspaces = on` in the settings (the
row *Window sets (F1-F4)*).

- **Switching:** each screen then has four sets of windows. MOD+F1 to F4
  show one set; MOD+Shift+F1 to F4 send the app in front to that set.
- **What shows:** new apps open in the set you see. The layout, the
  overview, MOD+P and the taskbar only show the current set.
- **Reaching other sets:** windows of other sets stay reachable from
  search and the left bar. Bringing one forward switches to its set.

## Several screens

- **One grid per screen:** each screen has its own grid, scene and layout.
  MOD+O moves the app in front to the next screen, or drag it across.
- **Unplugging a screen:** its windows go to another screen. When the
  same screen comes back, they return to it with their layout.
- **Laptop lid:** closing it with another screen attached turns the
  laptop's own screen off; opening the lid brings it back. Without another
  screen, closing the lid suspends as usual.

## Locking, suspend, users, power

- **Locking:** MOD+L, or *Lock* in the power popup. It needs a screen
  locker: swaylock, gtklock, waylock or hyprlock.
- **Suspend:** before the machine sleeps, Panorama locks the screen
  (setting `lock_on_suspend`, on by default, when a locker is installed).
- **Switching users:** *Switch user* in the power popup locks your session
  and opens the login screen (GDM or LightDM).
- **Power:** suspend, hibernate, restart and shut down are in the power
  popup. They ask "Sure?" first; click again to confirm.

## Keyboard layouts and input methods

- **Where the layouts come from:**
  - Panorama's own config:

        keyboard_layouts = us, de(nodeadkeys)
        keyboard_options = caps:ctrl_modifier

  - otherwise the input sources you set in GNOME (the xkb ones);
  - otherwise the `XKB_DEFAULT_*` environment variables.
- **Switching:** MOD+Shift+Space switches every keyboard to the next
  layout. When there are several, the one in use shows in the clock and
  the status line.
- **Input methods** (e.g. for Chinese or Japanese) work in apps through
  the standard Wayland text-input protocol. The candidate list appears
  next to the text cursor.

## Accessibility

- **Screen reader:** MOD+Alt+S starts or stops Orca. Apps talk to it
  through at-spi. While a screen reader runs, Panorama also speaks its own
  notices, the search selection and the bar items you pick with the
  keyboard.
- **High contrast:** the *contrast* theme is white on black with a yellow
  focus and larger text. Panorama uses it by itself when GNOME's high
  contrast is on and you chose no theme.
- **Text scripts:** text in Arabic, Hindi, Chinese and so on draws with
  the right font, once that font is installed (Noto Sans Arabic,
  Devanagari, CJK).

## Themes

Pick one in the settings tile, or set `theme =` in the config:
- *panorama* (dark, the default);
- *win95*;
- *ubuntu*;
- *contrast*.

A folder in `~/.config/panorama/themes/` adds your own theme. While a
theme file is edited, it reloads live. See THEMING.md and
`panorama-theme`.

## Settings

The settings tile (MOD+,) cycles each row through the choices found on
this machine and saves at once. The file is `~/.config/panorama/config`,
with lines of `key = value`. Only what you change is written; anything
else is kept, including the `keyboard_*` lines.

| Key | Row in the tile | Choices (the first is the default) |
|---|---|---|
| terminal | Terminal | foot, kitty, alacritty, wezterm, gnome-terminal, ptyxis, konsole, xterm (installed ones) |
| files | Open files with | xdg-open, nautilus, thunar, dolphin, pcmanfm, nemo |
| network_app | Network settings | nm-connection-editor, gnome-control-center network, ... |
| audio_app | Audio settings | pavucontrol, gnome-control-center sound, pwvucontrol, helvum |
| monitor_app | Task manager app | gnome-system-monitor, plasma-systemmonitor, btop, htop, top |
| render | Small tiles render | full, tile, slow, snapshot |
| help_at_start | Key help at start | yes, no |
| monitor_at_start | Monitor at start | yes, no |
| unpack | Open a shared cell | smart, repack, grow |
| layout | Layout at start | auto, grid, free |
| auto_level | Auto level at start | optimal, everything, compact |
| clock_app | Clock app at start | yes, no |
| theme | Theme | panorama, win95, ubuntu, contrast |
| canvas | App canvas | 1080p, 900p, 720p, screen, front |
| big_blocks | Big blocks (grid) | one, marked |
| children | Children (scene 3) | shared, per_window, per_window_app |
| workspaces | Window sets (F1-F4) | off, on |
| lock_on_suspend | Lock before suspend | yes, no |

Some of these need a word more:
- **canvas:** how big apps draw. 1080p, 900p and 720p give apps that
  many lines whatever the screen, so 720p makes everything larger.
  *screen* is the screen's own size. *front* gives the app in front its
  block 1:1.
- **big_blocks = marked:** in the grid layout, the windows marked with
  MOD+S grow and shrink together.
- **children = per_window:** a MOD+K mark belongs to the window that was
  in front before, so scene 3 shows that window's own children.
  *per_window_app* also counts the app's other windows as its children.

Other files in `~/.config/panorama/`:
- `launch`: the favourites;
- `agenda`: the agenda;
- `themes/`: your themes.

## When something goes wrong

- **The terminal does not open:** Panorama tries the next installed
  terminal by itself. Ctrl+Alt+T always tries again.
- **Panorama crashes:** when started with `panorama-session`, it starts
  again by itself, from the second time in safe mode (drawing on the CPU,
  a plain grid). After three crashes in two minutes it stops, and the text
  console comes back.
- **The graphics driver fails:** the console and
  `~/.cache/panorama/gpu-dead` say so. Only a restart helps: `sudo reboot`
  from Ctrl+Alt+F3, or the power button. Ctrl+Alt+F2 may still reach
  GNOME.
- **Logs:** `$XDG_RUNTIME_DIR/panorama-session.log` (the last five are
  kept), or run with `PANORAMA_DEBUG=1` for more.
- **A newer build:** MOD+U updates in place and keeps your layout. Apps
  restart; one that asks about unsaved work holds the update until you
  press MOD+U again.
