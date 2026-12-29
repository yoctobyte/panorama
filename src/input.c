/* Panorama: input. Keys, pointer, and finding the app under the pointer
 * through each window's scale. */
#include <linux/input-event-codes.h>
#include <math.h>
#include <wlr/util/edges.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/backend/session.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>
#include "ime.h"
#include "prefs.h"
#include "fontpath.h"
#include "frame.h"
#include "dock.h"
#include "startmenu.h"
#include "desktop_icons.h"
#include "calendar.h"
#include "panorama.h"
#include "lock.h"
#include "kbd.h"
#include "a11y.h"
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_pointer_gestures_v1.h>
#include "theme.h"
#include "bars.h"
#include "search.h"
#include "tasks.h"
#include "config.h"
#include <limits.h>
#include <unistd.h>
#include "monitor.h"
#include "notify.h"
#include "menu.h"
#include "update.h"
#include "system.h"

static bool in_rect(struct pano_rect r, double x, double y) {
	return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static struct wlr_surface *window_surface_at(struct pano_window *win, double lx, double ly,
		double *sx, double *sy, bool *popup_out) {
	double x0, y0, s;
	window_transform(win, &x0, &y0, &s);
	if (s <= 0) return NULL;
	double rx = (lx - x0) / s, ry = (ly - y0) / s;
	bool popup, *pp = popup_out ? popup_out : &popup;
	struct wlr_surface *surface = win_surface_at(win, rx, ry, sx, sy, pp);
	if (!surface) return NULL;
	/* inside the tile, or one of its popups (menus may reach beyond it) */
	if (in_rect(win->cur, lx, ly) || *pp) {
		return surface;
	}
	return NULL;
}

struct pano_window *window_at(struct pano_server *server, double lx, double ly,
		struct wlr_surface **surface, double *sx, double *sy) {
	struct pano_shell *sh = server->shell;
	*surface = NULL;
	if (sh->fullscreen && sh->fullscreen->mapped) {
		*surface = window_surface_at(sh->fullscreen, lx, ly, sx, sy, NULL);
		return *surface || in_rect(sh->fullscreen->cur, lx, ly) ? sh->fullscreen : NULL;
	}
	struct pano_window *order[256];
	int count = windows_in_order(server, order, 256);
	/* popups first: they float above the tiles */
	for (int i = count - 1; i >= 0; i--) {
		struct pano_window *w = order[i];
		if (!w->visible) continue;
		bool popup;
		struct wlr_surface *s = window_surface_at(w, lx, ly, sx, sy, &popup);
		if (s && popup) {
			*surface = s;
			return w;
		}
	}
	for (int i = count - 1; i >= 0; i--) {
		struct pano_window *w = order[i];
		if (!w->visible || !in_rect(w->cur, lx, ly)) continue;
		*surface = window_surface_at(w, lx, ly, sx, sy, NULL);
		return w;
	}
	return NULL;
}

static const char *edge_cursor(uint32_t edges);
static struct pano_window *edge_at(struct pano_server *server, double x, double y, uint32_t *edges);

/* Only the window in focus takes app input (user 2026-11-29, 93): a tile
 * out of focus gets no pointer, wheel or click; a left click focuses it
 * (or swaps it in), a right click opens Panorama's window menu. Its own
 * dialogs count as the focused window; free layout is click-through, as
 * a classic desktop. */
static bool takes_input(struct pano_window *w) {
	struct pano_shell *sh = w ? w->sh : NULL;
	if (!sh) return false;
	if (sh->free_mode || sh->fullscreen == w || sh->focus == w || w->nnt) return true;   /* NNT: a classic desktop */
	struct pano_window *f = sh->focus;
	if (!f) return false;
	for (struct pano_window *p = win_parent(w); p; p = win_parent(p)) if (p == f) return true;
	for (struct pano_window *p = win_parent(f); p; p = win_parent(p)) if (p == w) return true;
	return false;
}

/* While a button is held for an app, the pointer stays with the surface it
 * was pressed on (an implicit grab, as X and Wayland expect): it follows
 * outside the window, so drag loops and Win32's GetCursorPos (NNT) see
 * where it really is. */
static struct { struct wlr_surface *s; double ox, oy, sc; } held;

void cursor_update_focus(struct pano_server *server, uint32_t time) {
	if (server->cursor_mode != CURSOR_PASSTHROUGH) return;
	double sx, sy;
	struct wlr_surface *surface;
	uint32_t edges;
	struct wlr_seat_pointer_state *ps = &server->seat->pointer_state;
	if (ps->button_count > 0 && !server->swallow_release && ps->focused_surface && ps->focused_surface == held.s) {
		wlr_seat_pointer_notify_motion(server->seat, time,
			(server->cursor->x - held.ox) / held.sc, (server->cursor->y - held.oy) / held.sc);
		return;
	}
	if (!menu_open() && edge_at(server, server->cursor->x, server->cursor->y, &edges)) {
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, edge_cursor(edges));
		return;
	}
	struct pano_window *w = window_at(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy);
	if (startmenu_motion(server, server->cursor->x, server->cursor->y) |
			menu_motion(server, server->cursor->x, server->cursor->y) || (w && !takes_input(w))) surface = NULL;
	if (surface) {
		wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat, time, sx, sy);
		/* where the surface's origin is, for a grab that leaves it */
		double x0, y0, s = 1;
		if (w) window_transform(w, &x0, &y0, &s);
		held.s = surface;
		held.sc = s > 0 ? s : 1;
		held.ox = server->cursor->x - sx * held.sc;
		held.oy = server->cursor->y - sy * held.sc;
		/* it cannot draw its own pointer: show that it is not answering */
		if (w && w->unresponsive) wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "wait");
	} else {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, cursor_idle_name(server));
		wlr_seat_pointer_clear_focus(server->seat);
	}
}

/* ---- dragging a window: it snaps to the grid, the others make room (25);
 * dropped on the main window, the two swap (27) ---- */

void drag_begin(struct pano_server *server, struct pano_window *win) {
	if (!win || !win->mapped || win->sh->fullscreen == win) return;
	struct pano_drag *d = &server->drag;
	d->win = win;
	d->off_x = server->cursor->x - win->cur.x;
	d->off_y = server->cursor->y - win->cur.y;
	d->swap = NULL;
	d->has_ghost = false;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		w->dsave = (struct pano_saved){ w->k, w->has_pos, w->has_pin, w->r, w->c, w->pin_r, w->pin_c };
	}
	server->cursor_mode = CURSOR_DRAG;
	wlr_seat_pointer_clear_focus(server->seat);
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "grabbing");
	shell_focus(win);
	server_schedule_frame(server);
}

static void restore_dsave(struct pano_server *server, bool positions) {
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		w->k = w->dsave.k;
		if (positions) {
			w->has_pos = w->dsave.has_pos; w->r = w->dsave.r; w->c = w->dsave.c;
			w->has_pin = w->dsave.has_pin; w->pin_r = w->dsave.pin_r; w->pin_c = w->dsave.pin_c;
		}
	}
}

static void drag_motion(struct pano_server *server) {
	struct pano_drag *d = &server->drag;
	struct pano_window *win = d->win;
	double px = server->cursor->x, py = server->cursor->y;
	win->cur.x = px - d->off_x;
	win->cur.y = py - d->off_y;
	server_schedule_frame(server);
	struct pano_shell *at = shell_at(server, px, py);
	if (at && at != win->sh) {
		/* dragged onto another screen: it moves there */
		restore_dsave(server, true);
		d->swap = NULL;
		shell_move_to_screen(win, at);
		struct pano_window *w;
		wl_list_for_each(w, &server->windows, link) {
			w->dsave = (struct pano_saved){ w->k, w->has_pos, w->has_pin, w->r, w->c, w->pin_r, w->pin_c };
		}
		if (at->free_mode) {
			win->has_free = true;
			win->free = win->cur;
		}
	}
	if (server->shell->free_mode) {
		/* free mode: it goes where it is put */
		win->free.x = win->cur.x;
		win->free.y = win->cur.y;
		win->target = win->free;
		d->has_ghost = false;
		return;
	}

	struct wlr_box sb;
	if (!screen_box(server, &sb)) return;
	struct pano_window *main = shell_main_window(server, win);
	if (main && main->k > win->k && in_rect(d->swap ? d->swap_rect : main->target, px, py)) {
		if (!d->swap) {
			/* over the main window: everything goes back, ready to swap */
			restore_dsave(server, true);
			win->has_pin = false;
			shell_arrange(server);
			d->swap = main;
			d->swap_rect = main->target;
		}
		d->has_ghost = true;
		d->ghost = d->swap_rect;
		return;
	}
	d->swap = NULL;
	int n = server->shell->n, k = win->k < n ? win->k : n, r, c;
	double gap = round(sb.height * 20.0 / 2160.0);
	grid_cell_at(n, k, win->cur.x - sb.x, win->cur.y - sb.y, sb.width, sb.height, gap, &r, &c);
	if (!win->has_pin || win->pin_r != r || win->pin_c != c) {
		restore_dsave(server, false);   /* sizes squeezed by an earlier spot come back */
		win->has_pin = true; win->pin_r = r; win->pin_c = c;
		shell_arrange(server);
	}
	double x, y, w, h;
	grid_box(server->shell->n, win->pin_r, win->pin_c, k, sb.width, sb.height, gap, &x, &y, &w, &h);
	d->has_ghost = true;
	d->ghost = (struct pano_rect){ sb.x + x, sb.y + y, w, h };
}

