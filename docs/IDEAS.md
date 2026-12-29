# Panorama: the idea log

Every idea, the user's (**U**) and Claude's (**C**), numbered for good,
so they can be pointed at ("yes to 14, no to 22"). Nothing is deleted:
a rejected idea stays, marked as rejected, and so does why.

Status:
- **in**: liked by the user, part of the concept.
- **?**: not judged yet.
- **out**: rejected.
- **later**: kept for later.

## Screen and layout

| # | By | Idea | Status |
|---|---|---|---|
| 1 | U | Built for 4K screens and multitasking. | in |
| 2 | U | Two basic modes: fullscreen, or side by side with all active apps. Switching between them is very easy. | in |
| 3 | U | By default, with nothing else running, one quarter of a 4K screen shows system info (time etc.). | ? |
| 4 | U | Focus: one app on ~3/4 (e.g. a video), all others scaled down around it, so the overview stays. | in |
| 5 | U | Dynamic focus: the screen gives the most room to what you work on. | in |
| 6 | U | Grids keep the screen's aspect ratio: 2x2, 3x3 up to 5x5 (perhaps other shapes). | in |
| 7 | U | A main window with 1..n grid cells around it, e.g. a video on 3x3 or 4x4 of a 5x5 grid. | in |
| 8 | U | Move windows around freely, and they size and align themselves "magically". | in |
| 9 | C | One model for all layouts: square k x k blocks on an N x N grid; every cell has the screen's shape, so a window's size is one number. | in, as the grid mode (see 48) |
| 10 | C | Each app has one fixed virtual size (the screen's 16:9); any cell or block shows it by uniform scaling: no relayout, no black bars. Only a big block that stays big tells the app its real size, so text stays sharp. | in, the scaling; the "real size later" part replaced by 51 |
| 11 | C | The main block can sit anywhere (top-left by default; centred gives a ring of tiles around it). | ? |
| 12 | C | Several big blocks at once (two 2x2 in a 4x4). | ? |
| 13 | C | Only N x N grids, so cells keep the screen's shape (21:9 on a 21:9 screen). | ? |
| 14 | C | Portrait apps: pillarboxed in their cell; with a real size, they get the block's shape. | ? |
| 15 | C | Too many apps for the cells: the last cell becomes a "+n" stack, or the grid grows by one. | ? |

| 48 | U | The grid is just one layout mode. With the same effort Panorama should emulate any current desktop: freely sized, overlapping windows. | in, built |
| 49 | C | Modes are per screen (or per scene) and switch live: windows keep their place in each mode, so going from grid to free and back restores both. | in, built |
| 50 | C | Free mode keeps the shell's extras: scaled live windows, the edge bars, promote and the overview all work there too; only the placement differs. | in, built |

| 51 | U | Every app renders at full size (the whole 4K screen) all the time, and is only rescaled for its tile: a promoted window is sharp at once, nothing ever reflows. There is memory enough for it. | in, built; the full size became a 1080p canvas (90): still one size for all, nothing reflows |
| 52 | U | Estimate that memory: what full size costs per app and in total. | in, built |
| 53 | U | Make it an option, globally and/or per window: full size and rescaled, or told its real tile size. | in, built |
| 54 | C | Downscaling 4K to a small tile needs a good filter (mipmaps or a multi-tap filter), or text shimmers and lines flicker. | in, built |
| 55 | C | Costs the user should see: the memory estimate (52) shown live in the east (system) bar, per app and in total. | in, built |
| 56 | U | No live tiles at all (an old GPU, or none): a small tile shows the last snapshot from when the app was fullscreen (big). | in, built |
| 57 | C | Snapshot tiles let the app sleep: Panorama withholds its frame callbacks, so it stops drawing; no GPU or CPU while small. | in, built |
| 58 | C | Between live and snapshot: live at a low rate (1-5 fps), per window. | in, built |
| 59 | C | A snapshot keeps one small copy, shrunk once (768x432 is ~1.3 MB), not the 4K buffer. A tile that is a snapshot is marked (dimmed, or a small clock showing its age). | in (mock-up 1) |
| 60 | C | The software fallback (pixman, no GPU) uses snapshot tiles by default. | ? |

## Window sizes and scenes

| # | By | Idea | Status |
|---|---|---|---|
| 16 | U | A window needs only a few steps: shrink (down to hidden), grow, fullscreen. | in |
| 17 | U | Preferences: "this window this big". | in; built for the free layout 2026-12-04 (window menu: keep size and place) |
| 18 | U | Typical screens: all windows (overview); selected windows (semi-foreground); fullscreen; focus with children; or any mix, still with a foreground and children. | in |
| 19 | C | The size ladder: hidden < 1 cell < 2x2 < 3x3 < 4x4 < fullscreen. | in (mock-up 1) |
| 20 | C | A layout engine picks the grid by itself: the smallest N that fits all the windows' sizes, the biggest as focus, the rest around it by recent use; the least recently used shrink first. | in (mock-up 1) |
| 21 | C | Preferences learnt from use (an app reopens at its last size), plus pinning. | ? (built for the free layout 2026-12-04, ticket feature-app-size-preferences; the grid keeps "a new app takes the front", 34) |
| 22 | C | Scenes as named states, each one key or gesture away: Overview, Selected, Focus with children, Focus, Fullscreen. | in (mock-up 1) |
| 23 | C | Children: first the focus app's own secondary windows (dialogs, a second document), then apps you keep beside it (a chat beside a video); a focus window remembers its children and brings them back. | ? |
| 24 | C | Free cells fill by themselves; the status tile is just a cell. | in (mock-up 1) |

## Moving and sizing

| # | By | Idea | Status |
|---|---|---|---|
| 25 | C | Drag with magnetism: while dragging, the grid lights up the block the window would land on; the others make room, animated. | in (mock-up 1) |
| 26 | C | Grow/shrink with the scroll wheel + a modifier (or a pinch), anchored at the corner nearest the pointer. | in (mock-up 1) |
| 27 | C | Drop a small tile on the main window: they swap. | in (mock-up 1) |
| 28 | C | Keys: Super+1..5 sets the size, Super+arrows move a cell, Super+0 toggles fullscreen and the last layout. | out: Super+1..5 went to the scenes (63) |

## App switching

| # | By | Idea | Status |
|---|---|---|---|
| 29 | U | App switching (and users) must be designed in from the start. | in |
| 30 | C | Promote: a picked tile becomes the focus, the old focus steps down into its cell; they trade places, animated. | in (mock-up 1) |
| 31 | C | Overview and back: one key shows all; picking one returns to the previous scene with it in front. | in (mock-up 1) |
| 32 | C | Alt+Tab equivalent: swap with the previous focus; held down, it walks the recent-use order through the tiles in place (no switcher window). | in (mock-up 1) |
| 33 | C | Keyboard focus is separate from size: you can type into a small tile; clicking a tile focuses it, and promotes it only if you choose that. | in (mock-up 1) |
| 34 | C | A new app becomes the focus (the old focus steps down to a child); with a modifier it opens beside, as a child. A dialog becomes a child of its app. | in (mock-up 1) |
| 35 | C | An app that wants attention pulses its tile's border; nothing moves on its own unless set up per app (a ringing video call grows). | in, built (xdg-activation) |

## Edges and status

| # | By | Idea | Status |
|---|---|---|---|
| 36 | U | No permanent bars: stay fullscreen, undistracted. Moving to the top, bottom or a side makes icon bars appear, filled dynamically. | in |
| 37 | U | Each edge is a category (north, south, east, west); moving to one side lights up only that side's icons. | in |
| 38 | U | Moving the pointer in a circle (or randomly) shows all bars. | in |
| 39 | U | Even in fullscreen (video), the time etc. stays reachable. | in |
| 40 | C | Edge categories: north = running apps, south = launch apps, east = system, west = files. | in |
| 41 | C | A key shows all four bars; arrow keys pick a side. | in (mock-up 1) |

## Users

| # | By | Idea | Status |
|---|---|---|---|
| 42 | C | Each user has their own scenes, sizes and preferences. | ? |
| 43 | C | Switching users: each session is its own Panorama on its own VT; the switch is a fade. A "guest" for a shared screen. | ? |

## Still to think about

| # | By | Idea | Status |
|---|---|---|---|
| 44 | C | Several monitors: one layout per screen, or one desktop over all? || in, built: one layout per screen (user: style per monitor); MOD+O or a drag moves an app over |
| 45 | C | Workspaces (several sets of tiles), or is the grid enough? | not now (owner 2026-12-29; decide-workspaces in later) |
| 46 | C | Which apps to try it with first: terminal, browser, video player, editor? | ? |
| 47 | C | Touch as well as keyboard and pointer? | ? |

## Keys

| # | By | Idea | Status |
|---|---|---|---|
| 61 | U | Scene numbers run coarse to fine: 1 = fullscreen, 2 = focus, 3 = focus with children, 4 = selected, 5 = overview. | in |
| 62 | U | Real keys for the scenes: function keys? But apps use them (F1 help, F5 reload, F11 fullscreen), and Ctrl+Alt+Fn switches consoles. | answered by 63 |
| 63 | C | Scenes on Super+1..5: Super belongs to the desktop, apps don't get it, so nothing clashes. Window sizes move to Super+wheel and Super+plus/minus (was 28). | in |
| 64 | U | F11 (or its Super equivalent) is "full full-screen": the window alone, no bars at all; scene 1 still lets the edge bars come out (39). | in, built (user 2026-11-29: "yes, full screen is full screen. but surely, traditional window managers have maximized too. but video's we rather watch fullscreen": full screen = no edge bars, the app is told; maximized = the screen with the bars reachable) |

## Apps' own buttons

| # | By | Idea | Status |
|---|---|---|---|
| 65 | U | The app's own minimize button: down to a miniature (1 cell). | in, built |
| 66 | U | The app's own maximize button: into the big picture (promote), or fullscreen if there is no big picture. | in, built |

## Known issues

| # | By | Idea | Status |
|---|---|---|---|
| 67 | U | Nested on a 200% GNOME desktop (4K), Panorama's window is drawn at scale 1 and the host upscales it: blurry. Ignored for now: nested is only the development mode. A fix would be the host's scale on the nested output. | later |
| 68 | U | More apps than cells: subdivide a cell into smaller ones instead of hiding the least recent. | in, built (2x2 quarters, up to 100 apps on 5x5) |
| 69 | U | A key help tile, a grid cell like the clock: up at start, MOD+H toggles; for now, while the keys settle. | in, built |
| 70 | U | No GPU: fall back gracefully (wlroots' pixman renderer; snapshot tiles by default, no halvings). || in, built (WLR_RENDERER=pixman to try; also when the GPU memory is full: CPU drawing, or a fast exit) |
| 71 | U | Little VRAM: a memory budget; past it, the least used apps go to tile or snapshot mode by themselves. | in, built: over 85% GPU memory the least used apps go to tile size one by one, back under 70% (PANORAMA_VRAM_HIGH/LOW) |
| 72 | C | App icons in the bars: hicolor PNG (libpng) and SVG (nanosvg, a pinned source); a letter on a colour when there is none. | in, built |
| 73 | U | The usual desktop functions, each with a provider: our own minimal one (/proc, /sys, small CLI tools; missing tool = feature hidden) or an installed app, chosen in a settings tile. Nested we are forgiven for what the host owns. Best effort. | in |
| 74 | U | Search (MOD+Space): open windows, apps, files, a calculator, > commands. The overview moves to MOD+Tab. | in, built |
| 75 | U | Quick settings and power in the east (system) bar: Wi-Fi, volume, brightness, battery; lock, suspend, log out, restart, shut down. | in, built (lock waits for a lock screen) |
| 76 | U | Task overview and killer: CPU and memory per app (pid from the Wayland client), close and force kill. | in, built (overview tiles, search, MOD+Shift+Q) |
| 77 | U | Monitor: CPU, memory, GPU, network as small graphs. | in, built (a tile, MOD+I) |
| 78 | U | Notifications live in their own grid tile, like the clock and help (D-Bus; only if nobody else owns the name, so nested probably not). || in, built (MOD+N; panorama-bus) |
| 79 | U | The tray (StatusNotifierItem) as a grid tile, with text next to the icons; and/or its icons in the east bar, a click brings up more details. || in, built (MOD+Y, east bar icons) |
| 80 | U | A settings tile: which provider/app per function, defaults detected at start. | in, built (MOD+,) |
| 81 | U | Auto mode: the grid follows the open apps; always one big front app, the grid scaled to fit. Levels from "view everything" to "compact", "auto-optimal" between. | in, built; the default layout since 2026-11-28. Claude's take (user: "take your take", the suggestions are not strict): each level is a fixed front size, so the front never grows as apps open: everything = a 2x2 front, grid 3..5 so every app keeps a whole cell; optimal = a 3x3 front on 4x4, then 5x5; compact = a 4x4 front on 5x5, the rest shares the strip. MOD+= / - on the front steps the level |
| 82 | U | Clicking a shared (sub-gridded) cell unpacks it: its apps go into that cell and 1-3 neighbours, kept together, the others move around them. Room: the least recent apps pack into a new shared cell, or the grid grows; an option or smart. | in, built (setting "Open a shared cell": smart grows while it can, else repacks) |
| 83 | U | A click on a background tile swaps it with the foreground (grid with a big block). | in, built (plain click; the app does not get it; MOD+click still works) |
| 84 | U | Use the corners, where people expect things: top right power (shut down, sleep, hibernate, restart); bottom right clock and calendar; bottom left search (and/or a classic start menu); top left task manager, close/open. A thought, not for now. | ? |
| 85 | U | A panel to pick the layout mode, and the preferred one, by mouse. | in, built (east bar: Grid / Auto / Free, and in auto Everything / Optimal / Compact, for this screen; settings tile: layout and auto level at start) |
| 86 | U | Help and the clock become apps of their own (separate processes, not compositor tiles), so they can go to the front like any app and grow into launchers for other services. | in, built (panorama-clock, panorama-help: plain Wayland clients that read $PANORAMA_STATE; a click brings them to the front, where they show their big view; user 2026-11-29: "clicking them doesnt move them to foreground, they should, and switch mode") |
| 87 | U | Help in front: links to video tutorials, the git repo, help files, a "how do I ..." search, perhaps answered by a local AI model (one-click setup; even a 4 GB CPU-only box runs a sane model). | later |
| 88 | U | The clock in front: time-related things: a personal agenda, cron jobs and timers, running services, perhaps linked to the system monitor; a launcher for time services. | later |
| 89 | U | An API through which an app learns its grid state and style (front or background, tile size, shared cell, layout mode and level) so it can adapt. Needed by 86-88. Not tied to Wayland: Panorama may run on X or anything else; old states like "minimized" do not fit. | in, built (a text socket, $PANORAMA_STATE, served by the panorama-state helper; TECH.md) |
| 90 | U | Apps get a 1080p canvas by default, not the 4K screen; a video player or web browser may run at full resolution. (Corrects 51: "every app renders at full size, the whole 4K screen".) | in, built as the safe fallback: every app 1080p or less (KISS, user 2026-11-28); full resolution, per-grid canvases and apps with their own ratios: later |
| 91 | U | A featured window system, but with safe fallbacks: always a terminal, auto-recovery; on real hardware it must be robust. | in (a goal, user 2026-11-28; ticket feature-robust-real-hardware) |
| 92 | U | Test on real hardware without risking the desktop: not by logging out of GNOME on plexus; perhaps through a live ISO on another test host. | in (user 2026-11-29: QEMU first; real hardware = fordprefect on a stock Alpine with the official kernel (test-ford-alpine); plexus's spare VT too, the local AI services may be stopped; a live ISO integrates later) |
| 93 | U | Small tiles take no app input: a left click focuses (swaps a smaller one into the front; equal size: focus only); a right click on any window out of focus opens Panorama's own menu (close, duplicate...). | in, built (user 2026-11-29: "small grids should not receive any user input.. instead, we could even use a right-mouse button for some option menu. close, for example. or duplicate ... any non-focused window can have our own right-mouse-click handler"; free layout stays click-through) |
| 94 | U | A second "firefox" must open a new window in the running one, not say "Firefox is already running". | in, built (no session D-Bus on a bare console: panorama-session starts one; user 2026-11-29: "somewhere it fails to send a message to itself") |
| 95 | U | The top bar goes: it blocks moving and maximizing at the top edge. Running apps move to the bottom of the west bar (folders above); the south bar launches favourites. A later top line may show small things (time, weather, alarms) but must stay out of the way. | in, built (no north bar; west: files, then RUNNING; south labelled favourites; user 2026-11-29: "in general, top bar goes"; "left would be folders+running, bottom would be: launch one of the new favorites") |
| 96 | U | Side bars: open less eagerly (reaching a tile near the edge already pops them) and narrower (about 2/3 of now), so they do not cover whole grid tiles. | in, built (east and west 2/3 as wide; a bar opens after the pointer rests 250 ms at its edge; user 2026-11-29: "they spawn just a tad too aggresive ... they are also too wide - they overlap full grid items, disallowing us from selecting them. so, we need to crop that width a bit. to about 3/4 or 2/3") |
| 97 | U | Power buttons everywhere: power off, restart, suspend, hibernate, also without systemd (the Alpine demo had only "Log out"). | in, built (panorama-power: systemd, logind, or a doas/sudo rule; shows what the machine can do, hibernate only with swap; the demo has doas rules; user 2026-11-29: "what are missing are the power buttons. power off, restart, sleep/suspend, hibernate") |
| 98 | U | Notifications as an app of their own, like the clock and help: to the front, full view. | in, built (panorama-notify on the state API's notes; comes up quietly as a tile on a new one; user 2026-11-29: "the notifications screen not getting full app. same rules as for clock and help ... separate app") |
| 99 | U | A larger default terminal font (150-200%). | in, built (foot at size 14, 175%, unless the user has a foot.ini; user 2026-11-29: "enlarge default terminal font a bit, could be like 150-200% as big") |
| 100 | U | Update in place: Panorama replaces itself by a new build and keeps the current layout, so it can be developed while in daily use ("only daily use will tell us what we actually want"). | in, built (MOD+U / SIGUSR2: the new build is tried headless first; layout, command lines and folders saved; apps close, Panorama exec()s the new build, apps come back in their cells; user 2026-11-29: "some update feature - replace self by a new built, keep current layout. that way, we could iterate trough it while using it live"). Apps kept alive across an update: decide-live-reload |
| 101 | U | Panorama on its own console on plexus, next to GNOME, for daily use. | in, prepared (tools/plexus-vt check/install/update/back; not installed yet: user 2026-11-29: "another virtual console. on plexus. next to gnome. don't install it yet, but we can prepare it") |
| 102 | U | Resizing windows: the free layout has borders to drag (apps here draw no resize grips); an app that asks to be resized by its edge gets it too (free: scale, grid: a step). | in, built (user 2026-11-29, on plexus: "like window resizing") |
| 103 | U | Side bars must not steal the pointer from the app underneath: a drag that started in an app stays the app's, even at the edge; a click outside all bars both closes them and reaches the app. | in, built (user 2026-11-29: "once side panels are opened, events don't get relayed to any (focused) app underneath ... side bars should not per se steal that focus") |
| 104 | U | Take over the apps of the GNOME session ("continue desktop from"). | later: moving them is impossible (a Wayland app's connection belongs to its compositor; only Qt can reconnect: feature-restart-keeps-apps); starting the same apps anew in Panorama could be done. User 2026-11-29: "it's ok if that's impossible feature" |
| 105 | U | Theming: themes as files (tokens, widgets, skins, frames) so a sister agent can mimic Ubuntu+GNOME, Windows 95 and more without touching C. | groundwork built; the sister agent next (docs/THEMING.md, docs/theming/HANDOVER.md, internal, not in the public repository; user 2026-11-29: "only ground work. let sis fill in the rest") |
| 106 | U | Panorama next to GNOME as the same user gets a session bus of its own, so its notifications and tray are its own (GNOME held them on the shared user bus). | in, built (user 2026-11-29: "yes", to the open item: "notifications taken by another desktop") |
| 107 | U | A GDM login entry "Panorama (test)" on plexus, for further testing; autologin keeps coming up in GNOME. | in, built (user 2026-11-29: "yes a gdm login entry. so we can do further testing") |
| 108 | U | Co-adapt with the GPU: GNOME and others take memory too; Panorama can be flexible (one app in front) and give and take. | later (user 2026-11-29: "we need to learn to co-adapt with gpu ... that's likely for later, don't worry the gpu too much for now") |
| 109 | U | Theme on a separate `theming` branch. Platonic coding: declare the features the theme wants even before the core can supply them; fall back gracefully and preserve wishes for future implementation. Explore and test freely; merge to main after review. | in (2026-11-29); widget adoption, bundled themes and headless evidence on `theming`, merged to main 2026-11-30 after review (user: "yes, if work is solid, merge. and test under qemu or so"); core wishes tracked separately |
| 110 | U | Keyboard layouts: the user's layouts (from GNOME's input sources or Panorama's config), a key to switch, the current one shown; input methods (IME) already in (feature-text-input-ime, feature-ime-popups). | in progress (poke for the owner 2026-12-04: "gaps a daily desktop needs") |
| 111 | U | Accessibility: at-spi reaches apps, Panorama's own parts readable by a screen reader where cheap, a high-contrast / large-text theme. | in progress (poke for the owner 2026-12-04) |
| 112 | U | Monitor hotplug and lid/suspend robustness: screens come and go without losing windows; lid closed: suspend or the external screen; after resume everything back. | in progress (poke for the owner 2026-12-04) |
| 113 | U | A user guide in docs/ that matches today's features. | done (docs/GUIDE.md) |
| 114 | U | Win32 windows (rainyday's NNT) behave as on Windows: absolute positions, popups, z-order, owned windows, activation, frames drawn by the app. A dedicated desktop can grant what plain Wayland/X11 WMs refuse. | ticket feature-nnt-windows (owner 2026-12-07) |
| 115 | U | Panorama as a Nodisx desktop choice: a pinned-source recipe built on the target by pxx (owner's Frankenstein principle, nodisx DESIGN.md 140c832). Nodisx desktops are X plus a window manager, so panorama-x11 first; the Wayland Panorama (wlroots, no Xwayland, pixman) later and optional. | ticket feature-nodisx-recipe (the ISO session 2026-12-22) |
| 116 | U | Tests that need a person at the screen run in a VirtualBox VM on the owner's test PC (owner, 2026-12-23): the Alpine demo, two screens, offline boot. | in progress (test-vbox-demo-pass) |
| 117 | U | The Wayland Panorama as an Alpine package (APKBUILD): Alpine's Mesa, libinput, seatd, Xwayland; the patched wlroots static as now; the session script; a terminal as a dependency. Test on Linux (QEMU), then on Rainyday with virtio-gpu (owner, 2026-12-29). | later (feature-alpine-package) |
| 118 | U | panorama-x11 as the desktop option of Nodisx: the recipe passed under Xvfb; missing is a real X server on a screen, on Linux and on Rainyday, with the Nodisx session (owner, 2026-12-29). | later (test-nodisx-x11-screen) |
