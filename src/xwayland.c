/* X11 apps through Xwayland. Each X11 window becomes a normal Panorama
 * window (window.c hides the difference). Its X11 menus and tooltips
 * (override redirect) are drawn with it, like a Wayland app's popups.
 *
 * Every X11 window is told it sits at its screen's corner, full size,
 * just as Wayland apps are told full size; a menu's place relative to its
 * window is then simply its X position minus the window's. */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wlr/xwayland.h>
#include <math.h>
#include <wlr/xcursor.h>
#include <wlr/util/log.h>
#include "dock.h"
#include "frame.h"
#include "panorama.h"
#include "tasks.h"

struct pano_xwin {
	struct pano_server *server;
	struct wlr_xwayland_surface *xs;
	struct pano_window *win;        /* a managed window, while mapped */
	bool popup;                     /* override redirect, mapped: in server->xpopups */
	int req_w, req_h;               /* the size it asked for (a dialog keeps it) */
	int req_x, req_y;               /* and the place (NNT keeps it) */
	struct wl_list link;            /* server->xpopups */
	struct wl_listener destroy, associate, dissociate, map, unmap, commit;
	struct wl_listener map_request, request_configure, request_move, request_maximize,
		request_fullscreen, request_minimize, request_activate, set_title, set_decorations, request_above;
};

static struct pano_server *srv;
static struct wl_listener ready, new_surface;
static xcb_atom_t net_wm_ping;

/* Only apps that list _NET_WM_PING get pinged: wlroots sends it to any
 * window, and some (xterm) take an unknown WM_PROTOCOLS message as close. */
bool xwayland_can_ping(struct wlr_xwayland_surface *xs) {
	for (size_t i = 0; net_wm_ping && i < xs->protocols_len; i++) {
		if (xs->protocols[i] == net_wm_ping) return true;
	}
	return false;
}

/* a popup belongs to the window it was opened for: its X parent, or the focus */
static struct pano_window *popup_owner(struct pano_xwin *x) {
	for (struct wlr_xwayland_surface *p = x->xs->parent; p; p = p->parent) {
		struct pano_xwin *px = p->data;
		if (px && px->win && px->win->mapped) return px->win;
		if (px && px->win && px->win->dialog) return px->win->owner;
	}
	struct pano_window *f = srv->shell->focus;
	if (f && f->xsurface && f->mapped) return f;
	struct pano_window *w, *best = NULL;
	wl_list_for_each(w, &srv->windows, link) {
		if (w->xsurface && w->mapped && (!best || w->last > best->last)) best = w;
	}
	return best;
}

struct offset_iter { wlr_surface_iterator_func_t it; void *data; int dx, dy; };

static void offset_cb(struct wlr_surface *s, int sx, int sy, void *data) {
	struct offset_iter *o = data;
	o->it(s, sx + o->dx, sy + o->dy, o->data);
}

void xwayland_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data) {
	struct pano_xwin *x;
	wl_list_for_each(x, &srv->xpopups, link) {
		if (!x->xs->surface || popup_owner(x) != w) continue;
		struct offset_iter o = { it, data, x->xs->x - w->xsurface->x, x->xs->y - w->xsurface->y };
		wlr_surface_for_each_surface(x->xs->surface, offset_cb, &o);
	}
}

struct wlr_surface *xwayland_popup_surface_at(struct pano_window *w, double rx, double ry,
		double *sx, double *sy) {
	struct pano_xwin *x;
	wl_list_for_each_reverse(x, &srv->xpopups, link) {
		if (!x->xs->surface || popup_owner(x) != w) continue;
		double dx = x->xs->x - w->xsurface->x, dy = x->xs->y - w->xsurface->y;
		struct wlr_surface *s = wlr_surface_surface_at(x->xs->surface, rx - dx, ry - dy, sx, sy);
		if (s) return s;
	}
	return NULL;
}

/* ---- NNT (feature-nnt-windows): Win32 windows keep the place and size
 * they ask for (X coordinates are layout coordinates), draw their own
 * frame, stack as asked with owned windows above their owner, and get the
 * focus when they ask. ---- */
/* "nnt" or "not" (NNT was renamed NOT), class or instance, any case. */
static bool nnt_name(const char *n) {
	return n && (!strcasecmp(n, "nnt") || !strcasecmp(n, "not"));
}

bool xwayland_is_nnt(struct wlr_xwayland_surface *xs) {
	return xs && (nnt_name(xs->class) || nnt_name(xs->instance));
}

