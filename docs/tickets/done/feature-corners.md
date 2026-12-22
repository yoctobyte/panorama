# Use the screen corners where people expect things

Created: 2026-11-28
Ideas: 84
Blocked-by: -
Owner: -
Summary: Top right power, bottom right clock and calendar, bottom left search (or a start menu), top left task manager.

User 2026-11-28: "let's use the corners. so, we can put stuff where people
expect it. example, right top - power buttons (shutdown, sleep, hibernate,
restart), bottom right - clock and calendar. bottom left - search bar
(and/or tradition start menu?). top left - task manager / close/open or so..
no need to implement this all, but just a thought."

Open: the east bar holds power today; corners vs edge bars (36-40). Hibernate
is not offered yet.

## Log
- 2026-11-28 filed from the user's message of 2026-11-28 ("just a thought")
- 2026-12-04 built (bars.c corner_fire; behaviour.corners on|off, on by default, off in win95). Resting 400 ms in a corner (edges: 250 ms; a quick throw to a maximized app's close button stays the app's) opens: top left the overview, top right a power popup (startmenu_power: Suspend, Hibernate, Restart, Shut down, Log out, as the system allows; the "Sure?" second click except for Suspend), bottom right the calendar, bottom left the start menu where the theme has one, else search. Once per visit; not in bare full screen, not during a drag. The corners replace the two edge bars there. tests/corners.sh.
