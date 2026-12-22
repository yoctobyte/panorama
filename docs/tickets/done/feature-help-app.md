# Help as an app of its own

Created: 2026-11-28
Ideas: 69, 86, 87, 89
Blocked-by: -
Owner: -
Summary: The key help becomes a separate app: a tile when small, a launcher for help resources when in front.

User 2026-11-28: help "could, for example, have links to youtube tutorials,
git, help files, a search bar for how-to-do-something etc." and "it could be
a launcher to other services". First step: today's key list, as an app that
adapts to its size through the state API; then the links.

- Replaces the compositor's help tile (MOD+H); the key list comes from the
  same table the compositor uses (one source).

## Log
- 2026-11-28 filed from the user's messages of 2026-11-28
- 2026-11-29 done: src/apps/ (help.c on client.c: shm + freetype, watch self on $PANORAMA_STATE); front = big view, tile = small view. MOD+H brings it to the front (again: closes it); the key list is keys.h, shared with the built-in tile (the fallback when the app is not installed). Links (87): later.
