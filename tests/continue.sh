#!/bin/sh
# Continue from GNOME (feature-continue-from-gnome): tools/panorama-continue
# on a made-up /proc and made-up apps: an app of the other session is
# found and started here; a one-instance app (firefox) is not started;
# Panorama's own processes and apps without a desktop file are left out.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/data/applications" "$T/none" "$T/proc"
printf '[Desktop Entry]\nType=Application\nName=Toucher\nExec=touch %s/started %%U\n' "$T" > "$T/data/applications/toucher.desktop"
printf '[Desktop Entry]\nType=Application\nName=Firefox\nExec=firefox %%u\n' > "$T/data/applications/firefox.desktop"
proc() {   # pid exe env...
	d=$T/proc/$1; mkdir -p "$d"; ln -s "$2" "$d/exe"; printf '%s\0' "${2##*/}" > "$d/cmdline"; shift 2
	: > "$d/environ"; for e in "$@"; do printf '%s\0' "$e" >> "$d/environ"; done
}
proc 101 /usr/bin/touch WAYLAND_DISPLAY=wayland-0 HOME=/x
proc 102 /usr/lib/firefox/firefox WAYLAND_DISPLAY=wayland-0
proc 103 /usr/bin/touch WAYLAND_DISPLAY=wayland-1 PANORAMA_STATE=/s     # ours
proc 104 /usr/bin/bash WAYLAND_DISPLAY=wayland-0                         # no desktop file
run() { PANORAMA_CONTINUE_PROC=$T/proc XDG_DATA_HOME=$T/data XDG_DATA_DIRS=$T/none WAYLAND_DISPLAY=wayland-1 "$ROOT/tools/panorama-continue" "$@"; }
run > "$T/list"
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q 'Toucher (toucher.desktop, pid 101): would start: touch' "$T/list" && grep -q 'Firefox.*close it in GNOME first' "$T/list" &&
	[ "$(grep -c 'pid' "$T/list")" = 2 ] && ok "list: the other session's apps; firefox to be closed there first; ours and bash left out" || no "list: $(cat "$T/list")"
run --start > "$T/start"; sleep 0.5
[ -f "$T/started" ] && ok "--start: the app starts here" || no "--start: $(cat "$T/start")"
exit $fail
