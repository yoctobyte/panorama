/* What Panorama asks of a window, whatever kind it is: a Wayland app
 * (xdg toplevel) or an X11 app (through Xwayland). The rest of Panorama
 * goes through these and does not know the difference. */
#include <wlr/xwayland.h>
#include "panorama.h"

struct pano_window *win_from_surface(struct pano_server *server, struct wlr_surface *surface) {
	if (!surface) return NULL;
	struct wlr_xdg_toplevel *tl = wlr_xdg_toplevel_try_from_wlr_surface(surface);
	struct wlr_xwayland_surface *xs = tl ? NULL : wlr_xwayland_surface_try_from_wlr_surface(surface);
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if ((tl && w->xdg_toplevel == tl) || (xs && w->xsurface == xs)) return w;
	}
	return NULL;
}

static struct pano_window *win_from_xsurface(struct pano_server *server, struct wlr_xwayland_surface *xs) {
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (w->xsurface == xs) return w;
	}
	return NULL;
}

/* a dialog's dialog belongs to the same main window */
static struct pano_window *main_of(struct pano_window *p) {
	while (p && p->dialog && p->owner) p = p->owner;
	return p && p->mapped ? p : NULL;
}

/* The main window a new window belongs to, if it is a dialog: the one it
 * names as its parent; for an X11 dialog that names none, the most recent
 * window of the same process. NULL: it is a window of its own. */
struct pano_window *win_parent(struct pano_window *w) {
	struct pano_window *p = NULL;
	if (w->xsurface) {
		for (struct wlr_xwayland_surface *xs = w->xsurface->parent; xs && !p; xs = xs->parent) {
			p = main_of(win_from_xsurface(w->server, xs));
		}
		if (!p && (w->xsurface->modal || wlr_xwayland_surface_has_window_type(w->xsurface,
				WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DIALOG))) {
			pid_t pid = win_pid(w);
			struct pano_window *o;
			wl_list_for_each(o, &w->server->windows, link) {
				if (o != w && o->mapped && pid > 1 && win_pid(o) == pid && (!p || o->last > p->last)) p = o;
			}
		}
	} else if (w->xdg_toplevel->parent) {
		p = main_of(win_from_surface(w->server, w->xdg_toplevel->parent->base->surface));
	}
	return p != w ? p : NULL;
}

/* where a dialog sits in its main window's coordinates: centred (an X11
 * dialog was told that place in X coordinates already) */
void win_dialog_offset(struct pano_window *d, int *dx, int *dy) {
	struct pano_window *o = d->owner;
	if (d->xsurface && o->xsurface) {
		*dx = d->xsurface->x - o->xsurface->x;
		*dy = d->xsurface->y - o->xsurface->y;
		return;
	}
	struct wlr_box og = win_geometry(o), dg = win_geometry(d);
	*dx = og.x + (og.width - dg.width) / 2 - dg.x;
	*dy = og.y + (og.height - dg.height) / 2 - dg.y;
}

struct pano_window *win_top_dialog(struct pano_window *w) {
	if (wl_list_empty(&w->dialogs)) return NULL;
	struct pano_window *d = wl_container_of(w->dialogs.prev, d, dialog_link);
	return d;
}

struct offset_iter { wlr_surface_iterator_func_t it; void *data; int dx, dy; };

static void offset_cb(struct wlr_surface *s, int sx, int sy, void *data) {
	struct offset_iter *o = data;
	o->it(s, sx + o->dx, sy + o->dy, o->data);
}

struct wlr_surface *win_surface(struct pano_window *w) {
	if (w->xsurface) return w->xsurface->surface;
	return w->xdg_toplevel->base->surface;
}

/* ready to be told a size */
bool win_ready(struct pano_window *w) {
	if (w->xsurface) return true;
	return w->xdg_toplevel->base->initialized;
}

/* the part that is the window itself (no shadows), in surface coordinates */
struct wlr_box win_geometry(struct pano_window *w) {
	struct wlr_box geo = {0};
	struct wlr_surface *s = win_surface(w);
	if (!w->xsurface) geo = w->xdg_toplevel->base->geometry;
	if ((geo.width <= 0 || geo.height <= 0) && s) {
		geo = (struct wlr_box){ 0, 0, s->current.width, s->current.height };
	}
	return geo;
}

const char *win_app_id(struct pano_window *w) {
	if (w->xsurface) return w->xsurface->class;
	return w->xdg_toplevel->app_id;
}

const char *win_title(struct pano_window *w) {
	if (w->xsurface) return w->xsurface->title;
	return w->xdg_toplevel->title;
}

/* An X11 window is told a place as well: its screen's corner. */
void win_configure(struct pano_window *w, int width, int height) {
	if (w->xsurface) {
		struct wlr_box sb = {0};
		if (w->sh) shell_box(w->sh, &sb);
		wlr_xwayland_surface_configure(w->xsurface, (int16_t)sb.x, (int16_t)sb.y,
			(uint16_t)width, (uint16_t)height);
		xwayland_recentre_dialogs(w);
	} else {
		wlr_xdg_toplevel_set_size(w->xdg_toplevel, width, height);
	}
}

