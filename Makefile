# Panorama
#
# Reference build (gcc, the labelled oracle): wlroots is built from pinned
# source into work/ref/prefix (see docs/BUILD.md), and Panorama links it
# statically. The shipped build (pxx) will use the same sources.

WORK    ?= $(CURDIR)/work
REF     ?= $(WORK)/ref/prefix
OUT     ?= $(WORK)/build/ref
CC      ?= gcc
PKGS     = wlroots-0.20 wayland-server xkbcommon freetype2
# nanosvg: a pinned source (deps/pins), headers only; tools/ref-deps.sh fetches it
NANOSVG ?= $(WORK)/src/nanosvg-239e102ec2c691f2902e20ace2ed36ee4a35cfe6/src
PKGCONF  = PKG_CONFIG_PATH=$(REF)/lib/x86_64-linux-gnu/pkgconfig pkg-config

CFLAGS  += -DPANO_THEMES_SRC='"$(CURDIR)/themes"' -std=c11 -g -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Werror \
           -DWLR_USE_UNSTABLE -D_POSIX_C_SOURCE=200809L \
           $(shell $(PKGCONF) --cflags $(PKGS))
LIBS     = $(shell $(PKGCONF) --static --libs $(PKGS)) -lm

SRC      = src/main.c src/shell.c src/render.c src/input.c src/layout.c src/text.c src/bars.c src/mip.c src/icon.c src/protocols.c src/ui.c src/search.c src/system.c src/tasks.c src/helper.c src/monitor.c src/config.c src/notify.c src/budget.c src/window.c src/xwayland.c src/prio.c src/state.c src/menu.c src/fontpath.c src/update.c src/theme.c src/canvas.c src/canvas_wlr.c src/widget.c src/theme_live.c src/gallery.c src/ime.c src/prefs.c src/appearance.c src/frame.c src/state_mirror.c src/dock.c src/startmenu.c src/desktop_icons.c src/calendar.c src/shape.c src/lock.c src/kbd.c src/a11y.c $(OUT)/gen/panorama-tile-v1-protocol.c
HDR      = src/panorama.h src/layout.h src/text.h src/bars.h src/mip.h src/icon.h src/ui.h src/search.h src/system.h src/tasks.h src/helper.h src/monitor.h src/config.h src/notify.h src/budget.h src/icon_cache.h src/index_files.h src/menu.h src/fontpath.h src/keys.h src/update.h src/theme.h src/canvas.h src/canvas_wlr.h src/widget.h src/widget_def.h src/theme_live.h src/gallery.h src/ime.h src/prefs.h src/appearance.h src/frame.h src/state_mirror.h src/dock.h src/startmenu.h src/desktop_icons.h src/calendar.h src/shape.h src/lock.h src/kbd.h src/a11y.h $(OUT)/gen/panorama-tile-v1-protocol.h

# text shaping (shape.h): only where harfbuzz is; else plain per-character text
HB_FLAGS := $(if $(shell pkg-config --exists harfbuzz && echo y),-DHAVE_HARFBUZZ $(shell pkg-config --cflags harfbuzz))
HB_LIBS  := $(if $(HB_FLAGS),$(shell pkg-config --libs harfbuzz))
CFLAGS  += $(HB_FLAGS)
LIBS    += $(HB_LIBS)

# fallback B: the grid as a plain X server's window manager (only where xcb-ewmh is)
X11WM := $(if $(shell pkg-config --exists xcb xcb-icccm xcb-ewmh && echo y),$(OUT)/panorama-x11)

# the D-Bus helper (notifications, tray): only where libsystemd (sd-bus) is
BUS := $(if $(shell pkg-config --exists libsystemd && echo y),$(OUT)/panorama-bus)

all: $(OUT)/panorama $(OUT)/panorama-status $(OUT)/panorama-icons $(OUT)/panorama-index $(OUT)/panorama-prio $(OUT)/panorama-state $(OUT)/panorama-clock $(OUT)/panorama-help $(OUT)/panorama-notify $(OUT)/panorama-power $(OUT)/panorama-ask $(OUT)/howto.txt $(OUT)/panorama-theme $(BUS) $(X11WM)

