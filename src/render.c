/* Panorama: composing the screen.
 *
 * Every app draws at full size; each of its surfaces is drawn here as a
 * texture, scaled into the window's tile on the GPU (IDEAS 10, 51). Only
 * windows on screen are told to draw their next frame: a hidden window
 * sleeps, and keeps its last frame (56, 57). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <wlr/render/swapchain.h>
#include <time.h>
#include <wlr/render/pass.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/util/log.h>
#include "frame.h"
#include "dock.h"
#include "startmenu.h"
#include "desktop_icons.h"
#include "calendar.h"
#include "panorama.h"
#include "lock.h"
#include "ime.h"
#include "mip.h"
#include "search.h"
#include "tasks.h"
#include "monitor.h"
#include "config.h"
#include "notify.h"
#include "bars.h"
#include "menu.h"
#include "text.h"
#include "ui.h"
#include "theme.h"
#include "canvas_wlr.h"
#include "gallery.h"

/* colours: the theme's (105) */
#define FOCUS ui_color(theme_color("focus.outline"))
#define GHOST ui_color(theme_color("drag.ghost"))
#define SWAP ui_color(theme_color("drag.swap"))

struct render_data {
	struct wlr_render_pass *pass;
	struct wlr_output *output;
	double x0, y0, s;                 /* root surface origin and scale, output coords */
	const pixman_region32_t *clip;
};

static void render_surface(struct wlr_surface *surface, int sx, int sy, void *data) {
	struct render_data *rd = data;
	struct wlr_texture *texture = wlr_surface_get_texture(surface);
	if (!texture) return;
	struct wlr_fbox src;
	wlr_surface_get_buffer_source_box(surface, &src);
	double x = rd->x0 + sx * rd->s, y = rd->y0 + sy * rd->s;
	struct wlr_box dst = {
		.x = (int)lround(x), .y = (int)lround(y),
		.width = (int)lround(x + surface->current.width * rd->s) - (int)lround(x),
		.height = (int)lround(y + surface->current.height * rd->s) - (int)lround(y),
	};
	if (dst.width <= 0 || dst.height <= 0) return;
	wlr_render_pass_add_texture(rd->pass, &(struct wlr_render_texture_options){
		.texture = texture,
		.src_box = src,
		.dst_box = dst,
		.clip = rd->clip,
		.transform = surface->current.transform,
		.filter_mode = WLR_SCALE_FILTER_BILINEAR,
	});
	wlr_surface_send_enter(surface, rd->output);
}

/* Where a window's root surface sits and how much it is scaled: the
 * window geometry fills its tile, keeping its shape. Shared with input.c
 * through window_transform(). */
void window_transform(struct pano_window *win, double *x0, double *y0, double *s) {
	struct wlr_box geo = win_geometry(win);
	if (geo.width <= 0 || geo.height <= 0) {
		*x0 = win->cur.x; *y0 = win->cur.y; *s = 1;
		return;
	}
	struct pano_rect r = frame_inner(win);   /* below its frame, if it has one */
	double sc = fmin(r.w / geo.width, r.h / geo.height);
	*s = sc;
	*x0 = r.x + (r.w - geo.width * sc) / 2 - geo.x * sc;
	*y0 = r.y + (r.h - geo.height * sc) / 2 - geo.y * sc;
}

static void enter_output(struct wlr_surface *surface, int sx, int sy, void *data) {
	wlr_surface_send_enter(surface, data);
}