static uint64_t nnt_clock;

static void raise_tree(struct pano_window *w) {
	w->nz = ++nnt_clock;
	wlr_xwayland_surface_restack(w->xsurface, NULL, XCB_STACK_MODE_ABOVE);
	struct pano_window *c;   /* owned windows stay above their owner */
	wl_list_for_each(c, &srv->windows, link) {
		if (c != w && c->nnt && c->xsurface && c->xsurface->parent == w->xsurface) raise_tree(c);
	}
}

/* topmost windows (_NET_WM_STATE_ABOVE, Win32's HWND_TOPMOST) stay above
 * the others: for drawing that is the sort (windows_in_order); for X, they
 * are put back on top, in their order, after any restack */
static void topmost_up(void) {
	struct pano_window *order[256];
	int n = windows_in_order(srv, order, 256);
	for (int i = 0; i < n; i++) {
		if (order[i]->nnt && order[i]->xsurface && order[i]->xsurface->above)
			wlr_xwayland_surface_restack(order[i]->xsurface, NULL, XCB_STACK_MODE_ABOVE);
	}
}

void nnt_raise(struct pano_window *w) {
	if (!w || !w->nnt || !w->xsurface) return;
	while (w->xsurface->parent) {   /* raising an owned window raises its owner first */
		struct pano_xwin *p = w->xsurface->parent->data;
		if (!p || !p->win || !p->win->nnt) break;
		w = p->win;
	}
	raise_tree(w);
	topmost_up();
	server_schedule_frame(srv);
}

/* minimized (by NNT, or from Panorama's taskbar or window menu): hidden,
 * and X (so NNT) knows; restored: shown and raised */
void nnt_set_minimized(struct pano_window *w, bool on) {
	if (!w || !w->nnt || !w->xsurface) return;
	w->minimized = on;
	wlr_xwayland_surface_set_minimized(w->xsurface, on);
	if (!on) nnt_raise(w);
	shell_arrange(srv);
}

/* a stacking request (XRaiseWindow, XLowerWindow, XRestackWindows; our
 * wlroots patch passes them on): above or below a sibling, or top/bottom */
static void nnt_restack(struct pano_window *w, struct wlr_xwayland_surface *sib_xs, int mode) {
	struct pano_xwin *sx = sib_xs ? sib_xs->data : NULL;
	struct pano_window *sib = sx && sx->win && sx->win->nnt ? sx->win : NULL;
	if (mode == XCB_STACK_MODE_ABOVE && !sib) { nnt_raise(w); return; }
	struct pano_window *o;
	if (mode == XCB_STACK_MODE_BELOW && !sib) {   /* to the bottom */
		wl_list_for_each(o, &srv->windows, link) if (o->nnt && o != w) o->nz++;
		w->nz = 1;
		nnt_clock++;
		wlr_xwayland_surface_restack(w->xsurface, NULL, XCB_STACK_MODE_BELOW);
	} else if (sib && (mode == XCB_STACK_MODE_ABOVE || mode == XCB_STACK_MODE_BELOW)) {
		uint64_t at = mode == XCB_STACK_MODE_ABOVE ? sib->nz + 1 : sib->nz;   /* w's new place */
		wl_list_for_each(o, &srv->windows, link) if (o->nnt && o != w && o->nz >= at) o->nz++;
		w->nz = at;
		nnt_clock++;
		wlr_xwayland_surface_restack(w->xsurface, sib->xsurface, (enum xcb_stack_mode_t)mode);
	} else {
		return;   /* TopIf, BottomIf, Opposite: not done */
	}
	topmost_up();
	server_schedule_frame(srv);
}

/* its WM_CLASS may come after the map request: asked again at the map */
static bool nnt_adopt(struct pano_xwin *x) {
	struct pano_window *win = x->win;
	if (!win || win->nnt || !xwayland_is_nnt(x->xs)) return win && win->nnt;
	win->nnt = true;
	win->frame = false;
	win->frame_decided = true;   /* its own frame, always */
	win->cfg_w = x->req_w > 0 ? x->req_w : x->xs->width;
	win->cfg_h = x->req_h > 0 ? x->req_h : x->xs->height;
	wlr_xwayland_surface_configure(x->xs, (int16_t)x->req_x, (int16_t)x->req_y, (uint16_t)win->cfg_w, (uint16_t)win->cfg_h);
	win->nz = ++nnt_clock;
	return true;
}