static void drag_end(struct pano_server *server, uint32_t time) {
	struct pano_drag *d = &server->drag;
	struct pano_window *win = d->win;
	server->cursor_mode = CURSOR_PASSTHROUGH;
	d->has_ghost = false;
	d->win = NULL;
	if (win && d->swap) {
		restore_dsave(server, true);
		win->has_pin = false;
		shell_promote(win);
	} else {
		server->shell->scene = SCENE_CUSTOM;
		shell_arrange(server);
		prefs_learn_window(win);
	}
	d->swap = NULL;
	cursor_update_focus(server, time);
}

/* ---- keyboard ---- */

static bool key_alt;   /* Alt held besides MOD (and MOD is not Alt) */

static bool handle_keybinding(struct pano_server *server, xkb_keysym_t sym, bool shift) {
	struct pano_shell *sh = server->shell;
	struct pano_window *f = sh->focus && sh->focus->mapped ? sh->focus : NULL;
	switch (sym) {
	case XKB_KEY_F1: case XKB_KEY_F2: case XKB_KEY_F3: case XKB_KEY_F4:   /* window sets (feature-workspaces) */
		if (!shell_sets_on()) return false;
		if (shift) shell_send_to_set(f, (int)(sym - XKB_KEY_F1));
		else shell_show_set(server->shell, (int)(sym - XKB_KEY_F1));
		break;
	case XKB_KEY_1: case XKB_KEY_2: case XKB_KEY_3: case XKB_KEY_4: case XKB_KEY_5:
		shell_set_scene(server, (enum pano_scene)(sym - XKB_KEY_0));
		break;
	case XKB_KEY_l:   /* lock the screen (feature-users) */
		lock_start(server, NULL);
		break;
	case XKB_KEY_space:
		if (shift) kbd_next(server);   /* MOD+Shift+Space: the next keyboard layout (110) */
		else search_toggle(server);
		break;
	case XKB_KEY_Tab:
		shell_toggle_overview(server, NULL);
		break;
	case XKB_KEY_grave: case XKB_KEY_p:
		shell_walk_recent(server, shift ? -1 : 1);   /* held: further back (32) */
		break;
	case XKB_KEY_plus: case XKB_KEY_equal: case XKB_KEY_KP_Add:
		shell_grow(f);
		break;
	case XKB_KEY_minus: case XKB_KEY_KP_Subtract:
		shell_shrink(f);
		break;
	case XKB_KEY_f:
		shell_toggle_fullscreen(f);
		break;
	case XKB_KEY_Return:
		shell_promote(f);
		break;
	case XKB_KEY_Left: shell_move_cell(f, 0, -1); break;
	case XKB_KEY_Right: shell_move_cell(f, 0, 1); break;
	case XKB_KEY_Up: shell_move_cell(f, -1, 0); break;
	case XKB_KEY_Down: shell_move_cell(f, 1, 0); break;
	case XKB_KEY_bracketleft: case XKB_KEY_bracketright:
		sh->grid.fixed_n = sh->n + (sym == XKB_KEY_bracketright ? 1 : -1);
		if (sh->grid.fixed_n < 1) sh->grid.fixed_n = 1;
		if (sh->grid.fixed_n > GRID_MAX_N) sh->grid.fixed_n = GRID_MAX_N;
		sh->grid.auto_n = false;
		shell_arrange(server);
		break;
	case XKB_KEY_backslash:
		sh->grid.auto_n = true;
		shell_arrange(server);
		break;
	case XKB_KEY_c: {
		sh->grid.centre = !sh->grid.centre;
		struct pano_window *w;
		wl_list_for_each(w, &server->windows, link) w->has_pin = false;
		struct pano_window *m = shell_main_window(server, NULL);
		if (m) m->has_pos = false;
		shell_arrange(server);
		break;
	}
	case XKB_KEY_s:
		if (key_alt) { a11y_toggle_reader(server); break; }   /* MOD+Alt+S: the screen reader, as in GNOME (111) */
		if (f) f->selected = !f->selected;
		break;
	case XKB_KEY_k:
		shell_mark_child(f);
		break;
	case XKB_KEY_q:
		tasks_close(f, shift);   /* MOD+Shift+Q: kill (76) */
		break;
	case XKB_KEY_t:
		launch_terminal(server);
		break;
	case XKB_KEY_u:   /* update in place: the new build, the same layout (100) */
		update_request(server);
		break;
	case XKB_KEY_b:
		bars_show_all(server, !bars_all());
		break;
	case XKB_KEY_h:   /* the help app (86); the built-in tile when it is not installed */
		if (!own_app_toggle(server, "panorama-help")) shell_toggle_tile(server, TILE_HELP);
		break;
	case XKB_KEY_n:   /* the notifications app (98), or the built-in tile */
		notify_open(server, false);
		break;
	case XKB_KEY_y:
		shell_toggle_tile(server, TILE_TRAY);
		break;
	case XKB_KEY_comma:
		shell_toggle_tile(server, TILE_SETTINGS);
		break;
	case XKB_KEY_i:
		shell_toggle_tile(server, TILE_MONITOR);
		break;
	case XKB_KEY_g:
		shell_toggle_free(server);
		break;
	case XKB_KEY_a:
		shell_toggle_auto(server);
		break;
	case XKB_KEY_o:
		/* to the next screen (Shift: the one before) */
		shell_next_screen(f, shift ? -1 : 1);
		break;
	case XKB_KEY_m:
		shell_cycle_render(server, shift ? NULL : f);
		break;
	case XKB_KEY_Escape:
		wl_display_terminate(server->wl_display);
		break;
	default:
		return false;
	}
	return true;
}

static void keyboard_handle_modifiers(struct wl_listener *listener, void *data) {
	struct pano_keyboard *kb = wl_container_of(listener, kb, modifiers);
	if (!(wlr_keyboard_get_modifiers(kb->wlr_keyboard) & kb->server->mod)) shell_walk_end(kb->server);   /* MOD let go */
	if (ime_modifiers(kb->wlr_keyboard)) return;
	wlr_seat_set_keyboard(kb->server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(kb->server->seat, &kb->wlr_keyboard->modifiers);
}

/* Key repeat for search (the compositor's own text field). */
static struct {
	struct wl_event_source *timer;
	struct pano_server *server;
	xkb_keysym_t sym;
	char utf8[16];
	uint32_t mods;
} rep;

static int repeat_fire(void *data) {
	if (!search_active() || !rep.sym) return 0;
	search_key(rep.server, rep.sym, rep.utf8, rep.mods);
	wl_event_source_timer_update(rep.timer, 40);
	return 0;
}

static void repeat_start(struct pano_keyboard *kb, xkb_keysym_t sym, const char *utf8, uint32_t mods) {
	if (sym == XKB_KEY_Return || sym == XKB_KEY_Escape || sym == XKB_KEY_KP_Enter) return;
	if (!rep.timer) {
		rep.timer = wl_event_loop_add_timer(wl_display_get_event_loop(kb->server->wl_display), repeat_fire, NULL);
	}
	rep.server = kb->server;
	rep.sym = sym;
	snprintf(rep.utf8, sizeof(rep.utf8), "%s", utf8);
	rep.mods = mods;
	wl_event_source_timer_update(rep.timer, 500);
}

static void repeat_stop(void) {
	rep.sym = 0;
	if (rep.timer) wl_event_source_timer_update(rep.timer, 0);
}

/* Keys that always work, whatever has focus: Ctrl+Alt+F1..F12 switches
 * console (to GNOME and back, when we run on our own), Ctrl+Alt+T opens a
 * terminal, Ctrl+Alt+Backspace ends Panorama. The way out must never depend on the rest of the shell. */
static bool system_key(struct pano_server *server, struct pano_keyboard *kb, uint32_t keycode) {
	const xkb_keysym_t *syms;
	int n = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, keycode, &syms);
	uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
	bool ctrl_alt = (mods & WLR_MODIFIER_CTRL) && (mods & WLR_MODIFIER_ALT);
	for (int i = 0; i < n; i++) {
		xkb_keysym_t s = syms[i];
		if (s >= XKB_KEY_XF86Switch_VT_1 && s <= XKB_KEY_XF86Switch_VT_12) {
			if (server->session) {
				wlr_session_change_vt(server->session, s - XKB_KEY_XF86Switch_VT_1 + 1);
			}
			return true;
		}
		/* a terminal, whatever state the shell is in (91) */
		if (ctrl_alt && (s == XKB_KEY_t || s == XKB_KEY_T) && !lock_active()) {
			launch_terminal(server);
			return true;
		}
		/* not while a locker is up: the user's work stays (another VT still works) */
		if ((s == XKB_KEY_Terminate_Server || (ctrl_alt && s == XKB_KEY_BackSpace)) && !(lock_active() && lock_available())) {
			wlr_log(WLR_INFO, "Ctrl+Alt+Backspace: ending Panorama");
			wl_display_terminate(server->wl_display);
			return true;
		}
	}
	return false;
}

