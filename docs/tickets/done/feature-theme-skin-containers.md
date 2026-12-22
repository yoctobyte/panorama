# Theme wishes: taskbar, dock, top bar and popups

Created: 2026-11-29
Ideas: 105, 109
Blocked-by: -
Owner: -
Summary: Fulfil Win95 taskbar/start menu and Ubuntu top bar/dock/activities placement requests.

Read `skin.*` in both shipped themes. Split component data/actions from the
edge-bar geometry, add persistent docks with reserved work areas, popups and
activities. Win95's taskbar needs running app buttons, tray and clock; its
start menu hosts favourites/files/system. Ubuntu needs a west dock and top
bar with activities, clock and quick settings. Fullscreen and input rules
still apply. Preserve these requests even while falling back to edge bars.

Also implement the requested `mod_tap`, `taskbar_click_active`, `clock_click`
and `desktop_icons` behaviours. `panorama-theme wants` is the current list.

## Log
- 2026-11-29 filed on the theming branch.
- 2026-12-04 slice 1 (src/dock.c, tests/dock.sh): the taskbar dock (win95's skin.taskbar: dock south 30): reserves the work area (arrange and app sizes), Start (toggles the edge bars for now), window buttons in opening order with taskbar_click_active (minimize|front; minimize in free mode is undone by the button: shell_restore), tray (activate / menu) and clock; `taskbar` widget place; the south edge bar leaves the dock's edge. Left: start_menu popup + mod_tap, topbar and sidebar docks (Ubuntu) with activities, desktop_icons, clock_click.
- 2026-12-04 slice 2 (src/startmenu.c): the start menu popup (favourites, files, system; power asks first), Start and behaviour.mod_tap (start_menu|overview|search; a tap is the modifier alone under 600 ms, a click or key between cancels). tests/dock.sh checks tap/Escape and Start open/close. Left: Ubuntu's topbar (activities, clock middle, system right) and sidebar dock (favourites, running), notifications in clock, clock_click: calendar, desktop_icons: files.
- 2026-12-04 slice 3 (dock.c made generic): skin.topbar (Activities -> overview, clock middle, notifications in clock, tray, system -> edge bars) and skin.sidebar (favourites, running windows with a dot); several docks at once; the edge bars leave every docked edge; docks stay in the overview. The shipped themes' skin wishes are all met (panorama-theme wants: no skin lines). Left on this ticket: behaviour.desktop_icons: files, behaviour.clock_click: calendar; a real start-menu submenu for files (today: Files opens the home folder).
- 2026-12-04 slice 4 (src/desktop_icons.c): behaviour.desktop_icons: files (Home + the XDG desktop folder; select, double click opens); win95 styles desktop.tile. Test in tests/dock.sh. Left: clock_click: calendar.
- 2026-12-04 slice 5 (src/calendar.c): clock_click: calendar. Done: the shipped themes have no skin or behaviour wishes left (only apps.* and font.ui, which need things installed). Possible later polish, no ticket yet: notifications and calendar in one popup (GNOME), a files submenu in the start menu (today: Files opens the home folder), a north taskbar's start menu hanging down.
