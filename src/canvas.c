/* Panorama: the canvas, backend-free parts. See canvas.h. */
#include <math.h>
#include "canvas.h"
#include "theme.h"

void cv_rect(struct canvas *c, struct cbox b, uint32_t argb) {
	if (b.w <= 0 || b.h <= 0 || !(argb >> 24)) return;
	c->ops->rect(c, b, argb);
}

int cv_text(struct canvas *c, const char *s, int px, uint32_t argb, int x, int y, int max_w, enum calign a) {
	if (!s || !*s) return 0;
	if (a != ALIGN_LEFT) {
		int w = c->ops->text_width(c, s, px);
		if (max_w > 0 && w > max_w) w = max_w;
		x -= a == ALIGN_CENTRE ? w / 2 : w;
	}
	return c->ops->text(c, s, px, argb, x, y, max_w);
}

int cv_text_width(struct canvas *c, const char *s, int px) { return c->ops->text_width(c, s, px); }

void cv_image(struct canvas *c, const char *name, const char *label, struct cbox b, float alpha) {
	c->ops->image(c, name, label, b, alpha);
}

int cv_px(struct canvas *c, double size) { return (int)lround(size * c->u); }

bool cv_picture(struct canvas *c, const char *path, struct cbox b, float alpha) {
	int w, h;
	if (!path || path[0] != '/' || !c->ops->image_size || !c->ops->image_part ||
			!c->ops->image_size(c, path, &w, &h) || w <= 0 || h <= 0) return false;
	c->ops->image_part(c, path, (struct cbox){ 0, 0, w, h }, b, alpha);
	return true;
}

bool cv_nine(struct canvas *c, const char *path, struct cbox b) {
	int w, h;
	if (!path || path[0] != '/' || !c->ops->image_size || !c->ops->image_part ||
			!c->ops->image_size(c, path, &w, &h) || w < 3 || h < 3 || b.w <= 0 || b.h <= 0) return false;
	int s = (w < h ? w : h) / 3;                    /* the corner, in the image */
	int d = (int)lround(s * c->u);                  /* ...on the screen */
	if (d < 1) d = 1;
	if (2 * d > b.w) d = b.w / 2;
	if (2 * d > b.h) d = b.h / 2;
	int sx[4] = { 0, s, w - s, w }, sy[4] = { 0, s, h - s, h };
	int dx[4] = { b.x, b.x + d, b.x + b.w - d, b.x + b.w }, dy[4] = { b.y, b.y + d, b.y + b.h - d, b.y + b.h };
	for (int j = 0; j < 3; j++)
		for (int i = 0; i < 3; i++) {
			struct cbox src = { sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j] };
			struct cbox dst = { dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j] };
			if (src.w > 0 && src.h > 0 && dst.w > 0 && dst.h > 0) c->ops->image_part(c, path, src, dst, 1);
		}
	return true;
}

static uint32_t mix(uint32_t a, uint32_t b, double t) {
	uint32_t out = 0;
	for (int s = 0; s < 32; s += 8)
		out |= (uint32_t)lround(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t) << s;
	return out;
}

void cv_gradient(struct canvas *c, struct cbox b, uint32_t from, uint32_t to, bool vertical) {
	int len = vertical ? b.h : b.w;
	if (len <= 0) return;
	/* bands of 2 px: smooth enough, few rects */
	int steps = len / 2 < 64 ? (len / 2 > 0 ? len / 2 : 1) : 64;
	for (int i = 0; i < steps; i++) {
		int a0 = len * i / steps, a1 = len * (i + 1) / steps;
		uint32_t col = mix(from, to, steps > 1 ? (double)i / (steps - 1) : 0);
		cv_rect(c, vertical ? (struct cbox){ b.x, b.y + a0, b.w, a1 - a0 } : (struct cbox){ b.x + a0, b.y, a1 - a0, b.h }, col);
	}
}