/* The modifier pressed and let go alone (behaviour.mod_tap): Win95's start
 * menu, GNOME's activities. Any other key or a click in between, or a long
 * hold, is not a tap. The app saw the key as usual. */
static bool tap_armed;
static uint32_t tap_ms;

static bool mod_tap_key(struct pano_server *server, struct pano_keyboard *kb, uint32_t keycode) {
	xkb_keysym_t s = xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode);
	if (server->mod & WLR_MODIFIER_LOGO) return s == XKB_KEY_Super_L || s == XKB_KEY_Super_R;
	if (server->mod & WLR_MODIFIER_ALT) return s == XKB_KEY_Alt_L || s == XKB_KEY_Alt_R || s == XKB_KEY_Meta_L || s == XKB_KEY_Meta_R;
	return false;
}

static void mod_tap(struct pano_server *server, struct pano_keyboard *kb, uint32_t keycode, bool pressed, uint32_t mods, uint32_t ms) {
	bool is_mod = mod_tap_key(server, kb, keycode);
	if (pressed) {
		tap_armed = is_mod && !(mods & ~server->mod);
		tap_ms = ms;
		return;
	}
	if (!is_mod || !tap_armed) return;
	tap_armed = false;
	if (ms - tap_ms > 600) return;
	const char *what = theme_behaviour("mod_tap");
	if (!strcmp(what, "start_menu")) startmenu_toggle(server);
	else if (!strcmp(what, "overview")) shell_toggle_overview(server, NULL);
	else if (!strcmp(what, "search")) search_toggle(server);
}

static void keyboard_handle_key(struct wl_listener *listener, void *data) {
	struct pano_keyboard *kb = wl_container_of(listener, kb, key);
	struct pano_server *server = kb->server;
	struct wlr_keyboard_key_event *event = data;
	uint32_t keycode = event->keycode + 8;
	bool handled = false;
	uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
	static int debug_keys = -1;
	if (debug_keys < 0) debug_keys = getenv("PANORAMA_DEBUG_KEYS") != NULL;
	if (debug_keys && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		char name[64];
		xkb_keysym_get_name(xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode), name, sizeof(name));
		wlr_log(WLR_INFO, "key %u %s mods 0x%x (MOD 0x%x) from %s", keycode, name, mods, server->mod,
			kb->wlr_keyboard->base.name ? kb->wlr_keyboard->base.name : "?");
	}
	if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED && system_key(server, kb, keycode)) return;
	if (lock_active()) {   /* locked: every key to the locker; MOD+L starts one again */
		if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED && (mods & server->mod) &&
				xkb_keysym_to_lower(xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode)) == XKB_KEY_l)
			lock_start(server, NULL);
		lock_keyboard_focus(server);
		wlr_seat_set_keyboard(server->seat, kb->wlr_keyboard);
		wlr_seat_keyboard_notify_key(server->seat, event->time_msec, event->keycode, event->state);
		return;
	}
	mod_tap(server, kb, keycode, event->state == WL_KEYBOARD_KEY_STATE_PRESSED, mods, event->time_msec);
	if (notify_menu_open() && event->state == WL_KEYBOARD_KEY_STATE_PRESSED &&
			xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode) == XKB_KEY_Escape) {
		notify_menu_close();   /* a tray menu: Escape closes it */
		server_schedule_frame(server);
		return;
	}
	if (calendar_open() && event->state == WL_KEYBOARD_KEY_STATE_PRESSED &&
			calendar_key(server, xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode))) return;
	if (startmenu_open() && !mod_tap_key(server, kb, keycode)) {   /* so does the start menu */
		if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED)
			startmenu_key(server, xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode));
		return;
	}
	if (menu_open()) {   /* the window menu takes the keyboard while open */
		if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED)
			menu_key(server, xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode));
		return;
	}
	if (bars_keyboard() && !(mods & server->mod) && event->state == WL_KEYBOARD_KEY_STATE_PRESSED &&
			bars_key(server, xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode))) return;
	if ((mods & server->mod) && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		/* level-0 syms, so MOD+Shift+= still reads as '=' */
		const xkb_keysym_t *syms;
		xkb_layout_index_t layout = xkb_state_key_get_layout(kb->wlr_keyboard->xkb_state, keycode);
		int n = xkb_keymap_key_get_syms_by_level(kb->wlr_keyboard->keymap, keycode, layout, 0, &syms);
		for (int i = 0; i < n && !handled; i++) {
			key_alt = (mods & WLR_MODIFIER_ALT) && server->mod != WLR_MODIFIER_ALT;   /* MOD+Alt (a11y) */
			handled = handle_keybinding(server, xkb_keysym_to_lower(syms[i]), mods & WLR_MODIFIER_SHIFT);
		}
	}
	if (!handled && search_active()) {
		/* search takes every key while open; releases too (the app saw no press) */
		if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
			xkb_keysym_t sym = xkb_state_key_get_one_sym(kb->wlr_keyboard->xkb_state, keycode);
			char utf8[16] = "";
			xkb_state_key_get_utf8(kb->wlr_keyboard->xkb_state, keycode, utf8, sizeof(utf8));
			search_key(server, sym, utf8, mods);
			repeat_start(kb, sym, utf8, mods);
		} else {
			repeat_stop();
		}
		return;
	}
	if (!handled && (bars_all() || server->shell->tiles[TILE_HELP].on || server->shell->in_overview) &&
			event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		const xkb_keysym_t *syms;
		int n = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, keycode, &syms);
		if (n > 0 && syms[0] == XKB_KEY_Escape) {
			if (server->shell->in_overview) {
				shell_toggle_overview(server, NULL);   /* Escape leaves the overview, as MOD+Tab */
			} else if (server->shell->tiles[TILE_HELP].on) {
				shell_toggle_tile(server, TILE_HELP);
			} else {
				bars_show_all(server, false);
			}
			handled = true;
		}
	}
	if (!handled && ime_key(kb->wlr_keyboard, event->time_msec, event->keycode, event->state)) handled = true;
	if (!handled) {
		wlr_seat_set_keyboard(server->seat, kb->wlr_keyboard);
		wlr_seat_keyboard_notify_key(server->seat, event->time_msec, event->keycode, event->state);
	}
}

static void keyboard_handle_destroy(struct wl_listener *listener, void *data) {
	struct pano_keyboard *kb = wl_container_of(listener, kb, destroy);
	wl_list_remove(&kb->modifiers.link);
	wl_list_remove(&kb->key.link);
	wl_list_remove(&kb->destroy.link);
	wl_list_remove(&kb->link);
	free(kb);
}

static void new_keyboard(struct pano_server *server, struct wlr_input_device *device, bool own_keymap) {
	struct wlr_keyboard *wlr_keyboard = wlr_keyboard_from_input_device(device);
	struct pano_keyboard *kb = calloc(1, sizeof(*kb));
	kb->server = server;
	kb->wlr_keyboard = wlr_keyboard;
	if (!own_keymap) {
		/* the user's layouts (kbd.c: the config, GNOME's, the environment) */
		struct xkb_keymap *keymap = kbd_keymap();
		if (keymap) {
			wlr_keyboard_set_keymap(wlr_keyboard, keymap);
			xkb_keymap_unref(keymap);
			if (kbd_group()) wlr_keyboard_notify_modifiers(wlr_keyboard, 0, 0, 0, (uint32_t)kbd_group());   /* the layout in use */
		}
		wlr_keyboard_set_repeat_info(wlr_keyboard, 25, 600);
	}
	kb->modifiers.notify = keyboard_handle_modifiers;
	wl_signal_add(&wlr_keyboard->events.modifiers, &kb->modifiers);
	kb->key.notify = keyboard_handle_key;
	wl_signal_add(&wlr_keyboard->events.key, &kb->key);
	kb->destroy.notify = keyboard_handle_destroy;
	wl_signal_add(&device->events.destroy, &kb->destroy);
	wlr_seat_set_keyboard(server->seat, wlr_keyboard);
	wl_list_insert(&server->keyboards, &kb->link);
}