/* ---- managed windows ---- */

/* a dialog keeps its size and is told a place centred on its main window */
static bool place_dialog(struct pano_window *win) {
	struct pano_xwin *x = win->xsurface->data;
	int w = x && x->req_w > 0 ? x->req_w : win->xsurface->width;
	int h = x && x->req_h > 0 ? x->req_h : win->xsurface->height;
	struct pano_window *p = win->dialog ? win->owner : win_parent(win);
	if (!p || !p->xsurface) return p != NULL;
	struct wlr_xwayland_surface *ps = p->xsurface;
	wlr_xwayland_surface_configure(win->xsurface, (int16_t)(ps->x + (ps->width - w) / 2),
		(int16_t)(ps->y + (ps->height - h) / 2), (uint16_t)w, (uint16_t)h);
	return true;
}

void xwayland_recentre_dialogs(struct pano_window *main) {
	struct pano_window *d;
	wl_list_for_each(d, &main->dialogs, dialog_link) {
		if (d->xsurface) place_dialog(d);
	}
}

static void make_window(struct pano_xwin *x) {
	if (x->win || x->xs->override_redirect) return;
	struct pano_window *win = calloc(1, sizeof(*win));
	win->server = srv;
	win->xsurface = x->xs;
	win->sh = srv->shell;   /* it opens on the current screen */
	wl_list_init(&win->dialogs);
	wl_list_insert(srv->windows.prev, &win->link);
	tasks_window_new(win);
	x->win = win;
	if (nnt_adopt(x)) return;
	if (place_dialog(win)) return;
	decoration_apply(win);   /* no window manager draws X11 titles: maybe Panorama's frame (105) */
	shell_canvas(win->sh, &win->cfg_w, &win->cfg_h);
	struct wlr_box sb;
	int dw, dh;
	if (shell_box(win->sh, &sb) && sb.width > 0 && sb.height > 0) {
		frame_room(win, sb.height, &dw, &dh);
		win->cfg_w -= (int)lround((double)dw * win->cfg_w / sb.width);
		win->cfg_h -= (int)lround((double)dh * win->cfg_h / sb.height);
	}
	win_configure(win, win->cfg_w, win->cfg_h);   /* the canvas, always (51, 90) */
}

static void drop_window(struct pano_xwin *x) {
	if (!x->win) return;
	if (x->win->mapped) window_unmapped(x->win);
	window_free(x->win);
	x->win = NULL;
}

static void on_map_request(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, map_request);
	make_window(x);
}

static void on_map(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, map);
	if (x->xs->override_redirect) {
		if (!x->popup) wl_list_insert(srv->xpopups.prev, &x->link);
		x->popup = true;
		server_schedule_frame(srv);
		return;
	}
	make_window(x);
	nnt_adopt(x);
	window_mapped(x->win);
}

static void on_unmap(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, unmap);
	if (x->popup) {
		wl_list_remove(&x->link);
		x->popup = false;
		server_schedule_frame(srv);
	}
	/* an X11 window that is withdrawn is gone; mapped again, it is new */
	drop_window(x);
}

static void on_commit(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, commit);
	if (x->win) x->win->mip_dirty = true;
}

static void on_associate(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, associate);
	struct wlr_surface *s = x->xs->surface;
	x->map.notify = on_map;
	wl_signal_add(&s->events.map, &x->map);
	x->unmap.notify = on_unmap;
	wl_signal_add(&s->events.unmap, &x->unmap);
	x->commit.notify = on_commit;
	wl_signal_add(&s->events.commit, &x->commit);
}

static void on_dissociate(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, dissociate);
	if (x->popup || (x->win && x->win->mapped)) on_unmap(&x->unmap, NULL);
	wl_list_remove(&x->map.link);
	wl_list_remove(&x->unmap.link);
	wl_list_remove(&x->commit.link);
}

/* The app asks for a place and size: before it shows, granted; after,
 * it gets what Panorama decided. */
