/* tests: ask the window manager to set or clear a _NET_WM_STATE on a
 * window, as an app does (EWMH client message to the root).
 *   xstate <window id> add|remove <ABOVE|BELOW|HIDDEN|...> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/xcb.h>

static xcb_atom_t atom(xcb_connection_t *c, const char *name) {
	xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, (uint16_t)strlen(name), name), NULL);
	xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
	free(r);
	return a;
}

int main(int argc, char **argv) {
	if (argc != 4) { fprintf(stderr, "usage: xstate <window> add|remove <STATE>\n"); return 2; }
	xcb_connection_t *c = xcb_connect(NULL, NULL);
	if (xcb_connection_has_error(c)) { fprintf(stderr, "xstate: no X server\n"); return 1; }
	xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
	char name[64];
	snprintf(name, sizeof(name), "_NET_WM_STATE_%s", argv[3]);
	xcb_client_message_event_t ev = { .response_type = XCB_CLIENT_MESSAGE, .format = 32,
		.window = (xcb_window_t)strtoul(argv[1], NULL, 0), .type = atom(c, "_NET_WM_STATE") };
	ev.data.data32[0] = !strcmp(argv[2], "add") ? 1 : 0;
	ev.data.data32[1] = atom(c, name);
	ev.data.data32[3] = 1;   /* from a normal application */
	xcb_generic_error_t *err = xcb_request_check(c, xcb_send_event_checked(c, 0, root,
		XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, (const char *)&ev));
	if (getenv("XSTATE_DEBUG")) fprintf(stderr, "xstate: window 0x%x type %u state %u root 0x%x error %d\n",
		ev.window, ev.type, ev.data.data32[1], root, err ? err->error_code : 0);
	free(err);
	xcb_disconnect(c);
	return 0;
}
