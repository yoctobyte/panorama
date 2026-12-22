/* tests: an override-redirect window (a Win32 menu, as nnt-x11 makes
 * them), filled red, at a root position, for some seconds.
 *   xpopup X Y W H SECONDS [owner window id: WM_TRANSIENT_FOR] */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <xcb/xcb.h>

int main(int argc, char **argv) {
	if (argc < 6) { fprintf(stderr, "usage: xpopup X Y W H SECONDS [owner]\n"); return 2; }
	xcb_connection_t *c = xcb_connect(NULL, NULL);
	if (xcb_connection_has_error(c)) { fprintf(stderr, "xpopup: no X server\n"); return 1; }
	xcb_screen_t *s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
	xcb_window_t w = xcb_generate_id(c);
	uint32_t vals[] = { 0xff0000, 1, XCB_EVENT_MASK_EXPOSURE };
	xcb_create_window(c, XCB_COPY_FROM_PARENT, w, s->root, (int16_t)atoi(argv[1]), (int16_t)atoi(argv[2]),
		(uint16_t)atoi(argv[3]), (uint16_t)atoi(argv[4]), 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual,
		XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, vals);
	if (argc > 6) {
		xcb_window_t owner = (xcb_window_t)strtoul(argv[6], NULL, 0);
		xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1, &owner);
	}
	xcb_map_window(c, w);
	xcb_flush(c);
	sleep((unsigned)atoi(argv[5]));
	xcb_disconnect(c);
	return 0;
}