static void touch_device_added(struct pano_server *server, struct wlr_input_device *device);

static void server_new_input(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, new_input);
	struct wlr_input_device *device = data;
	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		new_keyboard(server, device, false);
		break;
	case WLR_INPUT_DEVICE_POINTER:
		wlr_cursor_attach_input_device(server->cursor, device);
		break;
	case WLR_INPUT_DEVICE_SWITCH:   /* the lid (feature-hotplug-lid) */
		server_new_switch(server, device);
		break;
	case WLR_INPUT_DEVICE_TOUCH:   /* feature-touch (47) */
		wlr_cursor_attach_input_device(server->cursor, device);
		touch_device_added(server, device);
		wlr_log(WLR_INFO, "touch: %s", device->name ? device->name : "?");
		break;
	default:
		break;
	}
	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&server->keyboards)) caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	if (server->has_touch) caps |= WL_SEAT_CAPABILITY_TOUCH;
	wlr_seat_set_capabilities(server->seat, caps);
}

/* ---- pointer ---- */

/* ---- resizing by the app's edge (102) ---- */

static const char *edge_cursor(uint32_t edges) {
	const char *names[16] = { [WLR_EDGE_TOP] = "n-resize", [WLR_EDGE_BOTTOM] = "s-resize", [WLR_EDGE_LEFT] = "w-resize",
		[WLR_EDGE_RIGHT] = "e-resize", [WLR_EDGE_TOP | WLR_EDGE_LEFT] = "nw-resize", [WLR_EDGE_TOP | WLR_EDGE_RIGHT] = "ne-resize",
		[WLR_EDGE_BOTTOM | WLR_EDGE_LEFT] = "sw-resize", [WLR_EDGE_BOTTOM | WLR_EDGE_RIGHT] = "se-resize" };
	return names[edges & 15] ? names[edges & 15] : "default";
}

/* The free layout: Panorama's own window borders (102). Apps here draw no
 * resize grips (no shadows), so the border is ours: near it (inside or
 * out) the pointer resizes. The window on top wins; its inside blocks
 * the ones below. */
static struct pano_window *edge_at(struct pano_server *server, double x, double y, uint32_t *edges) {
	struct pano_shell *sh = server->shell;
	struct wlr_box sb;
	*edges = 0;
	if (!sh->free_mode || sh->fullscreen || sh->in_overview || !shell_box(sh, &sb)) return NULL;
	double m = fmax(4, sb.height / 135.0);   /* 8 px at 1080 */
	struct pano_window *order[256];
	int count = windows_in_order(server, order, 256);
	for (int i = count - 1; i >= 0; i--) {
		struct pano_window *w = order[i];
		if (!w->visible || !w->has_free || w->sh != sh) continue;
		struct pano_rect r = w->cur;
		if (x < r.x - m || x > r.x + r.w + m || y < r.y - m || y > r.y + r.h + m) continue;
		uint32_t e = 0;
		/* a framed window: the band is mostly outside, its title bar stays a title bar */
		double in = frame_shown(w) ? fmin(m, 3) : m;
		if (x >= r.x - m && x <= r.x + in) e |= WLR_EDGE_LEFT;
		if (x >= r.x + r.w - in && x <= r.x + r.w + m) e |= WLR_EDGE_RIGHT;
		if (y >= r.y - m && y <= r.y + in) e |= WLR_EDGE_TOP;
		if (y >= r.y + r.h - in && y <= r.y + r.h + m) e |= WLR_EDGE_BOTTOM;
		if (!e) return NULL;   /* its inside: not a border */
		*edges = e;
		return w;
	}
	return NULL;
}

void scale_begin(struct pano_server *server, struct pano_window *win, uint32_t edges) {
	if (server->cursor_mode != CURSOR_PASSTHROUGH || !edges) return;
	if (server->seat->pointer_state.button_count == 0) return;   /* only while the button is down */
	server->scale.own = false;
	server->scale.win = win;
	server->scale.x0 = server->cursor->x;
	server->scale.y0 = server->cursor->y;
	server->scale.r0 = win->has_free ? win->free : win->target;
	server->scale.edges = edges;
	server->cursor_mode = CURSOR_SCALE;
	wlr_seat_pointer_clear_focus(server->seat);   /* ours until the button goes up */
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, edge_cursor(edges));
}

/* how far the pointer pulled the edge outward (negative: inward) */
static double scale_pull(struct pano_server *server) {
	double dx = server->cursor->x - server->scale.x0, dy = server->cursor->y - server->scale.y0, out = 0;
	uint32_t e = server->scale.edges;
	if (e & WLR_EDGE_RIGHT) out = fmax(out, dx);
	if (e & WLR_EDGE_LEFT) out = fmax(out, -dx);
	if (e & WLR_EDGE_BOTTOM) out = fmax(out, dy);
	if (e & WLR_EDGE_TOP) out = fmax(out, -dy);
	if (out == 0) {   /* inward: the strongest pull in */
		if (e & WLR_EDGE_RIGHT) out = fmin(out, dx);
		if (e & WLR_EDGE_LEFT) out = fmin(out, -dx);
		if (e & WLR_EDGE_BOTTOM) out = fmin(out, dy);
		if (e & WLR_EDGE_TOP) out = fmin(out, -dy);
	}
	return out;
}

static void scale_motion(struct pano_server *server) {
	struct pano_window *win = server->scale.win;
	struct wlr_box sb;
	if (!win || !win->mapped || !shell_box(win->sh, &sb)) return;
	if (!(win->sh->free_mode && win->has_free)) return;   /* the grid: a step at the end */
	struct pano_rect r = server->scale.r0;
	uint32_t e = server->scale.edges;
	double dx = server->cursor->x - server->scale.x0, dy = server->cursor->y - server->scale.y0;
	/* the window keeps its shape: the width follows the edge that moved most */
	double w = r.w, aspect = r.h / r.w;
	double wh = (e & WLR_EDGE_RIGHT) ? r.w + dx : (e & WLR_EDGE_LEFT) ? r.w - dx : 0;
	double wv = (e & WLR_EDGE_BOTTOM) ? (r.h + dy) / aspect : (e & WLR_EDGE_TOP) ? (r.h - dy) / aspect : 0;
	if (wh && wv) w = fabs(wh - r.w) > fabs(wv - r.w) ? wh : wv;
	else w = wh ? wh : wv ? wv : r.w;
	w = fmax(sb.width * 0.12, fmin(sb.width, w));
	double h = w * aspect;
	/* the opposite side stays; along a single edge the top-left stays */
	double x = (e & WLR_EDGE_LEFT) ? r.x + r.w - w : r.x;
	double y = (e & WLR_EDGE_TOP) ? r.y + r.h - h : r.y;
	win->free = (struct pano_rect){ x, y, w, h };
	shell_arrange(server);
	win->cur = win->target;   /* under the hand: no animation */
	server_schedule_frame(server);
}

static void scale_end(struct pano_server *server) {
	struct pano_window *win = server->scale.win;
	server->cursor_mode = CURSOR_PASSTHROUGH;
	server->scale.win = NULL;
	if (!win || !win->mapped) return;
	prefs_learn_window(win);
	if (!(win->sh->free_mode && win->has_free)) {
		struct wlr_box sb;
		double step = shell_box(win->sh, &sb) ? sb.height / 30.0 : 40;
		double pull = scale_pull(server);
		if (pull > step) shell_grow(win);
		else if (pull < -step) shell_shrink(win);
	}
}

static void process_motion(struct pano_server *server, uint32_t time) {
	if (lock_pointer(server, time)) return;   /* locked: the locker only */
	if (server->cursor_mode == CURSOR_SCALE) {
		scale_motion(server);
		return;
	}
	if (server->cursor_mode == CURSOR_PRESS) {
		struct pano_drag *d = &server->drag;
		if (hypot(server->cursor->x - d->press_x, server->cursor->y - d->press_y) > 8) {
			drag_begin(server, d->win);
		}
		return;
	}
	if (server->cursor_mode == CURSOR_DRAG) {
		drag_motion(server);
		return;
	}
	/* the screen under the pointer is the current one (multi-monitor) */
	shell_set_current(server, shell_at(server, server->cursor->x, server->cursor->y));
	if (search_active()) {
		search_motion(server, server->cursor->x, server->cursor->y);
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, cursor_idle_name(server));
		return;
	}
	/* a button held down for an app (selecting, dragging): its pointer,
	 * the bars stay out of it (103) */
	bool app_grab = server->seat->pointer_state.button_count > 0 && !server->swallow_release;
	if (!app_grab && bars_motion(server, server->cursor->x, server->cursor->y)) {
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, cursor_idle_name(server));
		return;
	}
	if (!app_grab) frame_pointer(server, server->cursor->x, server->cursor->y);   /* frame buttons light up */
	cursor_update_focus(server, time);
}

