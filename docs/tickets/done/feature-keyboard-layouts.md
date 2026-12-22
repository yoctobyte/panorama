# Keyboard layouts and switching

Created: 2026-12-04
Ideas: 110
Blocked-by: -
Owner: -
Summary: Layouts from ~/.config/panorama/config (keyboard_layouts = us,de) or else GNOME's input sources; a key switches (MOD+Shift+Space, GNOME's own Super+Space is search here), every keyboard follows, the layout shown in the clock/status and a notice; Xwayland apps follow.

## Log
- 2026-12-04 filed from IDEAS 110; IME itself is done (feature-text-input-ime, feature-ime-popups)
- 2026-12-04 built (src/kbd.c): layouts from keyboard_layouts / keyboard_options in the config, else GNOME's xkb input sources and xkb-options (ibus ones left out), else XKB_DEFAULT_*; one keymap with the layouts as groups; MOD+Shift+Space switches every keyboard, with a notice; state API line "keyboard layout= index= of= active=". tests/keyboard.sh (config, GNOME via a stand-in gsettings, one layout): 3 ok. qemu-check.sh case 6 (a real keyboard switching to de) written but NOT RUN yet. Still to do: show the layout in the status/clock.
- 2026-12-05 the layout in use is shown when there are several: the status tile's line and the clock app's "up · load" line (from the state API's keyboard line).
- 2026-12-05 qemu-check.sh case 6 run: XKB_DEFAULT_LAYOUT=us,de, MOD+Shift+Space switched the VM's real keyboard to German (8/8). Done.
