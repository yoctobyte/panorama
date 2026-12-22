# Firefox: "already running" instead of a new window

Created: 2026-11-29
Ideas: 94
Blocked-by: -
Owner: -
Summary: Firefox asks the running instance for a new window over the session D-Bus; a console login on Alpine has none, so the ask fails.

User 2026-11-29 (ford demo): "firefox, that can popup with 'firefox already running'.
so, somewhere it fails to send a message to itself".

## Log
- 2026-11-29 panorama-session re-runs itself under dbus-run-session when there is no DBUS_SESSION_BUS_ADDRESS; the demo gets the dbus package. To verify on ford with the next demo overlay.
- 2026-11-29 verified in the Alpine VM (demo overlay): dbus-run-session up, a second `firefox` exits 0 and the running one opens a second window. Ford: with the next overlay.