static void cursor_motion(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, cursor_motion);
	struct wlr_pointer_motion_event *event = data;
	wlr_cursor_move(server->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	process_motion(server, event->time_msec);
}

static void cursor_motion_absolute(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *event = data;
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base, event->x, event->y);
	process_motion(server, event->time_msec);
}

static bool mod_held(struct pano_server *server) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	return kb && (wlr_keyboard_get_modifiers(kb) & server->mod);
}

static void cursor_button(struct wl_listener *listener, void *data) {
	tap_armed = false;   /* MOD+click is no tap */
	struct pano_server *server = wl_container_of(listener, server, cursor_button);
	struct wlr_pointer_button_event *event = data;
	if (lock_active()) {
		lock_pointer(server, event->time_msec);
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		return;
	}
	if (server->cursor_mode == CURSOR_PASSTHROUGH) {
		shell_set_current(server, shell_at(server, server->cursor->x, server->cursor->y));
	}
	struct pano_shell *sh = server->shell;

	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		if (frame_release(server, server->cursor->x, server->cursor->y)) return;   /* a frame button */
		dock_release(server);
		if (server->cursor_mode == CURSOR_PRESS) {
			/* MOD+click without moving: promote (30); a tile's own click */
			struct pano_window *win = server->drag.win;
			server->cursor_mode = CURSOR_PASSTHROUGH;
			server->drag.win = NULL;
			if (win && win->mapped && server->drag.tile_click) {
				struct pano_window *main = shell_main_window(server, win);
				if (win->sub) shell_unpack(win);          /* a shared cell opens up (82) */
				else if (main && main->k > win->k) shell_promote(win);   /* swaps into the big picture */
				else shell_focus(win);                     /* the same size: focus only */
			} else if (win && win->mapped) shell_promote(win);
			cursor_update_focus(server, event->time_msec);
			return;
		}
		if (server->cursor_mode == CURSOR_DRAG) {
			drag_end(server, event->time_msec);
			return;
		}
		if (server->cursor_mode == CURSOR_SCALE) {
			bool own = server->scale.own;
			scale_end(server);
			cursor_update_focus(server, event->time_msec);
			/* the app started it with its press: it gets the release */
			if (!own) wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
			return;
		}
		if (server->swallow_release) {
			server->swallow_release = false;
			return;
		}
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		return;
	}

	uint32_t edges;
	struct pano_window *ew;
	if (event->button == BTN_LEFT && server->cursor_mode == CURSOR_PASSTHROUGH && !menu_open() &&
			!search_active() && !bars_visible() &&
			(ew = edge_at(server, server->cursor->x, server->cursor->y, &edges))) {
		shell_focus(ew);
		server->scale.win = ew;
		server->scale.x0 = server->cursor->x;
		server->scale.y0 = server->cursor->y;
		server->scale.r0 = ew->free;
		server->scale.edges = edges;
		server->scale.own = true;
		server->cursor_mode = CURSOR_SCALE;
		return;
	}
	if (startmenu_click(server, server->cursor->x, server->cursor->y) ||
			calendar_click(server, server->cursor->x, server->cursor->y) ||
			menu_click(server, server->cursor->x, server->cursor->y) ||
			search_click(server, server->cursor->x, server->cursor->y) ||
			dock_press(server, server->cursor->x, server->cursor->y, event->button == BTN_RIGHT) ||
			bars_click(server, server->cursor->x, server->cursor->y) ||
			settings_click(server, server->cursor->x, server->cursor->y) ||
			monitor_click(server, server->cursor->x, server->cursor->y) ||
			notify_click(server, server->cursor->x, server->cursor->y, event->button == BTN_RIGHT)) {
		server->swallow_release = true;
		return;
	}
	double sx, sy;
	struct wlr_surface *surface;
	struct pano_window *win = window_at(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy);
	if (win && event->button == BTN_LEFT && mod_held(server)) {
		server->cursor_mode = CURSOR_PRESS;
		server->drag.win = win;
		server->drag.tile_click = false;
		server->drag.press_x = server->cursor->x;
		server->drag.press_y = server->cursor->y;
		return;
	}
	if (tasks_click(server, server->cursor->x, server->cursor->y)) {
		server->swallow_release = true;
		return;
	}
	if (!win && !sh->in_overview && desktop_icons_click(server, server->cursor->x, server->cursor->y, event->time_msec)) {
		server->swallow_release = true;
		return;
	}
	if (sh->in_overview) {
		/* picking a tile in the overview returns, with it in front (31) */
		if (win) shell_toggle_overview(server, win);
		server->swallow_release = true;
		return;
	}
	/* Panorama's frame (105): its buttons act; its title and edge are the
	 * tile's (drag to move, click to focus or promote); a double click on
	 * the title does what the theme says */
	enum frame_part fp = win && event->button == BTN_LEFT ? frame_hit(win, server->cursor->x, server->cursor->y) : FRAME_NONE;
	if (fp == FRAME_TITLE) {
		static uint32_t last_ms;
		static struct pano_window *last;
		const char *dbl = theme_behaviour("title_double_click");
		if (last == win && event->time_msec - last_ms < 400 && strcmp(dbl, "none")) {
			last = NULL;
			frame_act(win, !strcmp(dbl, "minimize") ? FRAME_MINIMIZE : FRAME_MAXIMIZE);
			server->swallow_release = true;
			return;
		} else {
			last = win;
			last_ms = event->time_msec;
		}
	}
	if (fp == FRAME_CLOSE || fp == FRAME_MINIMIZE || fp == FRAME_MAXIMIZE) {
		frame_press(win, fp);   /* acts when released over it */
		return;
	}
	if (fp == FRAME_TITLE || fp == FRAME_BORDER) {
		server->cursor_mode = CURSOR_PRESS;
		server->drag.win = win;
		server->drag.tile_click = true;
		server->drag.press_x = server->cursor->x;
		server->drag.press_y = server->cursor->y;
		return;
	}
	/* a window out of focus: the click is Panorama's, not the app's (93) */
	if (win && !takes_input(win) && event->button == BTN_RIGHT) {
		menu_show(server, win, server->cursor->x, server->cursor->y);
		server->swallow_release = true;
		return;
	}
	if (win && sh->free_mode && sh->focus != win && event->button == BTN_RIGHT) {
		menu_show(server, win, server->cursor->x, server->cursor->y);
		server->swallow_release = true;
		return;
	}
	if (win && !takes_input(win)) {
		if (event->button != BTN_LEFT) { server->swallow_release = true; return; }
		/* a tile is Panorama's (93): moved, it is dragged like MOD+drag,
		 * so a quarter can leave its shared cell (68); released where it
		 * was pressed, it is a click (tile_click) */
		server->cursor_mode = CURSOR_PRESS;
		server->drag.win = win;
		server->drag.tile_click = true;
		server->drag.press_x = server->cursor->x;
		server->drag.press_y = server->cursor->y;
		return;
	}
	if (win) shell_focus(win);
	if (win && win->nnt) nnt_raise(win);   /* a click brings a Win32 window up, as on Windows */
	wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
}

/* Win32's SetCursorPos for NNT (state socket: "pointer warp X Y", layout
 * coordinates = X root coordinates): the pointer really moves, and the app
 * under it hears of it. Only while an NNT window has the focus, so no
 * other app can take the pointer away. */
void input_warp(struct pano_server *server, const char *line) {
	double x, y;
	struct pano_window *f = server->shell ? server->shell->focus : NULL;
	if (sscanf(line, "pointer warp %lf %lf", &x, &y) != 2) return;
	if (!f || !f->nnt || lock_active()) {
		wlr_log(WLR_DEBUG, "pointer warp refused: the focus is not NNT's");
		return;
	}
	wlr_cursor_warp_closest(server->cursor, NULL, x, y);
	process_motion(server, (uint32_t)now_ms());
	wlr_seat_pointer_notify_frame(server->seat);
}

/* Tests (PANORAMA_TEST_POINTER, through the state socket): the pointer
 * as if a mouse moved and clicked, in layout coordinates:
 *   pointer move X Y      pointer down|up B   (1 left, 2 right, 3 middle) */
void input_test_pointer(struct pano_server *server, const char *line) {
	static uint32_t t;
	t = t ? t + 10 : (uint32_t)now_ms();
	double x, y;
	char what[8];
	int b;
	if (sscanf(line, "pointer move %lf %lf", &x, &y) == 2) {
		wlr_cursor_warp_closest(server->cursor, NULL, x, y);
		process_motion(server, t);
	} else if (sscanf(line, "pointer %7s %d", what, &b) == 2 && (!strcmp(what, "down") || !strcmp(what, "up"))) {
		struct wlr_pointer_button_event ev = { .time_msec = t,
			.button = b == 2 ? BTN_RIGHT : b == 3 ? BTN_MIDDLE : BTN_LEFT,
			.state = !strcmp(what, "down") ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED };
		cursor_button(&server->cursor_button, &ev);
	} else {
		return;
	}
	wlr_seat_pointer_notify_frame(server->seat);
}

