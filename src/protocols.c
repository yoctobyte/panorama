/* Panorama: the smaller protocols apps ask for.
 *  - xdg-activation: an app asks to be brought forward. Just started (a
 *    launch): it gets the focus. Otherwise it may not steal it: its tile
 *    pulses until looked at (IDEAS 35).
 *  - xdg-decoration: apps draw their own title bar (client side); their
 *    minimize/maximize buttons map to the shell (65, 66).
 *  - xdg-toplevel-icon (72): the icon an app sets for its window, used by
 *    the bars before the desktop-file lookup. Pixels come as shm buffers
 *    (no decoding here); a name goes through the icons helper as usual.
 *  - cursor-shape, fractional-scale (scale 1 for now), presentation-time. */
#include <wlr/xwayland/xwayland.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_toplevel_icon_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/render/wlr_texture.h>
#include "icon.h"
#include <wlr/util/log.h>
#include "theme.h"
#include "panorama.h"

static struct pano_server *srv;
static struct wl_listener activate, new_decoration, set_shape, set_icon;

uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static struct pano_window *window_of(struct wlr_surface *surface) {
	return win_from_surface(srv, surface);
}

static void handle_activate(struct wl_listener *listener, void *data) {
	struct wlr_xdg_activation_v1_request_activate_event *e = data;
	struct pano_window *w = window_of(e->surface);
	if (!w || !w->mapped || srv->shell->focus == w) return;
	if (now_ms() - w->mapped_ms < 3000) {
		if (w->k == 0) w->k = 1;
		shell_focus(w);
		shell_arrange(srv);
	} else {
		w->attention = true;
		w->attention_ms = now_ms();
		wlr_log(WLR_INFO, "attention: %s", win_app_id(w) ? win_app_id(w) : "?");
		srv->animating = true;
		server_schedule_frame(srv);
	}
}

/* Frames (IDEAS 105, decision 3: "be intelligent about this"). With
 * frame.mode = auto Panorama frames the apps that let it and leaves the
 * ones that draw their own:
 *   - frame.never / frame.always (app ids) first;
 *   - X11: no window manager draws them a title, so they get a frame,
 *     unless their Motif hints ask for none (games, splash screens,
 *     browsers that draw their own);
 *   - Wayland apps that do not speak xdg-decoration (GTK 3/4, libadwaita)
 *     draw header bars with their own buttons: asking cannot work, no frame;
 *   - those that ask for server side (Qt, foot, kitty) or have no
 *     preference get one; those that ask for client side keep theirs,
 *     unless frame.mode = panorama (then Panorama asks them to stop).
 * Full screen, maximized and small tiles never show a frame (the drawing
 * decides that per frame, not here). */
#define FRAMES_DRAWN true    /* frame.c (105, step 6) */

static bool in_list(const char *key, const char *id) {
	char item[128];
	for (int i = 0, n = theme_list_count(key); i < n; i++)
		if (id && !strcmp(theme_list_item(key, i, item, sizeof(item)), id)) return true;
	return false;
}

bool frame_wanted(struct pano_window *w) {
	if (w->nnt) return false;   /* NNT draws the classic frame itself */
	const char *mode = theme_str("frame.mode");
	if (!strcmp(mode, "app")) return false;
	const char *id = win_app_id(w);
	if (in_list("frame.never", id)) return false;
	if (in_list("frame.always", id)) return true;
	if (w->xsurface)
		return !(w->xsurface->decorations & (WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE | WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER));
	if (!w->decoration) return false;
	switch (w->decoration->requested_mode) {
	case WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE:
	case WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_NONE: return true;
	default: return !strcmp(mode, "panorama");
	}
}

/* The mode; it can only be sent once the toplevel is initialized (else
 * window_commit sends it on the initial commit). */
