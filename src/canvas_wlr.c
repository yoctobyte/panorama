/* Panorama: the canvas on a wlroots render pass. See canvas.h. */
#include <wlr/render/wlr_texture.h>
#include "canvas_wlr.h"
#include "icon.h"
#include "text.h"
#include "ui.h"

static void w_rect(struct canvas *c, struct cbox b, uint32_t argb) {
	struct canvas_wlr *w = c->impl;
	ui_rect(w->pass, (struct wlr_box){ b.x, b.y, b.w, b.h }, w->ox, w->oy, argb);
}

static int w_text(struct canvas *c, const char *s, int px, uint32_t argb, int x, int y, int max_w) {
	struct canvas_wlr *w = c->impl;
	return ui_text(w->pass, s, px, argb, x, y, w->ox, w->oy, max_w, false);
}

static int w_text_width(struct canvas *c, const char *s, int px) {
	struct wlr_texture *t = text_get(s, px, 0xffffffff);
	return t ? (int)t->width : 0;
}

/* theme images come through the icons helper (decoding stays out of the
 * compositor): a PNG at its own size, an SVG at up to 1024 pixels. Not
 * there yet: false, the caller draws the style; the frame after has it. */
static struct wlr_texture *picture(const char *path) {
	return path && path[0] == '/' ? icon_get(path, 1024) : NULL;
}

static bool w_image_size(struct canvas *c, const char *path, int *pw, int *ph) {
	struct wlr_texture *t = picture(path);
	if (!t) return false;
	*pw = (int)t->width; *ph = (int)t->height;
	return true;
}

static void w_image_part(struct canvas *c, const char *path, struct cbox src, struct cbox dst, float alpha) {
	struct canvas_wlr *w = c->impl;
	struct wlr_texture *t = picture(path);
	if (!t) return;
	wlr_render_pass_add_texture(w->pass, &(struct wlr_render_texture_options){
		.texture = t, .src_box = { src.x, src.y, src.w, src.h },
		.dst_box = { dst.x - (int)w->ox, dst.y - (int)w->oy, dst.w, dst.h },
		.alpha = alpha < 1 ? &alpha : NULL, .filter_mode = WLR_SCALE_FILTER_BILINEAR });
}

static void w_image(struct canvas *c, const char *name, const char *label, struct cbox b, float alpha) {
	struct canvas_wlr *w = c->impl;
	if (name && name[0] == '/' && cv_picture(c, name, b, alpha)) return;
	ui_icon(w->pass, name && name[0] != '/' ? name : NULL, label ? label : "?", (struct wlr_box){ b.x, b.y, b.w, b.h },
		w->ox, w->oy, alpha);
}

static const struct canvas_ops ops = { w_rect, w_text, w_text_width, w_image, w_image_size, w_image_part };

struct canvas *canvas_wlr(struct canvas_wlr *w, struct wlr_render_pass *pass, double ox, double oy, double u) {
	w->pass = pass;
	w->ox = ox;
	w->oy = oy;
	w->c = (struct canvas){ &ops, w, u };
	return &w->c;
}