static void cursor_axis(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, cursor_axis);
	struct wlr_pointer_axis_event *event = data;
	static double acc, bar_acc;
	if (lock_active()) {
		wlr_seat_pointer_notify_axis(server->seat, event->time_msec, event->orientation, event->delta,
			event->delta_discrete, event->source, event->relative_direction);
		return;
	}
	if (!mod_held(server) && event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL && bars_visible()) {
		/* over a bar: its sliders take the wheel, the app below gets nothing */
		bar_acc += event->delta_discrete ? event->delta_discrete / 120.0 * 15 : event->delta;
		double step = fabs(bar_acc) >= 15 ? bar_acc : 0;
		if (step) bar_acc = 0;
		if (bars_scroll(server, server->cursor->x, server->cursor->y, step)) return;
	}
	if (mod_held(server) && event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL) {
		/* MOD+wheel: grow and shrink the window under the pointer (26) */
		double sx, sy;
		struct wlr_surface *surface;
		struct pano_window *win = window_at(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy);
		acc += event->delta_discrete ? event->delta_discrete / 120.0 * 15 : event->delta;
		if (win && fabs(acc) >= 15) {
			if (win->sh->free_mode && win->sh->fullscreen != win && win->k > 0) {
				shell_scale_free(win, acc < 0 ? 1.15 : 1 / 1.15, server->cursor->x, server->cursor->y);
				shell_focus(win);
				shell_arrange(server);
			} else if (acc < 0) {
				shell_grow(win);
			} else {
				shell_shrink(win);
			}
			acc = 0;
		}
		return;
	}
	wlr_seat_pointer_notify_axis(server->seat, event->time_msec, event->orientation, event->delta,
		event->delta_discrete, event->source, event->relative_direction);
}

/* ---- touch (47, feature-touch): on an app, touch to the app (it gets
 * the keyboard too); on Panorama's own parts (bars, tiles, popups, the
 * desktop), while locked, and while search or a menu is open, the first
 * finger acts as the pointer: a tap is a click, a drag a drag. ---- */

#define TOUCH_MAX 10
static struct {
	bool emulating;
	int32_t emu_id;
	struct { bool on; int32_t id; double lx, ly, sx, sy, s; } pt[TOUCH_MAX];
} TS;

static int touch_slot(int32_t id, bool make) {
	for (int i = 0; i < TOUCH_MAX; i++) if (TS.pt[i].on && TS.pt[i].id == id) return i;
	if (make) for (int i = 0; i < TOUCH_MAX; i++) if (!TS.pt[i].on) { TS.pt[i].on = true; TS.pt[i].id = id; return i; }
	return -1;
}

static void emulate_button(struct pano_server *server, uint32_t time, bool down) {
	struct wlr_pointer_button_event ev = { .time_msec = time, .button = BTN_LEFT,
		.state = down ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED };
	cursor_button(&server->cursor_button, &ev);
}

static void touch_down(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, touch_down);
	struct wlr_touch_down_event *e = data;
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &e->touch->base, e->x, e->y, &lx, &ly);
	struct wlr_surface *surface = NULL;
	double sx = 0, sy = 0;
	struct pano_window *w = NULL;
	bool own = lock_active() || search_active() || menu_open() || startmenu_open() || calendar_open() || bars_visible();
	if (!own) w = window_at(server, lx, ly, &surface, &sx, &sy);
	if (w && surface && takes_input(w) && server->cursor_mode == CURSOR_PASSTHROUGH) {
		int k = touch_slot(e->touch_id, true);
		if (k < 0) return;
		double x0, y0, s;
		window_transform(w, &x0, &y0, &s);
		TS.pt[k].lx = lx; TS.pt[k].ly = ly; TS.pt[k].sx = sx; TS.pt[k].sy = sy; TS.pt[k].s = s > 0 ? s : 1;
		if (server->shell->focus != w) shell_focus(w);
		wlr_seat_touch_notify_down(server->seat, surface, e->time_msec, e->touch_id, sx, sy);
		return;
	}
	if (TS.emulating) return;   /* one finger is the pointer */
	TS.emulating = true;
	TS.emu_id = e->touch_id;
	wlr_cursor_warp_closest(server->cursor, NULL, lx, ly);
	process_motion(server, e->time_msec);
	emulate_button(server, e->time_msec, true);
}

static void touch_motion(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, touch_motion);
	struct wlr_touch_motion_event *e = data;
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor, &e->touch->base, e->x, e->y, &lx, &ly);
	if (TS.emulating && e->touch_id == TS.emu_id) {
		wlr_cursor_warp_closest(server->cursor, NULL, lx, ly);
		process_motion(server, e->time_msec);
		return;
	}
	int k = touch_slot(e->touch_id, false);
	if (k < 0) return;
	/* in the surface it went down on, at that window's scale */
	TS.pt[k].sx += (lx - TS.pt[k].lx) / TS.pt[k].s;
	TS.pt[k].sy += (ly - TS.pt[k].ly) / TS.pt[k].s;
	TS.pt[k].lx = lx; TS.pt[k].ly = ly;
	wlr_seat_touch_notify_motion(server->seat, e->time_msec, e->touch_id, TS.pt[k].sx, TS.pt[k].sy);
}

static void touch_up(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, touch_up);
	struct wlr_touch_up_event *e = data;
	if (TS.emulating && e->touch_id == TS.emu_id) {
		TS.emulating = false;
		emulate_button(server, e->time_msec, false);
		return;
	}
	int k = touch_slot(e->touch_id, false);
	if (k < 0) return;
	TS.pt[k].on = false;
	wlr_seat_touch_notify_up(server->seat, e->time_msec, e->touch_id);
}

static void touch_cancel(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, touch_cancel);
	struct wlr_touch_cancel_event *e = data;
	if (TS.emulating && e->touch_id == TS.emu_id) {
		TS.emulating = false;
		emulate_button(server, e->time_msec, false);
		return;
	}
	int k = touch_slot(e->touch_id, false);
	if (k < 0) return;
	TS.pt[k].on = false;
	struct wlr_touch_point *p = wlr_seat_touch_get_point(server->seat, e->touch_id);
	if (p && p->client) wlr_seat_touch_notify_cancel(server->seat, p->client);
}

/* a touch screen unplugged: a finger that was the pointer lets go (else
 * the button stays down: corners and taps act as in a drag); the seat
 * loses touch with the last one */
struct touch_dev { struct pano_server *server; struct wl_listener destroy; };
static int ntouch_devs;

static void touch_device_gone(struct wl_listener *listener, void *data) {
	struct touch_dev *d = wl_container_of(listener, d, destroy);
	struct pano_server *server = d->server;
	wl_list_remove(&d->destroy.link);
	free(d);
	if (TS.emulating) emulate_button(server, 0, false);
	memset(&TS, 0, sizeof(TS));
	if (--ntouch_devs > 0) return;
	server->has_touch = false;
	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&server->keyboards)) caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	wlr_seat_set_capabilities(server->seat, caps);
}

static void touch_device_added(struct pano_server *server, struct wlr_input_device *device) {
	struct touch_dev *d = calloc(1, sizeof(*d));
	if (!d) return;
	d->server = server;
	d->destroy.notify = touch_device_gone;
	wl_signal_add(&device->events.destroy, &d->destroy);
	ntouch_devs++;
	server->has_touch = true;
}

static void touch_frame(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, touch_frame);
	wlr_seat_touch_notify_frame(server->seat);
}

/* ---- touchpad gestures (26, feature-touchpad-gestures): to the app
 * (pointer-gestures-v1: browsers zoom on a pinch), except two that are
 * Panorama's: a three-finger swipe up shows the overview and down leaves
 * it; MOD+pinch grows (out) or shrinks (in) the window under the pointer,
 * one step each time the fingers spread or close a quarter more. ---- */

static struct {
	struct wlr_pointer_gestures_v1 *g;
	bool swipe_ours, pinch_ours;
	double swipe_dy, pinch_base;
} G;

static bool mod_down(struct pano_server *server) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	return kb && (wlr_keyboard_get_modifiers(kb) & server->mod);
}

static void swipe_begin(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, swipe_begin);
	struct wlr_pointer_swipe_begin_event *e = data;
	G.swipe_ours = e->fingers >= 3 && !lock_active();
	G.swipe_dy = 0;
	if (!G.swipe_ours) wlr_pointer_gestures_v1_send_swipe_begin(G.g, server->seat, e->time_msec, e->fingers);
}

static void swipe_update(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, swipe_update);
	struct wlr_pointer_swipe_update_event *e = data;
	if (G.swipe_ours) G.swipe_dy += e->dy;
	else wlr_pointer_gestures_v1_send_swipe_update(G.g, server->seat, e->time_msec, e->dx, e->dy);
}