void win_set_activated(struct pano_window *w, bool on) {
	if (w->xsurface) {
		wlr_xwayland_surface_activate(w->xsurface, on);
		if (on) wlr_xwayland_surface_restack(w->xsurface, NULL, XCB_STACK_MODE_ABOVE);
	} else {
		wlr_xdg_toplevel_set_activated(w->xdg_toplevel, on);
	}
}

/* IDEAS 89: tell an app only what is true. A tile that is a snapshot, or
 * not on screen at all, is "suspended" (xdg-shell 6): it may stop drawing,
 * which is what Panorama does with its frames anyway. For X11 the same
 * fact is _NET_WM_STATE_HIDDEN, and only for a window that is not on
 * screen (a snapshot tile is still seen). Never "minimized" otherwise. */
void win_update_state(struct pano_window *w) {
	if (!w->mapped || !win_ready(w)) return;
	bool hidden = !w->visible;
	bool suspended = hidden || w->frozen;
	if (w->xsurface) suspended = hidden;
	if (suspended == w->told_suspended) return;
	w->told_suspended = suspended;
	if (w->xsurface) wlr_xwayland_surface_set_minimized(w->xsurface, suspended);
	else wlr_xdg_toplevel_set_suspended(w->xdg_toplevel, suspended);
}

void win_set_fullscreen(struct pano_window *w, bool on) {
	if (w->xsurface) wlr_xwayland_surface_set_fullscreen(w->xsurface, on);
	else wlr_xdg_toplevel_set_fullscreen(w->xdg_toplevel, on);
}

void win_close(struct pano_window *w) {
	if (w->xsurface) wlr_xwayland_surface_close(w->xsurface);
	else wlr_xdg_toplevel_send_close(w->xdg_toplevel);
}

void win_for_each_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data) {
	struct wlr_surface *s = win_surface(w);
	if (s) wlr_surface_for_each_surface(s, it, data);
}

/* what floats over a window: its dialogs, then its menus */
void win_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data) {
	struct pano_window *d;
	wl_list_for_each(d, &w->dialogs, dialog_link) {
		struct offset_iter o = { it, data, 0, 0 };
		win_dialog_offset(d, &o.dx, &o.dy);
		win_for_each_surface(d, offset_cb, &o);
		if (!d->xsurface) wlr_xdg_surface_for_each_popup_surface(d->xdg_toplevel->base, offset_cb, &o);
	}
	if (w->xsurface) xwayland_for_each_popup_surface(w, it, data);
	else wlr_xdg_surface_for_each_popup_surface(w->xdg_toplevel->base, it, data);
}

/* the surface under (rx, ry) in window coordinates; popups (menus) first */
struct wlr_surface *win_surface_at(struct pano_window *w, double rx, double ry,
		double *sx, double *sy, bool *popup) {
	*popup = true;
	struct wlr_surface *s = w->xsurface ? xwayland_popup_surface_at(w, rx, ry, sx, sy)
		: wlr_xdg_surface_popup_surface_at(w->xdg_toplevel->base, rx, ry, sx, sy);
	if (s) return s;
	struct pano_window *d;
	wl_list_for_each_reverse(d, &w->dialogs, dialog_link) {
		int dx, dy;
		bool pp;
		win_dialog_offset(d, &dx, &dy);
		s = win_surface_at(d, rx - dx, ry - dy, sx, sy, &pp);
		if (s) return s;
	}
	*popup = false;
	s = win_surface(w);
	return s ? wlr_surface_surface_at(s, rx, ry, sx, sy) : NULL;
}

pid_t win_pid(struct pano_window *w) {
	if (w->xsurface) return w->xsurface->pid;
	pid_t pid = 0; uid_t uid; gid_t gid;
	wl_client_get_credentials(w->xdg_toplevel->base->client->client, &pid, &uid, &gid);
	return pid;
}

/* Pings: is the last one over (answered or timed out)? */
bool win_ping_idle(struct pano_window *w) {
	if (w->xsurface) return !w->xsurface->pinging;   /* never pinged: idle */
	return w->xdg_toplevel->base->client->ping_serial == 0;
}

void win_ping(struct pano_window *w) {
	if (w->xsurface) {
		if (xwayland_can_ping(w->xsurface)) wlr_xwayland_surface_ping(w->xsurface);
	}
	else wlr_xdg_surface_ping(w->xdg_toplevel->base);
}

struct wl_signal *win_ping_timeout_signal(struct pano_window *w) {
	if (w->xsurface) return &w->xsurface->events.ping_timeout;
	return &w->xdg_toplevel->base->events.ping_timeout;
}
