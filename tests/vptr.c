/* vptr: a virtual pointer for tests (wlrctl can only click). Steps:
 *   move X Y       absolute, on a W x H screen (VPTR_SIZE=1920x1080)
 *   down [right]   press (left by default)
 *   up [right]     release
 *   sleep MS
 * e.g. vptr move 400 500 down move 2 500 sleep 600 up */
#define _GNU_SOURCE
#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

static struct zwlr_virtual_pointer_manager_v1 *mgr;

static void global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
	if (!strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name))
		mgr = wl_registry_bind(r, name, &zwlr_virtual_pointer_manager_v1_interface, 1);
}
static void global_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener rl = { global, global_remove };

static uint32_t ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

int main(int argc, char **argv) {
	struct wl_display *d = wl_display_connect(NULL);
	if (!d) { fprintf(stderr, "vptr: no display\n"); return 1; }
	wl_registry_add_listener(wl_display_get_registry(d), &rl, NULL);
	wl_display_roundtrip(d);
	if (!mgr) { fprintf(stderr, "vptr: no virtual pointer protocol\n"); return 1; }
	struct zwlr_virtual_pointer_v1 *p = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(mgr, NULL);
	unsigned W = 1920, H = 1080;
	if (getenv("VPTR_SIZE")) sscanf(getenv("VPTR_SIZE"), "%ux%u", &W, &H);
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "move") && i + 2 < argc) {
			zwlr_virtual_pointer_v1_motion_absolute(p, ms(), (uint32_t)atoi(argv[i + 1]), (uint32_t)atoi(argv[i + 2]), W, H);
			zwlr_virtual_pointer_v1_frame(p);
			i += 2;
		} else if (!strcmp(argv[i], "down") || !strcmp(argv[i], "up")) {
			uint32_t b = BTN_LEFT;
			if (i + 1 < argc && !strcmp(argv[i + 1], "right")) { b = BTN_RIGHT; i++; }
			zwlr_virtual_pointer_v1_button(p, ms(), b, !strcmp(argv[i - (b == BTN_RIGHT)], "down") ?
				WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
			zwlr_virtual_pointer_v1_frame(p);
		} else if (!strcmp(argv[i], "sleep") && i + 1 < argc) {
			wl_display_flush(d);
			usleep((useconds_t)atoi(argv[++i]) * 1000);
		}
		wl_display_roundtrip(d);
	}
	zwlr_virtual_pointer_v1_destroy(p);
	wl_display_roundtrip(d);
	wl_display_disconnect(d);
	return 0;
}