# helpers: small separate processes; plain C, libc only (no monolith)
HELPER_CFLAGS = -std=c11 -g -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Werror -D_POSIX_C_SOURCE=200809L

$(OUT)/panorama-status: src/helpers/status.c | $(OUT)
	$(CC) $(HELPER_CFLAGS) $< -o $@

# the D-Bus helper (notifications, tray): only where libsystemd (sd-bus) is
$(OUT)/panorama-bus: src/helpers/bus.c src/icon_cache.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) $$(pkg-config --cflags libsystemd) $< $$(pkg-config --libs libsystemd) -o $@

$(OUT)/panorama-index: src/helpers/index.c src/index_files.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) $< -o $@

$(OUT)/panorama-prio: src/helpers/prio.c | $(OUT)
	$(CC) $(HELPER_CFLAGS) $< -o $@

# themes (105): check, dump, explain; the same theme.c as the compositor
THEMES_SRC = -DPANO_THEMES_SRC='"$(CURDIR)/themes"'
$(OUT)/panorama-theme: src/helpers/theme_tool.c src/theme.c src/fontpath.c src/theme.h src/widget_def.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) $(THEMES_SRC) src/helpers/theme_tool.c src/theme.c src/fontpath.c -lm -o $@

$(OUT)/panorama-state: src/helpers/state.c | $(OUT)
	$(CC) $(HELPER_CFLAGS) $< -o $@

# icons: libpng, and nanosvg (a pinned source); decoding stays out of the compositor
$(OUT)/panorama-icons: src/helpers/icons.c src/icon_cache.h src/image_load.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) $$($(PKGCONF) --cflags libpng) -isystem $(NANOSVG) $< $$($(PKGCONF) --libs libpng) -lm -o $@

# Panorama's own apps (clock, help: IDEAS 86): plain Wayland clients, shm + freetype
XDG_XML  = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
APPGEN   = $(OUT)/gen
APP_SRC  = src/apps/client.c src/apps/canvas_app.c src/theme.c src/widget.c src/canvas.c src/fontpath.c src/shape.c $(APPGEN)/xdg-shell-protocol.c
APP_HDR  = src/image_load.h src/icon_cache.h src/apps/client.h src/theme.h src/widget.h src/widget_def.h src/canvas.h src/fontpath.h src/shape.h $(APPGEN)/xdg-shell-client-protocol.h
APP_FLAGS = $(HELPER_CFLAGS) $(THEMES_SRC) -I$(APPGEN) $$(pkg-config --cflags wayland-client freetype2) $$($(PKGCONF) --cflags libpng) -isystem $(NANOSVG) $(HB_FLAGS)
APP_LIBS  = $$(pkg-config --libs wayland-client freetype2) $$($(PKGCONF) --libs libpng) $(HB_LIBS) -lm

$(APPGEN)/xdg-shell-client-protocol.h: | $(OUT)
	mkdir -p $(APPGEN)
	wayland-scanner client-header $(XDG_XML) $@
$(APPGEN)/xdg-shell-protocol.c: | $(OUT)
	mkdir -p $(APPGEN)
	wayland-scanner private-code $(XDG_XML) $@

$(OUT)/panorama-clock: src/apps/clock.c $(APP_SRC) $(APP_HDR)
	$(CC) $(APP_FLAGS) src/apps/clock.c $(APP_SRC) $(APP_LIBS) -o $@
$(OUT)/panorama-notify: src/apps/notify.c $(APP_SRC) $(APP_HDR)
	$(CC) $(APP_FLAGS) src/apps/notify.c $(APP_SRC) $(APP_LIBS) -o $@
# power off, restart, suspend, hibernate without systemd too (97)
$(OUT)/howto.txt: data/howto.txt | $(OUT)
	cp $< $@
$(OUT)/panorama-ask: tools/panorama-ask | $(OUT)
	cp $< $@
$(OUT)/panorama-power: tools/panorama-power | $(OUT)
	cp $< $@
$(OUT)/panorama-help: src/apps/help.c src/keys.h $(APP_SRC) $(APP_HDR)
	$(CC) $(APP_FLAGS) src/apps/help.c $(APP_SRC) $(APP_LIBS) -o $@

