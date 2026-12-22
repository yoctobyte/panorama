# Notifications as an app of their own

Created: 2026-11-29
Ideas: 98, 86, 89
Blocked-by: -
Owner: -
Summary: panorama-notify: a tile with the count and the newest, in front the full list with open, dismiss and clear all; the state API carries the notes.

User 2026-11-29 (after trying the ford demo): "the notifications screen not getting full app. same rules as for clock and help, i think. separate app."

## Log
- 2026-11-29 done: state API: "notes" in a watch request; dismiss / invoke / clear back. A new notification starts the app quietly (shell_expect_quiet: a tile, no focus; one app for a burst); started that way it leaves when the list is empty. MOD+N and the east bar row bring it to the front. tests/apps.sh in make check.