static void on_request_configure(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_configure);
	struct wlr_xwayland_surface_configure_event *e = data;
	x->req_w = e->width;
	x->req_h = e->height;
	if (e->mask & XCB_CONFIG_WINDOW_X) x->req_x = e->x;
	if (e->mask & XCB_CONFIG_WINDOW_Y) x->req_y = e->y;
	if (x->win && x->win->nnt) {
		struct wlr_xwayland_surface *xs = x->xs;
		int16_t nx = e->mask & XCB_CONFIG_WINDOW_X ? e->x : xs->x, ny = e->mask & XCB_CONFIG_WINDOW_Y ? e->y : xs->y;
		uint16_t nw = e->mask & XCB_CONFIG_WINDOW_WIDTH ? e->width : xs->width;
		uint16_t nh = e->mask & XCB_CONFIG_WINDOW_HEIGHT ? e->height : xs->height;
		wlr_xwayland_surface_configure(xs, nx, ny, nw, nh);
		x->win->cfg_w = nw;
		x->win->cfg_h = nh;
		if (e->mask & XCB_CONFIG_WINDOW_STACK_MODE) nnt_restack(x->win, e->sibling, e->stack_mode);
		if (x->win->mapped) shell_arrange(srv);
		return;
	}
	if (x->win && place_dialog(x->win)) return;
	if (x->win) win_configure(x->win, x->win->cfg_w, x->win->cfg_h);
	else wlr_xwayland_surface_configure(x->xs, e->x, e->y, e->width, e->height);
}

static void on_request_move(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_move);
	if (x->win && x->win->nnt) return;   /* NNT moves its windows itself */
	if (x->win && x->win->mapped) drag_begin(srv, x->win);
}

static void on_request_maximize(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_maximize);
	if (x->win && x->win->nnt) return;   /* NNT sizes a maximized window itself */
	if (x->win && x->win->mapped) shell_maximize(x->win);
}

static void on_request_fullscreen(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_fullscreen);
	bool want = x->xs->fullscreen;
	struct pano_window *w = x->win;
	if (w && w->mapped && want != (w->sh && w->sh->fullscreen == w)) shell_toggle_fullscreen(w);
	wlr_xwayland_surface_set_fullscreen(x->xs, want);
}

static void on_request_minimize(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_minimize);
	struct wlr_xwayland_minimize_event *e = data;
	if (x->win && x->win->nnt) {   /* hidden; shown again when it asks */
		nnt_set_minimized(x->win, e->minimize);
		return;
	}
	if (e->minimize && x->win && x->win->mapped) shell_minimize(x->win);
}

static void on_request_activate(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_activate);
	struct pano_window *w = x->win;
	if (w && w->nnt && w->mapped) {   /* Win32 decides its own foreground */
		if (w->minimized) nnt_set_minimized(w, false);
		shell_focus(w);
		nnt_raise(w);
		return;
	}
	if (w && w->dialog) w = w->owner;
	if (!w || !w->mapped || w->sh->focus == w) return;
	if (now_ms() - w->mapped_ms < 3000) {
		shell_focus(w);
	} else {
		w->attention = true;   /* it pulses (35) */
		w->attention_ms = now_ms();
		srv->animating = true;
	}
	server_schedule_frame(srv);
}

/* _NET_WM_STATE_ABOVE set or cleared (wlroots has already changed xs->above) */
static void on_request_above(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, request_above);
	if (!x->win || !x->win->nnt) return;
	topmost_up();
	state_changed(srv);
	server_schedule_frame(srv);
}

static void on_set_title(struct wl_listener *l, void *data) {
	server_schedule_frame(srv);
}

/* its Motif hints changed (a frame, or none) */
static void on_set_decorations(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, set_decorations);
	if (x->win) decoration_apply(x->win);
}

static void on_destroy(struct wl_listener *l, void *data) {
	struct pano_xwin *x = wl_container_of(l, x, destroy);
	if (x->xs->surface) on_dissociate(&x->dissociate, NULL);
	drop_window(x);
	if (x->popup) wl_list_remove(&x->link);
	wl_list_remove(&x->destroy.link);
	wl_list_remove(&x->associate.link);
	wl_list_remove(&x->dissociate.link);
	wl_list_remove(&x->map_request.link);
	wl_list_remove(&x->request_configure.link);
	wl_list_remove(&x->request_move.link);
	wl_list_remove(&x->request_maximize.link);
	wl_list_remove(&x->request_fullscreen.link);
	wl_list_remove(&x->request_minimize.link);
	wl_list_remove(&x->request_activate.link);
	wl_list_remove(&x->set_title.link);
	wl_list_remove(&x->set_decorations.link);
	wl_list_remove(&x->request_above.link);
	x->xs->data = NULL;
	free(x);
}

#define LISTEN(sig, field, fn) do { x->field.notify = fn; wl_signal_add(&(sig), &x->field); } while (0)