static void swipe_end(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, swipe_end);
	struct wlr_pointer_swipe_end_event *e = data;
	if (!G.swipe_ours) { wlr_pointer_gestures_v1_send_swipe_end(G.g, server->seat, e->time_msec, e->cancelled); return; }
	G.swipe_ours = false;
	if (e->cancelled) return;
	bool in = server->shell->in_overview;
	if ((G.swipe_dy < -60 && !in) || (G.swipe_dy > 60 && in)) shell_toggle_overview(server, NULL);
}

static void pinch_begin(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, pinch_begin);
	struct wlr_pointer_pinch_begin_event *e = data;
	G.pinch_ours = mod_down(server) && !lock_active();
	G.pinch_base = 1;
	if (!G.pinch_ours) wlr_pointer_gestures_v1_send_pinch_begin(G.g, server->seat, e->time_msec, e->fingers);
}

static void pinch_update(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, pinch_update);
	struct wlr_pointer_pinch_update_event *e = data;
	if (!G.pinch_ours) {
		wlr_pointer_gestures_v1_send_pinch_update(G.g, server->seat, e->time_msec, e->dx, e->dy, e->scale, e->rotation);
		return;
	}
	if (e->scale <= 0) return;
	double r = e->scale / G.pinch_base;
	if (r < 1.25 && r > 0.8) return;
	G.pinch_base = e->scale;
	struct wlr_surface *s = NULL;
	double sx, sy;
	struct pano_window *w = window_at(server, server->cursor->x, server->cursor->y, &s, &sx, &sy);
	if (!w) w = server->shell->focus;
	if (!w) return;
	if (r >= 1.25) shell_grow(w); else shell_shrink(w);
}

static void pinch_end(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, pinch_end);
	struct wlr_pointer_pinch_end_event *e = data;
	if (G.pinch_ours) { G.pinch_ours = false; return; }
	wlr_pointer_gestures_v1_send_pinch_end(G.g, server->seat, e->time_msec, e->cancelled);
}

static void hold_begin(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, hold_begin);
	struct wlr_pointer_hold_begin_event *e = data;
	wlr_pointer_gestures_v1_send_hold_begin(G.g, server->seat, e->time_msec, e->fingers);
}

static void hold_end(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, hold_end);
	struct wlr_pointer_hold_end_event *e = data;
	wlr_pointer_gestures_v1_send_hold_end(G.g, server->seat, e->time_msec, e->cancelled);
}

static void cursor_frame(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, cursor_frame);
	wlr_seat_pointer_notify_frame(server->seat);
}

/* ---- launch feedback: a busy pointer from starting an app until a
 * window appears (or 10 s pass); shown wherever Panorama owns the pointer ---- */

#define LAUNCH_MS 10000

const char *cursor_idle_name(struct pano_server *server) {
	return server->launching ? "progress" : "default";
}

void cursor_refresh(struct pano_server *server) {
	if (server->cursor_mode != CURSOR_PASSTHROUGH || !server->cursor_mgr) return;
	if (server->seat->pointer_state.focused_surface) return;   /* the app's own pointer */
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, cursor_idle_name(server));
}

/* Always a terminal (91): the chosen one if installed, else the first
 * installed of the known ones (xterm last). Nothing installed: say so and
 * where the way out is. */
/* The terminal a bit larger than its tiny default (user 2026-11-29, 99):
 * foot at 175%, unless the user has a foot.ini of their own; in the
 * theme's font.mono when it names one (105; fontconfig falls back) */
const char *terminal_cmd(const char *term, char *out, size_t n) {
	if (strcmp(term, "foot")) return term;   /* anything else: as it is (no copy, no length limit) */
	char p[PATH_MAX];
	const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
	if (x && *x) snprintf(p, sizeof(p), "%s/foot/foot.ini", x);
	else snprintf(p, sizeof(p), "%s/.config/foot/foot.ini", h ? h : "");
	if (access(p, F_OK) != 0) {
		const char *mono = theme_str("font.mono");
		bool ok = *mono && mono[0] != '/' && strspn(mono, FONT_FAMILY_CHARS) == strlen(mono) && strlen(mono) < 64;
		snprintf(out, n, "foot -o 'font=%s:size=14'", ok ? mono : "monospace");
		return out;
	}
	return term;
}

/* A terminal that dies at start (91, feature-terminal-dies-at-start): it is
 * installed but exits within seconds without a window (a broken GPU
 * driver, a missing library). Its command is wrapped so that its exit
 * status lands in a file; while no window has come, a timer looks each
 * second for up to TERM_WATCH_S, and on an exit starts the next installed
 * terminal. Apps are double-forked (not ours to reap), so a file, not a
 * pid. */
#define TERM_WATCH_S 10
static struct {
	struct pano_server *server;
	struct wl_event_source *timer;
	char status[PATH_MAX];   /* the exit status file of the one on trial */
	char name[128];          /* its name */
	int next;                /* the next candidate: config_terminal(next) */
	int windows;             /* windows when it was started */
	int ticks;
} TW;

static int count_windows(struct pano_server *server) {
	int n = 0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) if (w->mapped) n++;
	return n;
}

static bool term_start_from(struct pano_server *server, int from, const char *failed, int status);

static int term_watch(void *data) {
	struct pano_server *server = data;
	if (!TW.status[0]) return 0;
	if (count_windows(server) > TW.windows) { unlink(TW.status); TW.status[0] = 0; return 0; }   /* it came */
	FILE *f = fopen(TW.status, "r");
	int st = -1;
	bool exited = f && fscanf(f, "%d", &st) == 1;   /* empty: still running */
	if (f) fclose(f);
	if (exited) {
		unlink(TW.status);
		TW.status[0] = 0;
		wlr_log(WLR_ERROR, "terminal %s exited at start (status %d) without a window", TW.name, st);
		char failed[128];
		snprintf(failed, sizeof(failed), "%s", TW.name);
		if (!term_start_from(server, TW.next, failed, st))
			notice(server, "%s exited at start (status %d) and no other terminal is installed. Ctrl+Alt+F3: a text console", failed, st);
		return 0;
	}
	if (++TW.ticks < TERM_WATCH_S) wl_event_source_timer_update(TW.timer, 1000);
	else { unlink(TW.status); TW.status[0] = 0; }   /* running without a window yet: let it be */
	return 0;
}

/* start one terminal on trial (watched) */
static void term_try(struct pano_server *server, const char *term, const char *name, int next) {
	static unsigned n;
	char full[512], cmd[1024];
	const char *tc = terminal_cmd(term, full, sizeof(full));
	const char *rt = getenv("XDG_RUNTIME_DIR");
	if (TW.status[0]) unlink(TW.status);
	snprintf(TW.status, sizeof(TW.status), "%s/panorama-term-%d-%u", rt && *rt ? rt : "/tmp", (int)getpid(), ++n);
	FILE *mark = fopen(TW.status, "w");   /* watched while it exists: the wrapper writes only then */
	if (mark) fclose(mark);
	snprintf(TW.name, sizeof(TW.name), "%s", name);
	TW.next = next;
	TW.windows = count_windows(server);
	TW.ticks = 0;
	if (!TW.timer) TW.timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), term_watch, server);
	/* the status only while watched: a terminal closed later leaves no file */
	snprintf(cmd, sizeof(cmd), "%s; s=$?; [ -e '%s' ] && echo $s > '%s'", tc, TW.status, TW.status);
	launch(server, cmd);
	if (TW.timer) wl_event_source_timer_update(TW.timer, 1000);
}

/* the first installed candidate from config_terminal(from) on, except the one that failed */
static bool term_start_from(struct pano_server *server, int from, const char *failed, int status) {
	char cmd[128];
	for (int i = from; config_terminal(i); i++) {
		if (sscanf(config_terminal(i), "%127s", cmd) != 1 || !tool_exists(cmd) || (failed && !strcmp(cmd, failed))) continue;
		if (failed) {
			wlr_log(WLR_ERROR, "terminal %s failed: starting %s", failed, cmd);
			notice(server, "%s exited at start (status %d): started %s", failed, status, cmd);
		}
		term_try(server, config_terminal(i), cmd, i + 1);
		return true;
	}
	return false;
}

void launch_terminal(struct pano_server *server) {
	char want[128] = "", cmd[128];
	if (server->term) sscanf(server->term, "%127s", want);
	if (want[0] && tool_exists(want)) {
		term_try(server, server->term, want, 0);
		return;
	}
	for (int i = 0; config_terminal(i); i++) {
		if (sscanf(config_terminal(i), "%127s", cmd) != 1 || !tool_exists(cmd)) continue;
		wlr_log(WLR_ERROR, "terminal %s is not installed: starting %s", want[0] ? want : "(none)", cmd);
		notice(server, "%s is not installed: started %s", want[0] ? want : "the terminal", cmd);
		term_try(server, config_terminal(i), cmd, i + 1);
		return;
	}
	wlr_log(WLR_ERROR, "no terminal installed");
	notice(server, "No terminal installed. Ctrl+Alt+F3: a text console");
}