void decoration_apply(struct pano_window *w) {
	bool f = frame_wanted(w);
	if (!w->frame_decided || f != w->frame)
		wlr_log(WLR_DEBUG, "frame %s: %s%s", win_app_id(w) ? win_app_id(w) : "?", f ? "Panorama's" : "its own",
			f && !FRAMES_DRAWN ? " (not drawn yet: its own)" : "");
	bool changed = w->frame_decided && f != w->frame;
	w->frame = f;
	w->frame_decided = true;
	if (changed && w->mapped) shell_arrange(w->server);   /* its size, with or without the frame */
	if (w->decoration && !w->xsurface && w->xdg_toplevel->base->initialized) {
		wlr_xdg_toplevel_decoration_v1_set_mode(w->decoration, f && FRAMES_DRAWN ?
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE : WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
	}
}

struct deco {
	struct wlr_xdg_toplevel_decoration_v1 *d;
	struct wl_listener request_mode, destroy;
};

static void deco_request_mode(struct wl_listener *listener, void *data) {
	struct deco *d = wl_container_of(listener, d, request_mode);
	struct pano_window *w = window_of(d->d->toplevel->base->surface);
	if (w) decoration_apply(w);
}

static void deco_destroy(struct wl_listener *listener, void *data) {
	struct deco *d = wl_container_of(listener, d, destroy);
	struct pano_window *w = window_of(d->d->toplevel->base->surface);
	if (w) w->decoration = NULL;
	wl_list_remove(&d->request_mode.link);
	wl_list_remove(&d->destroy.link);
	free(d);
}

static void handle_new_decoration(struct wl_listener *listener, void *data) {
	struct wlr_xdg_toplevel_decoration_v1 *dec = data;
	struct deco *d = calloc(1, sizeof(*d));
	d->d = dec;
	d->request_mode.notify = deco_request_mode;
	wl_signal_add(&dec->events.request_mode, &d->request_mode);
	d->destroy.notify = deco_destroy;
	wl_signal_add(&dec->events.destroy, &d->destroy);
	struct pano_window *w = window_of(dec->toplevel->base->surface);
	if (w) {
		w->decoration = dec;
		decoration_apply(w);
	}
}

static void handle_set_shape(struct wl_listener *listener, void *data) {
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *e = data;
	if (srv->cursor_mode != CURSOR_PASSTHROUGH) return;
	if (e->seat_client != srv->seat->pointer_state.focused_client) return;
	wlr_cursor_set_xcursor(srv->cursor, srv->cursor_mgr, wlr_cursor_shape_v1_name(e->shape));
}

/* ---- toplevel icons (72) ---- */

void win_icon_drop_texture(struct pano_window *w) {
	if (w->icon_tex) wlr_texture_destroy(w->icon_tex);
	w->icon_tex = NULL;
	w->icon_tex_buf = NULL;
}

void win_icon_free(struct pano_window *w) {
	win_icon_drop_texture(w);
	if (w->icon) wlr_xdg_toplevel_icon_v1_unref(w->icon);
	w->icon = NULL;
}

static void handle_set_icon(struct wl_listener *listener, void *data) {
	struct wlr_xdg_toplevel_icon_manager_v1_set_icon_event *e = data;
	struct pano_window *w = e->toplevel && e->toplevel->base ? e->toplevel->base->data : NULL;
	if (!w) return;
	win_icon_free(w);
	if (e->icon) w->icon = wlr_xdg_toplevel_icon_v1_ref(e->icon);
	wlr_log(WLR_DEBUG, "toplevel icon: %s, name %s", win_app_id(w), w->icon && w->icon->name ? w->icon->name : "-");
	server_schedule_frame(srv);
}

/* The app's own icon at about px pixels, or NULL (then the caller looks the
 * app up as before). Pixels first: they are exactly what the app wants. */
struct wlr_texture *win_icon(struct pano_window *w, int px) {
	if (!w || !w->icon || !srv->renderer) return NULL;
	struct wlr_buffer *best = NULL;
	int bw = 0;
	struct wlr_xdg_toplevel_icon_v1_buffer *b;
	wl_list_for_each(b, &w->icon->buffers, link) {
		int width = b->buffer->width;
		/* the smallest one at least px wide, else the largest */
		if (!best || (bw < px && width > bw) || (width >= px && width < bw)) { best = b->buffer; bw = width; }
	}
	if (best) {
		if (w->icon_tex_buf != best) {
			win_icon_drop_texture(w);
			w->icon_tex = wlr_texture_from_buffer(srv->renderer, best);
			w->icon_tex_buf = best;
		}
		if (w->icon_tex) return w->icon_tex;
	}
	return w->icon->name && *w->icon->name ? icon_get(w->icon->name, px) : NULL;
}

void protocols_init(struct pano_server *server) {
	srv = server;
	struct wl_display *d = server->wl_display;
	struct wlr_xdg_activation_v1 *act = wlr_xdg_activation_v1_create(d);
	activate.notify = handle_activate;
	wl_signal_add(&act->events.request_activate, &activate);
	struct wlr_xdg_decoration_manager_v1 *deco = wlr_xdg_decoration_manager_v1_create(d);
	new_decoration.notify = handle_new_decoration;
	wl_signal_add(&deco->events.new_toplevel_decoration, &new_decoration);
	struct wlr_cursor_shape_manager_v1 *shape = wlr_cursor_shape_manager_v1_create(d, 1);
	set_shape.notify = handle_set_shape;
	wl_signal_add(&shape->events.request_set_shape, &set_shape);
	wlr_fractional_scale_manager_v1_create(d, 1);
	wlr_presentation_create(d, server->backend, 2);
	struct wlr_xdg_toplevel_icon_manager_v1 *icons = wlr_xdg_toplevel_icon_manager_v1_create(d, 1);
	wlr_xdg_toplevel_icon_manager_v1_set_sizes(icons, (int[]){ 48, 96, 192 }, 3);
	set_icon.notify = handle_set_icon;
	wl_signal_add(&icons->events.set_icon, &set_icon);
}