static void on_new_surface(struct wl_listener *l, void *data) {
	struct wlr_xwayland_surface *xs = data;
	struct pano_xwin *x = calloc(1, sizeof(*x));
	x->server = srv;
	x->xs = xs;
	x->req_w = xs->width;
	x->req_h = xs->height;
	x->req_x = xs->x;
	x->req_y = xs->y;
	xs->data = x;
	LISTEN(xs->events.destroy, destroy, on_destroy);
	LISTEN(xs->events.associate, associate, on_associate);
	LISTEN(xs->events.dissociate, dissociate, on_dissociate);
	LISTEN(xs->events.map_request, map_request, on_map_request);
	LISTEN(xs->events.request_configure, request_configure, on_request_configure);
	LISTEN(xs->events.request_move, request_move, on_request_move);
	LISTEN(xs->events.request_maximize, request_maximize, on_request_maximize);
	LISTEN(xs->events.request_fullscreen, request_fullscreen, on_request_fullscreen);
	LISTEN(xs->events.request_minimize, request_minimize, on_request_minimize);
	LISTEN(xs->events.request_activate, request_activate, on_request_activate);
	LISTEN(xs->events.set_title, set_title, on_set_title);
	LISTEN(xs->events.set_decorations, set_decorations, on_set_decorations);
	LISTEN(xs->events.request_above, request_above, on_request_above);
	if (xs->surface) on_associate(&x->associate, NULL);
}

/* _NET_WORKAREA (Win32's SPI_GETWORKAREA, maximize): the primary
 * screen less the docks, kept up to date (decide-nnt-place: Panorama tells
 * NNT what it needs to know) */
void xwayland_workarea(struct pano_server *server) {
	static struct wlr_box last;
	if (!server->xwayland || !wlr_xwayland_get_xwm_connection(server->xwayland)) {
		last = (struct wlr_box){0};
		return;
	}
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		struct wlr_box sb, wb;
		if (!shell_box(&o->shell, &sb)) continue;
		wb = sb;
		dock_work_box(&o->shell, sb, &wb);
		if (wb.x == last.x && wb.y == last.y && wb.width == last.width && wb.height == last.height) return;
		last = wb;
		wlr_xwayland_set_workareas(server->xwayland, &wb, 1);
		xcb_flush(wlr_xwayland_get_xwm_connection(server->xwayland));
		return;
	}
}

/* X11 apps' default pointer: the compositor's (a theme may change it) */
void xwayland_cursor_refresh(struct pano_server *server) {
	if (!server->xwayland || !server->cursor_mgr || wlr_xcursor_manager_load(server->cursor_mgr, 1) == false) return;
	struct wlr_xcursor *xc = wlr_xcursor_manager_get_xcursor(server->cursor_mgr, "default", 1);
	if (xc && xc->image_count) {
		struct wlr_xcursor_image *img = xc->images[0];
		wlr_xwayland_set_cursor(server->xwayland, wlr_xcursor_image_get_buffer(img),
			(int32_t)img->hotspot_x, (int32_t)img->hotspot_y);
	}
}

static void on_ready(struct wl_listener *l, void *data) {
	wlr_xwayland_set_seat(srv->xwayland, srv->seat);
	xcb_connection_t *c = wlr_xwayland_get_xwm_connection(srv->xwayland);
	xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c,
		xcb_intern_atom(c, 0, strlen("_NET_WM_PING"), "_NET_WM_PING"), NULL);
	if (r) net_wm_ping = r->atom;
	free(r);
	xwayland_cursor_refresh(srv);
	xwayland_workarea(srv);
	wlr_log(WLR_INFO, "Xwayland ready on DISPLAY=%s", srv->xwayland->display_name);
}

/* Lazy: the X server starts when the first X11 app connects. */
void xwayland_init(struct pano_server *server) {
	srv = server;
	wl_list_init(&server->xpopups);
	server->xwayland = wlr_xwayland_create(server->wl_display, server->compositor, true);
	if (!server->xwayland) {
		wlr_log(WLR_ERROR, "no Xwayland: X11 apps will not start");
		unsetenv("DISPLAY");   /* they must not reach a host X server either */
		return;
	}
	ready.notify = on_ready;
	wl_signal_add(&server->xwayland->events.ready, &ready);
	new_surface.notify = on_new_surface;
	wl_signal_add(&server->xwayland->events.new_surface, &new_surface);
	setenv("DISPLAY", server->xwayland->display_name, true);
}
