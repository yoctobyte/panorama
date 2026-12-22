/* Panorama: good downscaling for small tiles (IDEAS 54).
 *
 * A 4K app in a small tile, drawn with one bilinear step, shimmers: most
 * texels are skipped. Instead the window is halved into its own buffers,
 * each step an exact 2x2 average (bilinear sampling at 2:1), until one
 * more bilinear step is at most 2:1. Renderer-independent: it only uses
 * render passes. Redone only when the app has committed a new frame, so a
 * sleeping (snapshot) tile costs nothing. */
#include <drm_fourcc.h>
#include <math.h>
#include <wlr/render/allocator.h>
#include <wlr/render/pass.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/util/log.h>
#include "mip.h"

static int levels_for(double s) {
	int l = 0;
	while (s < 0.5 && l < MIP_LEVELS) { s *= 2; l++; }
	return l;
}

static void free_level(struct pano_window *win, int l) {
	if (win->mip_tex[l]) wlr_texture_destroy(win->mip_tex[l]);
	if (win->mip_buf[l]) wlr_buffer_drop(win->mip_buf[l]);
	win->mip_tex[l] = NULL;
	win->mip_buf[l] = NULL;
	win->mip_w[l] = win->mip_h[l] = 0;
}

void mip_free(struct pano_window *win) {
	for (int l = 0; l < MIP_LEVELS; l++) free_level(win, l);
	win->mip_have = 0;
}

size_t mip_bytes(struct pano_window *win) {
	size_t b = 0;
	for (int l = 0; l < MIP_LEVELS; l++) b += (size_t)win->mip_w[l] * win->mip_h[l] * 4;
	return b;
}

static bool ensure_level(struct pano_window *win, int l, int w, int h, const struct wlr_drm_format *fmt) {
	if (win->mip_buf[l] && win->mip_w[l] == w && win->mip_h[l] == h) return true;
	free_level(win, l);
	struct pano_server *server = win->server;
	/* the output's format, with alpha if it has none (rounded corners) */
	struct wlr_drm_format f = *fmt;
	if (f.format == DRM_FORMAT_XRGB8888) f.format = DRM_FORMAT_ARGB8888;
	struct wlr_buffer *buf = wlr_allocator_create_buffer(server->allocator, w, h, &f);
	if (!buf && f.format != fmt->format) buf = wlr_allocator_create_buffer(server->allocator, w, h, fmt);
	if (!buf) {
		/* out of GPU memory, most likely (71): draw it directly for now */
		static uint64_t logged;
		if (now_ms() - logged > 10000) {
			wlr_log(WLR_INFO, "mip: no %dx%d buffer (GPU memory full?); small tiles drawn directly for now", w, h);
			logged = now_ms();
		}
		return false;
	}
	struct wlr_texture *tex = wlr_texture_from_buffer(server->renderer, buf);
	if (!tex) {
		wlr_buffer_drop(buf);
		return false;
	}
	win->mip_buf[l] = buf;
	win->mip_tex[l] = tex;
	win->mip_w[l] = w;
	win->mip_h[l] = h;
	return true;
}

struct draw_data {
	struct wlr_render_pass *pass;
	double gx, gy;     /* geometry origin */
};

static void draw_surface(struct wlr_surface *surface, int sx, int sy, void *data) {
	struct draw_data *d = data;
	struct wlr_texture *texture = wlr_surface_get_texture(surface);
	if (!texture) return;
	struct wlr_fbox src;
	wlr_surface_get_buffer_source_box(surface, &src);
	double x = (sx - d->gx) * 0.5, y = (sy - d->gy) * 0.5;
	struct wlr_box dst = {
		(int)lround(x), (int)lround(y),
		(int)lround(x + surface->current.width * 0.5) - (int)lround(x),
		(int)lround(y + surface->current.height * 0.5) - (int)lround(y),
	};
	if (dst.width <= 0 || dst.height <= 0) return;
	wlr_render_pass_add_texture(d->pass, &(struct wlr_render_texture_options){
		.texture = texture, .src_box = src, .dst_box = dst,
		.transform = surface->current.transform,
		.filter_mode = WLR_SCALE_FILTER_BILINEAR,
	});
}

static struct wlr_render_pass *begin(struct pano_window *win, int l) {
	struct wlr_render_pass *pass = wlr_renderer_begin_buffer_pass(win->server->renderer, win->mip_buf[l], NULL);
	if (!pass) return NULL;
	wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){
		.box = { 0, 0, win->mip_w[l], win->mip_h[l] }, .color = { 0, 0, 0, 0 },
		.blend_mode = WLR_RENDER_BLEND_MODE_NONE });
	return pass;
}

void mip_update(struct pano_window *win, double s, const struct wlr_drm_format *fmt) {
	int need = levels_for(s);
	if (need == 0) {
		if (win->mip_have) mip_free(win);   /* big again: give the memory back */
		return;
	}
	if (!fmt || (!win->mip_dirty && win->mip_have >= need)) return;
	if (win->mip_fail_ms && now_ms() - win->mip_fail_ms < 5000) return;   /* retry later */
	win->mip_fail_ms = 0;
	struct wlr_box geo = win_geometry(win);
	if (geo.width <= 0 || geo.height <= 0) return;
	int w = geo.width, h = geo.height;
	win->mip_have = 0;
	for (int l = 0; l < need; l++) {
		int pw = w, ph = h;
		w = (w + 1) / 2;
		h = (h + 1) / 2;
		if (w < 2 || h < 2) break;
		if (!ensure_level(win, l, w, h, fmt)) {
			win->mip_fail_ms = now_ms();
			mip_free(win);   /* all or nothing: give back what it had */
			break;
		}
		struct wlr_render_pass *pass = begin(win, l);
		if (!pass) break;
		if (l == 0) {
			/* the window and its subsurfaces, halved */
			struct draw_data d = { pass, geo.x, geo.y };
			win_for_each_surface(win, draw_surface, &d);
		} else {
			wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
				.texture = win->mip_tex[l - 1], .src_box = { 0, 0, pw, ph },
				.dst_box = { 0, 0, w, h }, .filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
			});
		}
		if (!wlr_render_pass_submit(pass)) break;
		win->mip_have = l + 1;
	}
	win->mip_dirty = false;
}

struct wlr_texture *mip_get(struct pano_window *win, double s, double *level_scale) {
	int l = levels_for(s);
	if (l == 0 || win->mip_have < l) {
		if (win->mip_have == 0) return NULL;
		l = win->mip_have;   /* a smaller set than wished: still better */
	}
	*level_scale = s * (double)(1 << l);
	return win->mip_tex[l - 1];
}