static void render_window(struct wlr_render_pass *pass, struct wlr_output *output,
		struct pano_window *win, double ox, double oy) {
	double x0, y0, s;
	window_transform(win, &x0, &y0, &s);
	pixman_region32_t clip;
	pixman_region32_init_rect(&clip, (int)lround(win->cur.x - ox), (int)lround(win->cur.y - oy),
		(unsigned)lround(win->cur.w), (unsigned)lround(win->cur.h));
	struct render_data rd = { pass, output, x0 - ox, y0 - oy, s, &clip };
	/* the window and its subsurfaces, clipped to the tile: from a halving
	 * when it is small (54), else directly */
	double ls;
	struct wlr_texture *mip = mip_get(win, s, &ls);
	if (mip) {
		struct wlr_box geo = win_geometry(win);
		double gx = x0 - ox + geo.x * s, gy = y0 - oy + geo.y * s;
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = mip, .src_box = { 0, 0, geo.width * s / ls, geo.height * s / ls },
			.dst_box = { (int)lround(gx), (int)lround(gy),
				(int)lround(gx + geo.width * s) - (int)lround(gx), (int)lround(gy + geo.height * s) - (int)lround(gy) },
			.clip = &clip, .filter_mode = WLR_SCALE_FILTER_BILINEAR,
		});
		win_for_each_surface(win, enter_output, output);
	} else {
		win_for_each_surface(win, render_surface, &rd);
	}
	/* ...its popups (menus) may reach beyond it */
	rd.clip = NULL;
	win_for_each_popup_surface(win, render_surface, &rd);
	ime_for_each_popup_surface(win, render_surface, &rd);   /* an input method's candidates */
	pixman_region32_fini(&clip);
}

static void outline(struct wlr_render_pass *pass, struct pano_rect r, double ox, double oy,
		int t, struct wlr_render_color color) {
	int x = (int)lround(r.x - ox), y = (int)lround(r.y - oy);
	int w = (int)lround(r.w), h = (int)lround(r.h);
	struct wlr_box edges[4] = {
		{ x - t, y - t, w + 2 * t, t }, { x - t, y + h, w + 2 * t, t },
		{ x - t, y, t, h }, { x + w, y, t, h },
	};
	for (int i = 0; i < 4; i++) {
		wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){ .box = edges[i], .color = color });
	}
}

/* A sleeping snapshot tile: dimmed, with its age (56, 59). The age only
 * where it tells something: not in the overview (its strip says what the
 * window is), not when everything is drawn on the CPU (every small tile is
 * a snapshot then). */
static void snapshot_mark(struct wlr_render_pass *pass, struct pano_window *w, double ox, double oy, uint64_t ms, bool age) {
	struct wlr_box b = { (int)lround(w->cur.x - ox), (int)lround(w->cur.y - oy), (int)lround(w->cur.w), (int)lround(w->cur.h) };
	/* snapshot.dim/bg/fg; unthemed, the exact colours of before */
	bool themed = theme_has("snapshot.dim") || theme_has("snapshot.bg");
	struct wlr_render_color dim = { 0, 0, 0, 0.35f }, bg = { 0, 0, 0, 0.7f };
	if (themed) { dim = ui_color(theme_color("snapshot.dim")); bg = ui_color(theme_color("snapshot.bg")); }
	wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){ .box = b, .color = dim });
	if (!age) return;
	char label[48];
	snprintf(label, sizeof(label), "snapshot  %llus", (unsigned long long)((ms - w->frozen_since_ms) / 1000));
	int px = (int)fmax(12, w->cur.h / 14);
	struct wlr_texture *t = text_get(label, px, theme_color("snapshot.fg"));
	if (!t) return;
	struct wlr_box pill = { b.x + b.width - (int)t->width - px * 2, b.y + b.height - (int)t->height - px, (int)t->width + px, (int)t->height };
	wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){ .box = pill, .color = bg });
	wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
		.texture = t, .dst_box = { pill.x + px / 2, pill.y, (int)t->width, (int)t->height } });
}

static void send_frame_done(struct wlr_surface *surface, int sx, int sy, void *data) {
	wlr_surface_send_frame_done(surface, data);
}

/* Ease every window toward its target; true while something still moves. */
static bool animate(struct pano_server *server, double dt) {
	double a = 1.0 - exp(-dt * 16.0);
	bool moving = false;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped) continue;
		if (server->cursor_mode == CURSOR_DRAG && server->drag.win == w) continue;
		double *c[4] = { &w->cur.x, &w->cur.y, &w->cur.w, &w->cur.h };
		double t[4] = { w->target.x, w->target.y, w->target.w, w->target.h };
		for (int i = 0; i < 4; i++) {
			double d = t[i] - *c[i];
			if (fabs(d) < 0.5) {
				*c[i] = t[i];
			} else {
				*c[i] += d * a;
				moving = true;
			}
		}
	}
	return moving;
}

