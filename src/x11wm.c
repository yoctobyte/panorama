/* panorama-x11: fallback B (feature-x11-wm-mode): Panorama's grid as the
 * window manager of a plain X server, for machines where no Wayland
 * compositor can run (an old driver, a remote X display, a thin client).
 *
 * The same layout core (layout.c: pure logic, no wlroots) in auto mode:
 * the window in front is the big block, every other one a cell or a
 * quarter of one. Windows are told their block's size (like the render
 * mode "tile"), not scaled: scaled tiles on X need a compositing manager
 * (XComposite, and input redirected to scaled windows): not done.
 *
 * ICCCM/EWMH enough for ordinary apps: click to focus (and to the front),
 * WM_DELETE_WINDOW, WM_TAKE_FOCUS, transients and dialogs floating,
 * _NET_WM_STATE_FULLSCREEN, _NET_ACTIVE_WINDOW, _NET_CLIENT_LIST.
 * Keys (Super): Return a terminal, Q close, Tab the next app to the front,
 * F full screen, Shift+E end.
 *
 *   panorama-x11 [-s 'startup command']     (on $DISPLAY)
 * PANORAMA_X11_TERM: the terminal (else x-terminal-emulator, xterm). */
#define _DEFAULT_SOURCE
#include <X11/keysym.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcb_ewmh.h>
#include <xcb/xcb_icccm.h>
#include "layout.h"

#define MAXC 128
#define BORDER 2
#define C_FOCUS 0x5294e2
#define C_OTHER 0x3a3f4b

struct client {
	xcb_window_t win;
	bool floating, full;
	int k, r, c, sub;
	bool has_pos;
	uint64_t last;
	int x, y, w, h;      /* where it is now (outer, without the border) */
};

static xcb_connection_t *X;
static xcb_screen_t *scr;
static xcb_ewmh_connection_t E;
static xcb_atom_t WM_PROTOCOLS, WM_DELETE, WM_TAKE_FOCUS, WM_STATE;
static struct client cl[MAXC];
static int ncl;
static xcb_window_t focused, check_win;
static uint64_t tick;
static int auto_n, auto_k;
static bool running = true;

static void say(const char *fmt, const char *s) { fprintf(stderr, "panorama-x11: "); fprintf(stderr, fmt, s); fputc('\n', stderr); }

static xcb_atom_t atom(const char *name) {
	xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(X, xcb_intern_atom(X, 0, (uint16_t)strlen(name), name), NULL);
	xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
	free(r);
	return a;
}

static struct client *find(xcb_window_t w) {
	for (int i = 0; i < ncl; i++) if (cl[i].win == w) return &cl[i];
	return NULL;
}

