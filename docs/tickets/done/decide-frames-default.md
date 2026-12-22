# Decide: which apps get Panorama's frames

Created: 2026-11-29
Ideas: 105
Blocked-by: -
Owner: -
Summary: With frame.mode = panorama: ask GTK apps to drop header bars, or frame only apps that ask for server-side decoration?

See docs/THEMING.md, open questions.

## Log
- 2026-11-29 filed
- 2026-11-29 decided by the owner: "be intelligent about this." frame.mode auto: X11 framed unless Motif says none; apps without xdg-decoration (GTK) keep their own; SSD or no preference: framed; frame.never/always lists. protocols.c frame_wanted.