static int notice_done(void *data) {
	server_schedule_frame(data);
	return 0;
}

void notice(struct pano_server *server, const char *fmt, ...) {
	static struct wl_event_source *timer;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(server->notice, sizeof(server->notice), fmt, ap);
	va_end(ap);
	a11y_say(server->notice);   /* with a screen reader: spoken too (111) */
	server->notice_ms = now_ms() + 8000;
	if (!timer) timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), notice_done, server);
	if (timer) wl_event_source_timer_update(timer, 8050);
	server_schedule_frame(server);
}

bool own_app_path(const char *name, char *out, size_t n) {
	char self[PATH_MAX];
	ssize_t k = readlink("/proc/self/exe", self, sizeof(self) - 1);
	if (k > 0) {
		self[k] = 0;
		char *slash = strrchr(self, '/');
		if (slash) *slash = 0;
		snprintf(out, n, "%s/%s", self, name);
		if (access(out, X_OK) == 0) return true;
	}
	const char *path = getenv("PATH");
	char buf[4096];
	snprintf(buf, sizeof(buf), "%s", path ? path : "/usr/bin:/bin");
	for (char *sv = NULL, *d = strtok_r(buf, ":", &sv); d; d = strtok_r(NULL, ":", &sv)) {
		snprintf(out, n, "%s/%s", d, name);
		if (access(out, X_OK) == 0) return true;
	}
	return false;
}

struct pano_window *shell_find_app(struct pano_shell *sh, const char *app_id) {
	struct pano_window *w;
	wl_list_for_each(w, &sh->server->windows, link) {
		const char *id = win_app_id(w);
		if (w->mapped && w->sh == sh && id && !strcmp(id, app_id)) return w;
	}
	return NULL;
}

/* the clock and (when asked for at start) the help, as apps (86); not in
 * safe mode, which keeps to the bare minimum */
void own_apps_start(struct pano_server *server) {
	char p[PATH_MAX];
	if (server->safe) return;
	if (config_yes(SET_CLOCK_APP) && !getenv("PANORAMA_NO_CLOCK") && own_app_path("panorama-clock", p, sizeof(p)))
		spawn_app(p);
	if (server->shell->tiles[TILE_HELP].on && own_app_path("panorama-help", p, sizeof(p))) {
		server->shell->tiles[TILE_HELP].on = false;
		spawn_app(p);
	}
}

bool own_app_toggle(struct pano_server *server, const char *app_id) {
	char p[PATH_MAX];
	struct pano_shell *sh = server->shell;
	struct pano_window *w = shell_find_app(sh, app_id);
	if (w && sh->focus == w) { win_close(w); return true; }
	if (w) { shell_promote(w); shell_focus(w); return true; }
	if (!own_app_path(app_id, p, sizeof(p))) return false;
	launch(server, p);
	return true;
}

void launch(struct pano_server *server, const char *cmd) {
	char tc[256];
	spawn_app(terminal_cmd(cmd, tc, sizeof(tc)));   /* a bare "foot" (favourites, search): the larger font */
	server->launching++;
	server->launch_ms = now_ms();
	cursor_refresh(server);
}

void launch_arrived(struct pano_server *server) {
	if (!server->launching) return;
	server->launching--;
	cursor_refresh(server);
}

void launch_tick(struct pano_server *server) {
	if (server->launching && now_ms() - server->launch_ms > LAUNCH_MS) {
		server->launching = 0;
		cursor_refresh(server);
	}
}

/* ---- seat requests ---- */

static void seat_request_cursor(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, request_cursor);
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	if (server->cursor_mode == CURSOR_PASSTHROUGH &&
			server->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_surface(server->cursor, event->surface, event->hotspot_x, event->hotspot_y);
	}
}

static void seat_pointer_focus_change(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, pointer_focus_change);
	struct wlr_seat_pointer_focus_change_event *event = data;
	if (event->new_surface == NULL) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, cursor_idle_name(server));
	}
}

static void seat_request_set_selection(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, request_set_selection);
	struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(server->seat, event->source, event->serial);
}

/* Virtual keyboards and pointers (wtype, wlrctl): scripted tests, remote input. */
static struct wl_listener new_virtual_keyboard, new_virtual_pointer;
static struct pano_server *vserver;

static void handle_new_virtual_keyboard(struct wl_listener *listener, void *data) {
	struct wlr_virtual_keyboard_v1 *vk = data;
	new_keyboard(vserver, &vk->keyboard.base, true);   /* the client sends its own keymap */
	wlr_seat_set_capabilities(vserver->seat, WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD);
}

static void handle_new_virtual_pointer(struct wl_listener *listener, void *data) {
	struct wlr_virtual_pointer_v1_new_pointer_event *event = data;
	wlr_cursor_attach_input_device(vserver->cursor, &event->new_pointer->pointer.base);
	/* apps only get a wl_pointer once the seat says it has one */
	wlr_seat_set_capabilities(vserver->seat, vserver->seat->capabilities | WL_SEAT_CAPABILITY_POINTER);
}

void input_init(struct pano_server *server) {
	vserver = server;
	struct wlr_virtual_keyboard_manager_v1 *vkm = wlr_virtual_keyboard_manager_v1_create(server->wl_display);
	new_virtual_keyboard.notify = handle_new_virtual_keyboard;
	wl_signal_add(&vkm->events.new_virtual_keyboard, &new_virtual_keyboard);
	struct wlr_virtual_pointer_manager_v1 *vpm = wlr_virtual_pointer_manager_v1_create(server->wl_display);
	new_virtual_pointer.notify = handle_new_virtual_pointer;
	wl_signal_add(&vpm->events.new_virtual_pointer, &new_virtual_pointer);

	server->cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(server->cursor, server->output_layout);
	server->cursor_mgr = wlr_xcursor_manager_create(NULL, 24);
	server->cursor_mode = CURSOR_PASSTHROUGH;
	server->cursor_motion.notify = cursor_motion;
	wl_signal_add(&server->cursor->events.motion, &server->cursor_motion);
	server->cursor_motion_absolute.notify = cursor_motion_absolute;
	wl_signal_add(&server->cursor->events.motion_absolute, &server->cursor_motion_absolute);
	server->cursor_button.notify = cursor_button;
	wl_signal_add(&server->cursor->events.button, &server->cursor_button);
	server->cursor_axis.notify = cursor_axis;
	wl_signal_add(&server->cursor->events.axis, &server->cursor_axis);
	server->cursor_frame.notify = cursor_frame;
	server->touch_down.notify = touch_down;
	wl_signal_add(&server->cursor->events.touch_down, &server->touch_down);
	server->touch_up.notify = touch_up;
	wl_signal_add(&server->cursor->events.touch_up, &server->touch_up);
	server->touch_motion.notify = touch_motion;
	wl_signal_add(&server->cursor->events.touch_motion, &server->touch_motion);
	server->touch_cancel.notify = touch_cancel;
	wl_signal_add(&server->cursor->events.touch_cancel, &server->touch_cancel);
	server->touch_frame.notify = touch_frame;
	wl_signal_add(&server->cursor->events.touch_frame, &server->touch_frame);
	G.g = wlr_pointer_gestures_v1_create(server->wl_display);
#define GESTURE(n) server->n.notify = n; wl_signal_add(&server->cursor->events.n, &server->n);
	GESTURE(swipe_begin) GESTURE(swipe_update) GESTURE(swipe_end)
	GESTURE(pinch_begin) GESTURE(pinch_update) GESTURE(pinch_end)
	GESTURE(hold_begin) GESTURE(hold_end)
#undef GESTURE
	wl_signal_add(&server->cursor->events.frame, &server->cursor_frame);

	wl_list_init(&server->keyboards);
	server->new_input.notify = server_new_input;
	wl_signal_add(&server->backend->events.new_input, &server->new_input);
	server->seat = wlr_seat_create(server->wl_display, "seat0");
	wlr_seat_set_capabilities(server->seat, WL_SEAT_CAPABILITY_POINTER);   /* always a pointer, as on every new device; also headless (tests) */
	server->request_cursor.notify = seat_request_cursor;
	wl_signal_add(&server->seat->events.request_set_cursor, &server->request_cursor);
	server->pointer_focus_change.notify = seat_pointer_focus_change;
	wl_signal_add(&server->seat->pointer_state.events.focus_change, &server->pointer_focus_change);
	server->request_set_selection.notify = seat_request_set_selection;
	wl_signal_add(&server->seat->events.request_set_selection, &server->request_set_selection);
}