# tests only: a virtual pointer that can press, move and release (wlrctl only clicks)
VPTR_XML = $(WORK)/src/wlroots-0.20.2/protocol/wlr-virtual-pointer-unstable-v1.xml
$(OUT)/vptr: tests/vptr.c | $(OUT)
	mkdir -p $(APPGEN)
	wayland-scanner client-header $(VPTR_XML) $(APPGEN)/wlr-virtual-pointer-unstable-v1-client-protocol.h
	wayland-scanner private-code $(VPTR_XML) $(APPGEN)/wlr-virtual-pointer-unstable-v1-protocol.c
	$(CC) $(HELPER_CFLAGS) -I$(APPGEN) tests/vptr.c $(APPGEN)/wlr-virtual-pointer-unstable-v1-protocol.c $$(pkg-config --cflags --libs wayland-client) -o $@

$(OUT)/panorama: $(SRC) $(HDR) | $(OUT)
	$(CC) $(CFLAGS) -I$(OUT)/gen $(SRC) $(LDFLAGS) $(LIBS) -o $@

# Panorama's own protocol (IDEAS 89): the state API's Wayland mirror
$(OUT)/gen/panorama-tile-v1-protocol.h: protocol/panorama-tile-v1.xml | $(OUT)
	mkdir -p $(OUT)/gen
	wayland-scanner server-header $< $@
$(OUT)/gen/panorama-tile-v1-protocol.c: protocol/panorama-tile-v1.xml | $(OUT)
	mkdir -p $(OUT)/gen
	wayland-scanner private-code $< $@

$(OUT):
	mkdir -p $@

run: all
	$(OUT)/panorama $(ARGS)

$(OUT)/theme_canvas_test: tests/theme_canvas_test.c src/theme.c src/widget.c src/canvas.c src/fontpath.c src/theme.h src/widget.h src/widget_def.h src/canvas.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) tests/theme_canvas_test.c src/theme.c src/widget.c src/canvas.c src/fontpath.c -lm -o $@

test: $(OUT)/theme_canvas_test | $(OUT)
	$(CC) -std=c11 -g -Wall -Wextra -Werror tests/layout_test.c src/layout.c -lm -o $(OUT)/layout_test
	$(OUT)/layout_test
	$(OUT)/theme_canvas_test

check: all $(OUT)/vptr $(OUT)/theme_canvas_test
	$(OUT)/theme_canvas_test
	tests/novram.sh
	tests/state.sh
	tests/robust.sh
	tests/input.sh
	tests/apps.sh
	tests/update.sh
	tests/bars.sh
	tests/theme.sh
	tests/ime.sh
	tests/quarters.sh
	tests/prefs.sh
	tests/tray.sh
	tests/frames.sh
	tests/nested.sh
	tests/mirror.sh
	tests/dock.sh
	tests/portal.sh
	tests/termfail.sh
	tests/shape.sh
	tests/clock.sh
	tests/corners.sh
	tests/x11wm.sh
	tests/continue.sh
	tests/lock.sh
	tests/howto.sh
	tests/walk.sh
	tests/barkeys.sh
	tests/overview.sh
	tests/cascade.sh
	tests/gestures.sh
	tests/decide.sh
	tests/orphans.sh
	tests/workspaces.sh
	tests/keyboard.sh
	tests/a11y.sh
	tests/hotplug.sh
	tests/nnt.sh
	tests/soak.sh
	[ ! -x tools/tickets.sh ] || tools/tickets.sh check

clean:
	rm -f $(OUT)/panorama $(OUT)/panorama-status $(OUT)/panorama-icons $(OUT)/panorama-index $(OUT)/panorama-prio $(OUT)/panorama-state $(OUT)/panorama-bus $(OUT)/panorama-clock $(OUT)/panorama-help $(OUT)/panorama-notify $(OUT)/panorama-power $(OUT)/layout_test $(OUT)/theme_canvas_test

.PHONY: all run test check clean

$(OUT)/panorama-x11: src/x11wm.c src/layout.c src/layout.h | $(OUT)
	$(CC) $(HELPER_CFLAGS) src/x11wm.c src/layout.c $$(pkg-config --cflags --libs xcb xcb-icccm xcb-ewmh) -lm -o $@