void output_frame(struct wl_listener *listener, void *data) {
	struct pano_output *output = wl_container_of(listener, output, frame);
	struct pano_server *server = output->server;
	struct wlr_output *wlr_output = output->wlr_output;
	/* this screen's layout; drawing code reads server->shell, so it is
	 * this screen's while drawing, and back after */
	struct pano_shell *current = server->shell, *sh = &output->shell;
	bool is_current = sh == current;
	server->shell = sh;

	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	uint64_t ns = (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
	double dt = output->last_frame_ns ? (ns - output->last_frame_ns) / 1e9 : 1.0 / 60;
	if (dt > 0.1) dt = 0.1;
	output->last_frame_ns = ns;
	bool moving = animate(server, dt);
	moving |= bars_animate(dt);
	server->animating = moving;

	struct wlr_box ob;
	wlr_output_layout_get_box(server->output_layout, wlr_output, &ob);
	double ox = ob.x, oy = ob.y;

	/* halvings for small tiles, before the screen's own pass (54) */
	const struct wlr_drm_format *fmt = wlr_output->swapchain ? &wlr_output->swapchain->format : NULL;
	if (!getenv("PANORAMA_NO_MIP") && !server->cpu_render) {
		struct pano_window *mw;
		wl_list_for_each(mw, &server->windows, link) {
			if (!mw->mapped || !mw->visible || mw->sh != sh) continue;
			double x0, y0, s;
			window_transform(mw, &x0, &y0, &s);
			mip_update(mw, s, fmt);
		}
	}

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	struct wlr_render_pass *pass = wlr_output_begin_render_pass(wlr_output, &state, NULL);
	if (!pass) {
		wlr_output_state_finish(&state);
		server->shell = current;
		return;
	}
	if (lock_render(server, pass, wlr_output, ox, oy)) goto done;   /* locked: only the locker */
	{   /* the desktop: the theme's colour, gradient (or image, later) (105) */
		struct canvas_wlr cw;
		struct canvas *c = canvas_wlr(&cw, pass, ox, oy, wlr_output->height / 1080.0);
		cv_rect(c, (struct cbox){ (int)ox, (int)oy, wlr_output->width, wlr_output->height }, 0xff000000);
		cv_paint(c, (struct cbox){ (int)ox, (int)oy, wlr_output->width, wlr_output->height }, "desktop.background");
	}
	desktop_icons_render(sh, pass, ox, oy);   /* behaviour.desktop_icons */
	if (gallery_on()) {   /* the widget gallery instead of the desktop (105, tools/theme-shot) */
		gallery_render(pass, wlr_output->width, wlr_output->height, ox, oy);
		goto done;
	}

	/* the status tile: a free cell (3, 24); its contents come later */
	status_render(server, pass, ox, oy);
	help_render(server, pass, ox, oy);
	monitor_render(server, pass, ox, oy);
	settings_render(server, pass, ox, oy);
	notify_render(server, pass, ox, oy);

	struct pano_window *order[256], *w, *dragged = NULL;
	int count = windows_in_order(server, order, 256);
	for (int i = 0; i < count; i++) {
		w = order[i];
		if (!w->visible || w == sh->fullscreen || w->sh != sh) continue;
		if (server->cursor_mode == CURSOR_DRAG && server->drag.win == w) {
			dragged = w;
			continue;
		}
		frame_render(pass, w, ox, oy);
		render_window(pass, wlr_output, w, ox, oy);
		if (w->frozen) snapshot_mark(pass, w, ox, oy, ns / 1000000, !server->cpu_render && !tasks_show(server));
		tasks_render(server, pass, w, ox, oy, wlr_output->height / 1080.0);
		if (w == sh->focus && !sh->fullscreen && !w->nnt) {   /* NNT: its own frame shows it */
			outline(pass, w->cur, ox, oy, (int)theme_size("focus.width"), FOCUS);
		} else if (w->attention) {
			/* asks to come forward: a slow amber pulse (35) */
			float a = 0.35f + 0.65f * (float)(0.5 + 0.5 * sin((ns / 1e6 - w->attention_ms) / 1000.0 * 2 * 3.14159265));
			outline(pass, w->cur, ox, oy, 5, (struct wlr_render_color){ 1.0f * a, 0.78f * a, 0.3f * a, a });
			server->animating = true;
		}
	}
	if (server->cursor_mode == CURSOR_DRAG && server->drag.has_ghost) {
		outline(pass, server->drag.ghost, ox, oy, 6, server->drag.swap ? SWAP : GHOST);
	}
	if (dragged) {
		frame_render(pass, dragged, ox, oy);
		render_window(pass, wlr_output, dragged, ox, oy);
	}
	if (sh->fullscreen && sh->fullscreen->mapped) {
		render_window(pass, wlr_output, sh->fullscreen, ox, oy);
	}
	dock_render(sh, pass, ox, oy);   /* a theme's taskbar, on every screen */

	/* the edge bars, over everything, even fullscreen (39); only on the
	 * current screen, as search */
	if (is_current) {
		bars_render(server, pass, ox, oy);
		startmenu_render(server, pass, ox, oy);
		calendar_render(server, pass, ox, oy);
		search_render(server, pass, ox, oy);
		menu_render(server, pass, ox, oy);
		notify_menu_render(server, pass, ox, oy);
		notice_render(server, pass, ox, oy);
	}
done:
	wlr_output_add_software_cursors_to_render_pass(wlr_output, pass, NULL);
	wlr_render_pass_submit(pass);
	bool committed = wlr_output_commit_state(wlr_output, &state);
	{
		/* slow frames hold up input (libinput: "lagging behind"): say so,
		 * at most once in 5 s */
		static uint64_t last_warn_ns;
		struct timespec t1;
		clock_gettime(CLOCK_MONOTONIC, &t1);
		uint64_t ns1 = (uint64_t)t1.tv_sec * 1000000000ull + (uint64_t)t1.tv_nsec;
		if (ns1 - ns > 20000000ull && ns1 - last_warn_ns > 5000000000ull) {
			last_warn_ns = ns1;
			wlr_log(WLR_INFO, "slow frame on %s: %.1f ms", wlr_output->name, (ns1 - ns) / 1e6);
		}
	}
	wlr_output_state_finish(&state);

	lock_frame_done(wlr_output, &now, committed);
	/* Who may draw its next frame (51-58): only what is on screen; slow
	 * ones a couple of times a second while small; snapshots not at all
	 * while small: their last big frame stays. */
	uint64_t ms = ns / 1000000, wake = 0;
	wl_list_for_each(w, &server->windows, link) {
		if (w->sh == sh) win_update_state(w);   /* after the freeze below: next frame */
		if (!w->mapped || !w->visible || w->sh != sh) continue;
		enum render_mode mode = window_render(w);
		bool big = window_big(w);
		bool frozen = mode == RENDER_SNAPSHOT && !big;
		/* freeze only a settled frame: drawn at the size it was told */
		struct wlr_box geo = win_geometry(w);
		if (frozen && !w->frozen && (geo.width != w->cfg_w || geo.height != w->cfg_h)) frozen = false;
		if (frozen != w->frozen) {
			w->frozen = frozen;
			w->frozen_since_ms = ms;
		}
		if (frozen) continue;
		if (mode == RENDER_SLOW && !big && ms - w->last_done_ms < 500) {
			uint64_t left = 500 - (ms - w->last_done_ms);
			if (!wake || left < wake) wake = left;
			continue;
		}
		w->last_done_ms = ms;
		win_for_each_surface(w, send_frame_done, &now);
		win_for_each_popup_surface(w, send_frame_done, &now);
	}
	ime_popups_frame_done(&now);
	if (wake) {
		wl_event_source_timer_update(server->slow_timer, (int)wake);
	}
	text_frame_end();
	server->shell = current;
	if (server->animating) {
		wlr_output_schedule_frame(wlr_output);
	}
}