static void spawn(const char *cmd) {
	if (fork() == 0) {
		setsid();
		signal(SIGCHLD, SIG_DFL);   /* ours is ignored (no zombies); the app's must not be: its wait() would fail */
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
}

static bool has_protocol(xcb_window_t w, xcb_atom_t proto) {
	xcb_icccm_get_wm_protocols_reply_t p;
	bool yes = false;
	if (xcb_icccm_get_wm_protocols_reply(X, xcb_icccm_get_wm_protocols(X, w, WM_PROTOCOLS), &p, NULL)) {
		for (uint32_t i = 0; i < p.atoms_len; i++) if (p.atoms[i] == proto) yes = true;
		xcb_icccm_get_wm_protocols_reply_wipe(&p);
	}
	return yes;
}

static void send_protocol(xcb_window_t w, xcb_atom_t proto) {
	xcb_client_message_event_t ev = { .response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = w, .type = WM_PROTOCOLS };
	ev.data.data32[0] = proto;
	ev.data.data32[1] = XCB_CURRENT_TIME;
	xcb_send_event(X, 0, w, XCB_EVENT_MASK_NO_EVENT, (const char *)&ev);
}

static void update_lists(void) {
	xcb_window_t ws[MAXC];
	for (int i = 0; i < ncl; i++) ws[i] = cl[i].win;
	xcb_ewmh_set_client_list(&E, 0, (uint32_t)ncl, ws);
	xcb_ewmh_set_active_window(&E, 0, focused);
}

/* ---- the layout: Panorama's auto grid ---- */

static void place(struct client *c, int x, int y, int w, int h, int border) {
	c->x = x; c->y = y; c->w = w; c->h = h;
	uint32_t v[5] = { (uint32_t)x, (uint32_t)y, (uint32_t)(w - 2 * border > 1 ? w - 2 * border : 1),
		(uint32_t)(h - 2 * border > 1 ? h - 2 * border : 1), (uint32_t)border };
	xcb_configure_window(X, c->win, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
		XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_BORDER_WIDTH, v);
	uint32_t col = c->win == focused ? C_FOCUS : C_OTHER;
	xcb_change_window_attributes(X, c->win, XCB_CW_BORDER_PIXEL, &col);
}

static struct client *front(void) {
	struct client *f = NULL;
	for (int i = 0; i < ncl; i++) {
		if (cl[i].floating) continue;
		if (cl[i].win == focused) return &cl[i];
		if (!f || cl[i].last > f->last) f = &cl[i];
	}
	return f;
}

static void arrange(void) {
	int sw = scr->width_in_pixels, sh = scr->height_in_pixels;
	double gap = round(sh * 20.0 / 2160.0);
	struct client *fr = front(), *full = NULL;
	struct grid_item items[MAXC];
	struct client *tiled[MAXC];
	int n = 0;
	for (int i = 0; i < ncl; i++) {
		if (cl[i].full) full = &cl[i];
		if (!cl[i].floating) tiled[n++] = &cl[i];
	}
	if (n == 1) {
		place(tiled[0], (int)gap, (int)gap, sw - 2 * (int)gap, sh - 2 * (int)gap, BORDER);
	} else if (n > 1) {
		int gn, k;
		if (!grid_auto_pick(n - 1, 0, AUTO_OPTIMAL, &gn, &k)) { gn = GRID_MAX_N; k = 1; }
		if (gn != auto_n || k != auto_k) {
			for (int i = 0; i < n; i++) tiled[i]->has_pos = false;   /* a new shape */
			auto_n = gn; auto_k = k;
		}
		for (int i = 0; i < n; i++) {
			struct client *c = tiled[i];
			items[i] = (struct grid_item){ .k = c == fr ? k : 1, .has_pos = c->has_pos, .r = c->r, .c = c->c,
				.last = c->last, .focus = c->win == focused };
		}
		struct grid_opts opts = { .auto_n = false, .fixed_n = gn, .subdivide = true };
		struct grid_result res;
		grid_layout(items, n, &opts, &res);
		for (int i = 0; i < n; i++) {
			struct client *c = tiled[i];
			c->k = items[i].k; c->r = items[i].r; c->c = items[i].c; c->sub = items[i].sub;
			c->has_pos = items[i].has_pos;
			if (!items[i].placed || c->k <= 0) { place(c, -sw, 0, 200, 200, 0); continue; }   /* no room: away */
			double x, y, w, h;
			grid_box(res.n, c->r, c->c, c->k, sw, sh, gap, &x, &y, &w, &h);
			grid_sub_box(c->sub, gap, &x, &y, &w, &h);
			place(c, (int)lround(x), (int)lround(y), (int)lround(w), (int)lround(h), BORDER);
		}
	}
	if (full) {
		place(full, 0, 0, sw, sh, 0);
		uint32_t above = XCB_STACK_MODE_ABOVE;
		xcb_configure_window(X, full->win, XCB_CONFIG_WINDOW_STACK_MODE, &above);
	}
	for (int i = 0; i < ncl; i++) if (cl[i].floating) {
		uint32_t col = cl[i].win == focused ? C_FOCUS : C_OTHER;
		xcb_change_window_attributes(X, cl[i].win, XCB_CW_BORDER_PIXEL, &col);
	}
	xcb_flush(X);
}

/* ---- focus, close, full screen ---- */

static void focus(struct client *c) {
	if (!c) {
		focused = XCB_NONE;
		xcb_set_input_focus(X, XCB_INPUT_FOCUS_POINTER_ROOT, XCB_INPUT_FOCUS_POINTER_ROOT, XCB_CURRENT_TIME);
		update_lists();
		arrange();
		return;
	}
	focused = c->win;
	c->last = ++tick;
	xcb_set_input_focus(X, XCB_INPUT_FOCUS_POINTER_ROOT, c->win, XCB_CURRENT_TIME);
	if (has_protocol(c->win, WM_TAKE_FOCUS)) send_protocol(c->win, WM_TAKE_FOCUS);
	if (c->floating) {
		uint32_t above = XCB_STACK_MODE_ABOVE;
		xcb_configure_window(X, c->win, XCB_CONFIG_WINDOW_STACK_MODE, &above);
	}
	update_lists();
	arrange();
}

static struct client *most_recent(void) {
	struct client *m = NULL;
	for (int i = 0; i < ncl; i++) if (!m || cl[i].last > m->last) m = &cl[i];
	return m;
}

static void close_client(struct client *c) {
	if (!c) return;
	if (has_protocol(c->win, WM_DELETE)) send_protocol(c->win, WM_DELETE);
	else xcb_kill_client(X, c->win);
	xcb_flush(X);
}

static void set_full(struct client *c, bool on) {
	if (!c || c->floating) return;
	for (int i = 0; i < ncl; i++) if (&cl[i] != c) cl[i].full = false;
	c->full = on;
	xcb_atom_t st[1] = { E._NET_WM_STATE_FULLSCREEN };
	xcb_ewmh_set_wm_state(&E, c->win, on ? 1 : 0, st);
	arrange();
}

/* ---- windows come and go ---- */

static void manage(xcb_window_t w) {
	if (find(w) || ncl >= MAXC || w == check_win) return;
	xcb_get_window_attributes_reply_t *a = xcb_get_window_attributes_reply(X, xcb_get_window_attributes(X, w), NULL);
	if (!a || a->override_redirect) { free(a); return; }
	free(a);
	struct client *c = &cl[ncl++];
	*c = (struct client){ .win = w };
	xcb_window_t parent = XCB_NONE;
	if (xcb_icccm_get_wm_transient_for_reply(X, xcb_icccm_get_wm_transient_for(X, w), &parent, NULL) && parent) c->floating = true;
	xcb_ewmh_get_atoms_reply_t types;
	if (xcb_ewmh_get_wm_window_type_reply(&E, xcb_ewmh_get_wm_window_type(&E, w), &types, NULL)) {
		for (uint32_t i = 0; i < types.atoms_len; i++) {
			xcb_atom_t t = types.atoms[i];
			if (t == E._NET_WM_WINDOW_TYPE_DIALOG || t == E._NET_WM_WINDOW_TYPE_UTILITY ||
					t == E._NET_WM_WINDOW_TYPE_SPLASH || t == E._NET_WM_WINDOW_TYPE_TOOLBAR) c->floating = true;
		}
		xcb_ewmh_get_atoms_reply_wipe(&types);
	}
	if (c->floating) {   /* a dialog: its own size, in the middle */
		xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(X, xcb_get_geometry(X, w), NULL);
		int gw = g ? g->width : 400, gh = g ? g->height : 300;
		free(g);
		uint32_t v[3] = { (uint32_t)((scr->width_in_pixels - gw) / 2), (uint32_t)((scr->height_in_pixels - gh) / 2), BORDER };
		xcb_configure_window(X, w, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_BORDER_WIDTH, v);
	}
	uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
	xcb_change_window_attributes(X, w, XCB_CW_EVENT_MASK, &mask);
	/* a click on it: ours first (focus, to the front), then the app's */
	xcb_grab_button(X, 0, w, XCB_EVENT_MASK_BUTTON_PRESS, XCB_GRAB_MODE_SYNC, XCB_GRAB_MODE_ASYNC,
		XCB_NONE, XCB_NONE, XCB_BUTTON_INDEX_ANY, XCB_MOD_MASK_ANY);
	uint32_t st[2] = { XCB_ICCCM_WM_STATE_NORMAL, XCB_NONE };
	xcb_change_property(X, XCB_PROP_MODE_REPLACE, w, WM_STATE, WM_STATE, 32, 2, st);
	xcb_map_window(X, w);
	focus(c);
}

static void unmanage(xcb_window_t w) {
	struct client *c = find(w);
	if (!c) return;
	*c = cl[--ncl];
	if (focused == w) focused = XCB_NONE;
	if (!focused) focus(most_recent());
	else { update_lists(); arrange(); }
}

/* ---- keys ---- */

static const struct { xcb_keysym_t sym; uint16_t mods; int what; } keys[] = {
	{ XK_Return, 0, 1 }, { XK_q, 0, 2 }, { XK_Tab, 0, 3 }, { XK_f, 0, 4 }, { XK_e, XCB_MOD_MASK_SHIFT, 5 },
};
#define NK ((int)(sizeof(keys) / sizeof(keys[0])))
static xcb_keycode_t keycode[NK];

static void grab_keys(void) {
	const xcb_setup_t *setup = xcb_get_setup(X);
	int lo = setup->min_keycode, hi = setup->max_keycode;
	xcb_get_keyboard_mapping_reply_t *m = xcb_get_keyboard_mapping_reply(X,
		xcb_get_keyboard_mapping(X, (xcb_keycode_t)lo, (uint8_t)(hi - lo + 1)), NULL);
	if (!m) return;
	xcb_keysym_t *syms = xcb_get_keyboard_mapping_keysyms(m);
	int per = m->keysyms_per_keycode;
	for (int k = 0; k < NK; k++) {
		for (int code = lo; code <= hi && !keycode[k]; code++)
			for (int j = 0; j < per; j++) if (syms[(code - lo) * per + j] == keys[k].sym) { keycode[k] = (xcb_keycode_t)code; break; }
		/* also with Caps Lock and Num Lock on */
		static const uint16_t locks[] = { 0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2, XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2 };
		for (int l = 0; l < 4 && keycode[k]; l++)
			xcb_grab_key(X, 1, scr->root, (uint16_t)(XCB_MOD_MASK_4 | keys[k].mods | locks[l]), keycode[k],
				XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
	}
	free(m);
}

static void key(xcb_key_press_event_t *e) {
	uint16_t mods = e->state & (XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1);
	for (int k = 0; k < NK; k++) {
		if (e->detail != keycode[k] || mods != keys[k].mods) continue;
		struct client *c = find(focused);
		switch (keys[k].what) {
		case 1: {
			const char *t = getenv("PANORAMA_X11_TERM");
			spawn(t && *t ? t : "x-terminal-emulator || xterm");
			break;
		}
		case 2: close_client(c); break;
		case 3: {   /* the least recent tiled one to the front */
			struct client *o = NULL;
			for (int i = 0; i < ncl; i++) if (!cl[i].floating && &cl[i] != c && (!o || cl[i].last < o->last)) o = &cl[i];
			if (o) focus(o);
			break;
		}
		case 4: set_full(c, c && !c->full); break;
		case 5: running = false; break;
		}
	}
}

/* ---- the rest of X's requests ---- */

static void configure_request(xcb_configure_request_event_t *e) {
	struct client *c = find(e->window);
	if (c && !c->floating) {   /* its place is the grid's: say so */
		xcb_configure_notify_event_t ev = { .response_type = XCB_CONFIGURE_NOTIFY, .event = c->win, .window = c->win,
			.x = (int16_t)c->x, .y = (int16_t)c->y, .width = (uint16_t)(c->w - (c->full ? 0 : 2 * BORDER)),
			.height = (uint16_t)(c->h - (c->full ? 0 : 2 * BORDER)), .border_width = c->full ? 0 : BORDER };
		xcb_send_event(X, 0, c->win, XCB_EVENT_MASK_STRUCTURE_NOTIFY, (const char *)&ev);
		xcb_flush(X);
		return;
	}
	uint32_t v[7];
	uint16_t mask = 0;
	int i = 0;
	if (e->value_mask & XCB_CONFIG_WINDOW_X) { mask |= XCB_CONFIG_WINDOW_X; v[i++] = (uint32_t)e->x; }
	if (e->value_mask & XCB_CONFIG_WINDOW_Y) { mask |= XCB_CONFIG_WINDOW_Y; v[i++] = (uint32_t)e->y; }
	if (e->value_mask & XCB_CONFIG_WINDOW_WIDTH) { mask |= XCB_CONFIG_WINDOW_WIDTH; v[i++] = e->width; }
	if (e->value_mask & XCB_CONFIG_WINDOW_HEIGHT) { mask |= XCB_CONFIG_WINDOW_HEIGHT; v[i++] = e->height; }
	if (e->value_mask & XCB_CONFIG_WINDOW_BORDER_WIDTH) { mask |= XCB_CONFIG_WINDOW_BORDER_WIDTH; v[i++] = e->border_width; }
	if (e->value_mask & XCB_CONFIG_WINDOW_SIBLING) { mask |= XCB_CONFIG_WINDOW_SIBLING; v[i++] = e->sibling; }
	if (e->value_mask & XCB_CONFIG_WINDOW_STACK_MODE) { mask |= XCB_CONFIG_WINDOW_STACK_MODE; v[i++] = e->stack_mode; }
	xcb_configure_window(X, e->window, mask, v);
	xcb_flush(X);
}

static void client_message(xcb_client_message_event_t *e) {
	struct client *c = find(e->window);
	if (!c) return;
	if (e->type == E._NET_ACTIVE_WINDOW) focus(c);
	else if (e->type == E._NET_CLOSE_WINDOW) close_client(c);
	else if (e->type == E._NET_WM_STATE && (e->data.data32[1] == E._NET_WM_STATE_FULLSCREEN || e->data.data32[2] == E._NET_WM_STATE_FULLSCREEN)) {
		uint32_t act = e->data.data32[0];   /* 0 remove, 1 add, 2 toggle */
		set_full(c, act == 1 || (act == 2 && !c->full));
	}
}

static bool become_wm(void) {
	uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
	xcb_generic_error_t *err = xcb_request_check(X, xcb_change_window_attributes_checked(X, scr->root, XCB_CW_EVENT_MASK, &mask));
	if (err) { free(err); return false; }
	return true;
}

static void ewmh_setup(void) {
	check_win = xcb_generate_id(X);
	xcb_create_window(X, XCB_COPY_FROM_PARENT, check_win, scr->root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY,
		XCB_COPY_FROM_PARENT, 0, NULL);
	xcb_ewmh_set_supporting_wm_check(&E, scr->root, check_win);
	xcb_ewmh_set_supporting_wm_check(&E, check_win, check_win);
	xcb_ewmh_set_wm_name(&E, check_win, 8, "Panorama");
	xcb_atom_t sup[] = { E._NET_SUPPORTED, E._NET_SUPPORTING_WM_CHECK, E._NET_WM_NAME, E._NET_CLIENT_LIST,
		E._NET_ACTIVE_WINDOW, E._NET_CLOSE_WINDOW, E._NET_WM_STATE, E._NET_WM_STATE_FULLSCREEN,
		E._NET_WM_WINDOW_TYPE, E._NET_WM_WINDOW_TYPE_DIALOG };
	xcb_ewmh_set_supported(&E, 0, sizeof(sup) / sizeof(sup[0]), sup);
}

int main(int argc, char **argv) {
	const char *start = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-s") && i + 1 < argc) start = argv[++i];
		else { fprintf(stderr, "usage: panorama-x11 [-s 'startup command']\n"); return 2; }
	}
	int sn = 0;
	X = xcb_connect(NULL, &sn);
	if (xcb_connection_has_error(X)) { say("no X display (%s)", getenv("DISPLAY") ? getenv("DISPLAY") : "DISPLAY not set"); return 1; }
	xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(X));
	for (int i = 0; i < sn; i++) xcb_screen_next(&it);
	scr = it.data;
	if (!become_wm()) { say("another window manager runs on %s", getenv("DISPLAY")); return 1; }
	signal(SIGCHLD, SIG_IGN);
	xcb_ewmh_init_atoms_replies(&E, xcb_ewmh_init_atoms(X, &E), NULL);
	WM_PROTOCOLS = atom("WM_PROTOCOLS"); WM_DELETE = atom("WM_DELETE_WINDOW");
	WM_TAKE_FOCUS = atom("WM_TAKE_FOCUS"); WM_STATE = atom("WM_STATE");
	ewmh_setup();
	grab_keys();
	/* the windows already there */
	xcb_query_tree_reply_t *t = xcb_query_tree_reply(X, xcb_query_tree(X, scr->root), NULL);
	if (t) {
		xcb_window_t *ch = xcb_query_tree_children(t);
		for (int i = 0; i < xcb_query_tree_children_length(t); i++) {
			xcb_get_window_attributes_reply_t *a = xcb_get_window_attributes_reply(X, xcb_get_window_attributes(X, ch[i]), NULL);
			bool viewable = a && a->map_state == XCB_MAP_STATE_VIEWABLE && !a->override_redirect;
			free(a);
			if (viewable) manage(ch[i]);
		}
		free(t);
	}
	update_lists();
	xcb_flush(X);
	fprintf(stderr, "panorama-x11: managing %s (%dx%d)\n", getenv("DISPLAY") ? getenv("DISPLAY") : "?",
		scr->width_in_pixels, scr->height_in_pixels);
	if (start) {
		char cmd[4096];
		snprintf(cmd, sizeof(cmd), "PANORAMA_X11_PID=%d; export PANORAMA_X11_PID; %s", (int)getpid(), start);
		spawn(cmd);
	}
	xcb_generic_event_t *ev;
	while (running && (ev = xcb_wait_for_event(X))) {
		switch (ev->response_type & 0x7f) {
		case XCB_MAP_REQUEST: manage(((xcb_map_request_event_t *)ev)->window); break;
		case XCB_UNMAP_NOTIFY: {
			xcb_unmap_notify_event_t *e = (void *)ev;
			if (e->event == e->window || e->event == scr->root) unmanage(e->window);
			break;
		}
		case XCB_DESTROY_NOTIFY: unmanage(((xcb_destroy_notify_event_t *)ev)->window); break;
		case XCB_CONFIGURE_REQUEST: configure_request((void *)ev); break;
		case XCB_BUTTON_PRESS: {
			xcb_button_press_event_t *e = (void *)ev;
			struct client *c = find(e->event);
			if (c && c->win != focused) focus(c);
			xcb_allow_events(X, XCB_ALLOW_REPLAY_POINTER, e->time);   /* and the click goes on to the app */
			xcb_flush(X);
			break;
		}
		case XCB_KEY_PRESS: key((void *)ev); break;
		case XCB_CLIENT_MESSAGE: client_message((void *)ev); break;
		}
		free(ev);
	}
	xcb_ewmh_connection_wipe(&E);
	xcb_disconnect(X);
	return 0;
}
