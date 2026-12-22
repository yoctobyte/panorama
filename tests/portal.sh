#!/bin/sh
# The settings portal (feature-theme-settings-portal): on a bus of its own
# (dbus-run-session), Panorama's panorama-bus is the Settings backend and
# a real xdg-desktop-portal, set up for XDG_CURRENT_DESKTOP=Panorama with
# data/xdg-desktop-portal, serves the theme's colour scheme and themes to
# apps. A theme edit changes them and is signalled.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
XDP=/usr/libexec/xdg-desktop-portal
command -v dbus-run-session >/dev/null && command -v gdbus >/dev/null && [ -x "$XDP" ] || { echo "skip portal.sh: no dbus-run-session, gdbus or xdg-desktop-portal"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/portals" "$T/cfg" "$T/theme"
cp "$ROOT/data/xdg-desktop-portal/portals/panorama.portal" "$ROOT/data/xdg-desktop-portal/panorama-portals.conf" "$T/portals/"
printf 'inherit: ubuntu\n' > "$T/theme/theme.yaml"
cat > "$T/run.sh" <<RUN
#!/bin/sh
export XDG_CURRENT_DESKTOP=Panorama XDG_DESKTOP_PORTAL_DIR=$T/portals XDG_CONFIG_HOME=$T/cfg
export PANORAMA_THEME=$T/theme PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 40 $OUT/panorama -s "
	sleep 2; $XDP -r > $T/xdp.log 2>&1 & sleep 2
	gdbus call --session -d org.freedesktop.portal.Desktop -o /org/freedesktop/portal/desktop -m org.freedesktop.portal.Settings.ReadOne org.freedesktop.appearance color-scheme > $T/scheme1 2>&1
	gdbus call --session -d org.freedesktop.portal.Desktop -o /org/freedesktop/portal/desktop -m org.freedesktop.portal.Settings.ReadOne org.gnome.desktop.interface font-name > $T/font 2>&1
	gdbus monitor --session -d org.freedesktop.portal.Desktop > $T/monitor 2>&1 & sleep 0.5
	printf 'inherit: ubuntu\napps:\n  color_scheme: prefer-light\n' > $T/theme/theme.yaml; sleep 3
	gdbus call --session -d org.freedesktop.portal.Desktop -o /org/freedesktop/portal/desktop -m org.freedesktop.portal.Settings.ReadOne org.freedesktop.appearance color-scheme > $T/scheme2 2>&1
	kill \\\$PANORAMA_PID" > $T/log 2>&1
RUN
chmod +x "$T/run.sh"
dbus-run-session -- "$T/run.sh" 2>/dev/null
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(cat "$T/scheme1")" = "(<uint32 1>,)" ] && grep -q "'Ubuntu 11'" "$T/font" &&
	ok "portal: apps read the theme's colour scheme (dark) and font through xdg-desktop-portal" || no "read: $(cat "$T/scheme1" "$T/font")"
[ "$(cat "$T/scheme2")" = "(<uint32 2>,)" ] && grep -q "SettingChanged.*org.freedesktop.appearance.*color-scheme.*uint32 2" "$T/monitor" &&
	ok "portal: a theme edit changes it (light) and says so (SettingChanged)" || no "after the edit: $(cat "$T/scheme2"); $(grep -c SettingChanged "$T/monitor") signals"
exit $fail