void cv_gradient_rounded(struct canvas *c, struct cbox b, uint32_t from, uint32_t to, bool vertical, int r) {
	if (r * 2 > b.h) r = b.h / 2;
	if (r * 2 > b.w) r = b.w / 2;
	if (r <= 1) { cv_gradient(c, b, from, to, vertical); return; }
	/* Clip each scanline to the same circle used by cv_rounded. Bands
	 * follow the square gradient, so changing radius only clips corners. */
	int len = vertical ? b.h : b.w;
	int steps = len / 2 < 64 ? (len / 2 > 0 ? len / 2 : 1) : 64;
	for (int y = 0; y < b.h; y++) {
		int edge = y < b.h / 2 ? y : b.h - 1 - y, inset = 0;
		if (edge < r) {
			double dy = r - edge - 0.5;
			inset = (int)lround(r - sqrt(fmax(0, (double)r * r - dy * dy)));
		}
		for (int i = 0; i < (vertical ? 1 : steps); i++) {
			int band = vertical ? ((y + 1) * steps - 1) / len : i;
			int x0 = vertical ? inset : b.w * i / steps;
			int x1 = vertical ? b.w - inset : b.w * (i + 1) / steps;
			if (x0 < inset) x0 = inset;
			if (x1 > b.w - inset) x1 = b.w - inset;
			cv_rect(c, (struct cbox){ b.x + x0, b.y + y, x1 - x0, 1 },
				mix(from, to, steps > 1 ? (double)band / (steps - 1) : 0));
		}
	}
}

void cv_rounded(struct canvas *c, struct cbox b, int r, uint32_t argb) {
	if (r * 2 > b.h) r = b.h / 2;
	if (r * 2 > b.w) r = b.w / 2;
	if (r <= 1) { cv_rect(c, b, argb); return; }
	cv_rect(c, (struct cbox){ b.x, b.y + r, b.w, b.h - 2 * r }, argb);
	for (int i = 0; i < r; i++) {
		/* row i from the top edge: inset where the circle starts */
		double dy = r - i - 0.5;
		int in = (int)lround(r - sqrt(fmax(0, (double)r * r - dy * dy)));
		cv_rect(c, (struct cbox){ b.x + in, b.y + i, b.w - 2 * in, 1 }, argb);
		cv_rect(c, (struct cbox){ b.x + in, b.y + b.h - 1 - i, b.w - 2 * in, 1 }, argb);
	}
}

void cv_border(struct canvas *c, struct cbox b, int w, uint32_t argb) {
	if (w <= 0) return;
	cv_rect(c, (struct cbox){ b.x, b.y, b.w, w }, argb);
	cv_rect(c, (struct cbox){ b.x, b.y + b.h - w, b.w, w }, argb);
	cv_rect(c, (struct cbox){ b.x, b.y + w, w, b.h - 2 * w }, argb);
	cv_rect(c, (struct cbox){ b.x + b.w - w, b.y + w, w, b.h - 2 * w }, argb);
}

void cv_bevel(struct canvas *c, struct cbox b, bool raised, int w, uint32_t light, uint32_t dark) {
	if (w <= 0) return;
	uint32_t tl = raised ? light : dark, br = raised ? dark : light;
	cv_rect(c, (struct cbox){ b.x, b.y, b.w - w, w }, tl);
	cv_rect(c, (struct cbox){ b.x, b.y + w, w, b.h - 2 * w }, tl);
	cv_rect(c, (struct cbox){ b.x, b.y + b.h - w, b.w, w }, br);
	cv_rect(c, (struct cbox){ b.x + b.w - w, b.y, w, b.h - w }, br);
}

void cv_shadow(struct canvas *c, struct cbox b, bool soft, int offset, int r, uint32_t argb) {
	if (!soft) {
		cv_rounded(c, (struct cbox){ b.x + offset, b.y + offset, b.w, b.h }, r, argb);
		return;
	}
	/* a stand-in for a blur: layers, each a little bigger and fainter */
	int layers = 4;
	uint32_t a = argb >> 24;
	for (int i = layers; i >= 1; i--) {
		int g = offset * i / 2;
		uint32_t col = (argb & 0xffffff) | (uint32_t)(a / (layers + 1)) << 24;
		cv_rounded(c, (struct cbox){ b.x - g + offset / 2, b.y - g + offset, b.w + 2 * g, b.h + 2 * g }, r + g, col);
	}
}

void cv_paint(struct canvas *c, struct cbox b, const char *key) {
	struct theme_paint p = theme_paint(key);
	switch (p.kind) {
	case PAINT_SOLID: cv_rect(c, b, p.a); break;
	case PAINT_GRADIENT: cv_gradient(c, b, p.a, p.b, p.vertical); break;
	case PAINT_IMAGE:
		if (!cv_picture(c, p.image, b, 1)) cv_rect(c, b, theme_color("color.surface"));   /* not loaded (yet) */
		break;
	}
}
