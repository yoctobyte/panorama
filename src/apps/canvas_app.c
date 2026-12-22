/* The shared widget canvas on an app's CPU pixel buffer. Theme images
 * (paths) are decoded here, in the app's own process (image_load.h);
 * icons by name come from the icon cache the compositor's helper fills
 * (and notification pictures are put there by panorama-bus). */
#define _DEFAULT_SOURCE
#define IMAGE_LOAD_IMPL
#include "../image_load.h"
#include "../icon_cache.h"
#include <string.h>
#include "client.h"

static void a_rect(struct canvas *c, struct cbox b, uint32_t argb) {
	app_fill(c->impl, b.x, b.y, b.w, b.h, argb);
}
static int a_text(struct canvas *c, const char *s, int px, uint32_t argb, int x, int y, int max_w) {
	return app_text(c->impl, x, y, px, argb, s, max_w);
}
static int a_width(struct canvas *c, const char *s, int px) {
	return app_text_width(s, px);
}
/* decoded pictures: premultiplied ARGB, a few, per theme generation */
#define PICS 12
static struct pic { char key[512]; unsigned gen; int w, h; uint32_t *px; unsigned used; } pics[PICS];
static unsigned tick;

static struct pic *pic_put(const char *key, int w, int h, uint32_t *px) {
	struct pic *p = &pics[0];
	for (int i = 1; i < PICS; i++) if (pics[i].used < p->used) p = &pics[i];
	free(p->px);
	snprintf(p->key, sizeof(p->key), "%s", key);
	p->gen = theme_generation(); p->w = w; p->h = h; p->px = px; p->used = ++tick;
	return p;
}

static struct pic *pic_find(const char *key) {
	for (int i = 0; i < PICS; i++)
		if (pics[i].px && pics[i].gen == theme_generation() && !strcmp(pics[i].key, key)) { pics[i].used = ++tick; return &pics[i]; }
	return NULL;
}

/* a theme image file */
static struct pic *picture(const char *path) {
	struct pic *p = pic_find(path);
	if (p) return p;
	struct img im = {0};
	if (!path || path[0] != '/' || !load_path(path, 1024, &im)) return NULL;
	uint32_t *px = malloc((size_t)im.w * im.h * 4);
	for (size_t i = 0; px && i < (size_t)im.w * im.h; i++) {
		uint8_t *q = im.px + i * 4;
		uint32_t a = q[3];
		px[i] = a << 24 | (q[0] * a / 255) << 16 | (q[1] * a / 255) << 8 | (q[2] * a / 255);
	}
	free(im.px);
	return px ? pic_put(path, (int)im.w, (int)im.h, px) : NULL;
}

/* an icon by name, if the cache has it at some size (PIC1, premultiplied) */
static struct pic *cached_icon(const char *name, int want) {
	char key[512], kb[330];
	name = icon_key(name, theme_str("apps.icon_theme"), kb, sizeof(kb));
	snprintf(key, sizeof(key), "icon:%s", name);
	struct pic *p = pic_find(key);
	if (p) return p;
	char dir[PATH_MAX_ICON], path[PATH_MAX_ICON];
	icon_cache_dir(dir, sizeof(dir));
	const int sizes[] = { 48, 96, 192, 256 };
	int start = want <= 48 ? 0 : want <= 96 ? 1 : want <= 192 ? 2 : 3;
	for (int k = 0; k < 4; k++) {
		icon_cache_path(dir, name, sizes[(start + k) % 4], path, sizeof(path));
		FILE *f = fopen(path, "rb");
		if (!f) continue;
		uint32_t hdr[3];
		uint32_t *px = NULL;
		if (fread(hdr, 4, 3, f) == 3 && !memcmp(&hdr[0], "PIC1", 4) && hdr[1] && hdr[2] && hdr[1] <= 2048 && hdr[2] <= 2048) {
			px = malloc((size_t)hdr[1] * hdr[2] * 4);
			if (px && fread(px, 4, (size_t)hdr[1] * hdr[2], f) != (size_t)hdr[1] * hdr[2]) { free(px); px = NULL; }
		}
		fclose(f);
		if (px) return pic_put(key, (int)hdr[1], (int)hdr[2], px);
	}
	/* not there: ask the compositor once (it has the icons helper) */
	static char asked[32][256];
	static int nasked;
	for (int i = 0; i < nasked && i < 32; i++) if (!strcmp(asked[i], name)) return NULL;
	snprintf(asked[nasked++ % 32], sizeof(asked[0]), "%s", name);
	char req[300];
	snprintf(req, sizeof(req), "icon %d %s", sizes[start], name);
	app_send(req);
	return NULL;
}

