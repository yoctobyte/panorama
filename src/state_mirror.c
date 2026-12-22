/* Panorama: the grid state API's native mirrors (IDEAS 89). The socket
 * ($PANORAMA_STATE, state.c) is the reference; each window's line is also
 * given to the app itself:
 *   - Wayland: panorama-tile-v1 (protocol/panorama-tile-v1.xml), a tile
 *     object per xdg_toplevel the app asks about;
 *   - X11: the _PANORAMA_TILE property (STRING) on its window.
 * Both only when the line changed. */
#include <stdlib.h>
#include <string.h>
#include <wayland-server-core.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <wlr/xwayland.h>
#include <xcb/xcb.h>
#include "panorama-tile-v1-protocol.h"
#include "panorama.h"
#include "state_mirror.h"

static struct pano_server *srv;
static xcb_atom_t tile_atom;

struct tile {
	struct wl_resource *resource;
	struct pano_window *win;     /* NULL: the window went */
	struct wl_list link;         /* pano_window.tiles */
};

static void tile_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct panorama_tile_v1_interface tile_impl = { .destroy = tile_destroy };

static void tile_resource_destroy(struct wl_resource *r) {
	struct tile *t = wl_resource_get_user_data(r);
	if (!t) return;
	if (t->win) wl_list_remove(&t->link);
	free(t);
}

static void get_tile(struct wl_client *client, struct wl_resource *mgr, uint32_t id, struct wl_resource *toplevel) {
	struct wl_resource *r = wl_resource_create(client, &panorama_tile_v1_interface, wl_resource_get_version(mgr), id);
	if (!r) { wl_client_post_no_memory(client); return; }
	struct tile *t = calloc(1, sizeof(*t));
	if (!t) { wl_resource_destroy(r); wl_client_post_no_memory(client); return; }
	t->resource = r;
	wl_resource_set_implementation(r, &tile_impl, t, tile_resource_destroy);
	struct wlr_xdg_toplevel *xt = wlr_xdg_toplevel_from_resource(toplevel);
	struct pano_window *w;
	wl_list_for_each(w, &srv->windows, link) {
		if (!w->xsurface && w->xdg_toplevel == xt) {
			t->win = w;
			if (!w->tiles.next) wl_list_init(&w->tiles);
			wl_list_insert(&w->tiles, &t->link);
			if (w->mirrored) panorama_tile_v1_send_state(r, w->mirrored);
			return;
		}
	}
	/* not a window (yet): an inert tile; it never says anything */
}

static void mgr_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct panorama_tile_manager_v1_interface mgr_impl = { .destroy = mgr_destroy, .get_tile = get_tile };

static void mgr_bind(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
	struct wl_resource *r = wl_resource_create(client, &panorama_tile_manager_v1_interface, version, id);
	if (!r) { wl_client_post_no_memory(client); return; }
	wl_resource_set_implementation(r, &mgr_impl, NULL, NULL);
}

void mirror_init(struct pano_server *server) {
	srv = server;
	wl_global_create(server->wl_display, &panorama_tile_manager_v1_interface, 1, NULL, mgr_bind);
}

static void x11_put(struct pano_window *w, const char *line) {
	if (!srv->xwayland) return;
	xcb_connection_t *c = wlr_xwayland_get_xwm_connection(srv->xwayland);
	if (!c) return;
	if (!tile_atom) {
		xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, strlen("_PANORAMA_TILE"), "_PANORAMA_TILE"), NULL);
		if (r) tile_atom = r->atom;
		free(r);
		if (!tile_atom) return;
	}
	xcb_change_property(c, XCB_PROP_MODE_REPLACE, w->xsurface->window_id, tile_atom, XCB_ATOM_STRING, 8,
		(uint32_t)strlen(line), line);
	xcb_flush(c);
}

void mirror_window(struct pano_window *w, const char *line) {
	if (w->mirrored && !strcmp(w->mirrored, line)) return;
	free(w->mirrored);
	w->mirrored = strdup(line);
	if (!w->mirrored) return;
	if (w->xsurface) {
		x11_put(w, line);
		return;
	}
	if (!w->tiles.next) return;
	struct tile *t;
	wl_list_for_each(t, &w->tiles, link) panorama_tile_v1_send_state(t->resource, line);
}

void mirror_window_gone(struct pano_window *w) {
	free(w->mirrored);
	w->mirrored = NULL;
	if (!w->tiles.next) return;
	struct tile *t, *tmp;
	wl_list_for_each_safe(t, tmp, &w->tiles, link) {
		wl_list_remove(&t->link);
		t->win = NULL;   /* inert: the resource stays until the app destroys it */
	}
}
