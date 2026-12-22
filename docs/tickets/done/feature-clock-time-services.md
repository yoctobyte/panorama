# The clock in front: agenda, timers, cron, services

Created: 2026-11-28
Ideas: 88
Blocked-by: feature-clock-app
Owner: -
Summary: When the clock app is in front: a personal agenda, cron jobs and systemd timers, running services, links to the monitor; a launcher for time things.

User 2026-11-28: "when foreground, that could also have time-related tasks.
from personal agenda to cron jobs and services running. maybe cross-linking
some system monitor or so". Data gathering goes in a helper (no monolith).

## Log
- 2026-11-28 filed from the user's message of 2026-11-28
- 2026-12-04 built (src/apps/clock.c). In front, under the launchers, "Coming up":
  - The personal agenda: a plain file ~/.config/panorama/agenda, one entry a line. "2026-12-24 18:00 Dinner" (the time may be left out), "Mon 09:00 Stand-up" weekly, "daily 13:00 Walk". It shows the week ahead, repeating entries only at their next time, and dots in the month. The Agenda button opens the file in $EDITOR in the terminal, writing a first one that explains the format.
  - Failed units, the count of running services (user and system), the next 4 systemd timers (user and system, "in 4 min"), and up to 4 cron lines.
  - The system part comes from a child shell every 30 s while in front, written to a file in XDG_RUNTIME_DIR; drawing never waits.
  - Not done: links into the monitor per service, calendars beyond the file (ics, evolution).
  - tests/clock.sh.