/* src (picture pixels) scaled into dst, nearest pixel, alpha over */
static void blit(struct app *a, struct pic *p, struct cbox src, struct cbox dst, float alpha) {
	if (dst.w <= 0 || dst.h <= 0 || src.w <= 0 || src.h <= 0) return;
	uint32_t ga = (uint32_t)(alpha * 255 + 0.5f);
	for (int y = dst.y < 0 ? 0 : dst.y; y < dst.y + dst.h && y < a->h; y++) {
		int sy = src.y + (int)((long)(y - dst.y) * src.h / dst.h);
		uint32_t *row = a->px + (size_t)y * a->w;
		for (int x = dst.x < 0 ? 0 : dst.x; x < dst.x + dst.w && x < a->w; x++) {
			int sx = src.x + (int)((long)(x - dst.x) * src.w / dst.w);
			uint32_t s = p->px[(size_t)sy * p->w + sx];
			uint32_t sa = (s >> 24) * ga / 255;
			if (!sa) continue;
			uint32_t d = row[x], o = 0xff000000;
			for (int sh = 0; sh < 24; sh += 8) {
				uint32_t sc = ((s >> sh) & 255) * ga / 255, dc = (d >> sh) & 255;
				o |= (sc + dc * (255 - sa) / 255) << sh;
			}
			row[x] = o;
		}
	}
}

static bool a_image_size(struct canvas *c, const char *path, int *w, int *h) {
	struct pic *p = picture(path);
	if (!p) return false;
	*w = p->w; *h = p->h;
	return true;
}

static void a_image_part(struct canvas *c, const char *path, struct cbox src, struct cbox dst, float alpha) {
	struct pic *p = picture(path);
	if (p) blit(c->impl, p, src, dst, alpha);
}

static void a_image(struct canvas *c, const char *name, const char *label, struct cbox b, float alpha) {
	if (name && name[0] == '/' && cv_picture(c, name, b, alpha)) return;
	struct pic *p = name && *name && name[0] != '/' ? cached_icon(name, b.w) : NULL;
	if (p) {
		/* keep its shape, centred */
		double s = fmin((double)b.w / p->w, (double)b.h / p->h);
		int w = (int)(p->w * s), h = (int)(p->h * s);
		blit(c->impl, p, (struct cbox){ 0, 0, p->w, p->h }, (struct cbox){ b.x + (b.w - w) / 2, b.y + (b.h - h) / 2, w, h }, alpha);
		return;
	}
	/* nothing: a letter on a colour */
	uint32_t bg = theme_color("color.accent"), fg = theme_color("color.accent_text");
	bg = (bg & 0xffffff) | (uint32_t)((bg >> 24) * alpha) << 24;
	cv_rect(c, b, bg);
	char glyph[8] = "?";
	if (label && *label) {
		unsigned char ch = (unsigned char)*label;
		int n = ch >= 0xf0 ? 4 : ch >= 0xe0 ? 3 : ch >= 0xc0 ? 2 : 1;
		if ((size_t)n > strlen(label)) n = (int)strlen(label);
		memcpy(glyph, label, (size_t)n); glyph[n] = 0;
	}
	cv_text(c, glyph, b.h * 2 / 3, fg, b.x + b.w / 2, b.y, b.w, ALIGN_CENTRE);
}
static const struct canvas_ops ops = { a_rect, a_text, a_width, a_image, a_image_size, a_image_part };
struct canvas *app_canvas(struct app *a, struct canvas *c) {
	*c = (struct canvas){ &ops, a, a->h / 1080.0 };
	return c;
}
void app_widget(struct app *a, const char *comp, enum widget_kind kind, enum wstate state,
		int x, int y, int w, int h) {
	struct canvas c;
	widget_box(app_canvas(a, &c), comp, kind, state, (struct cbox){ x, y, w, h });
}
