/* Panorama: small drawing helpers. See ui.h. */
#include <string.h>
#include <wlr/render/wlr_texture.h>
#include "icon.h"
#include "text.h"
#include "ui.h"
#include "canvas_wlr.h"

struct wlr_render_color ui_color(uint32_t argb) {
	float a = (argb >> 24) / 255.0f;
	return (struct wlr_render_color){ ((argb >> 16) & 0xff) / 255.0f * a, ((argb >> 8) & 0xff) / 255.0f * a,
		(argb & 0xff) / 255.0f * a, a };
}

void ui_rect(struct wlr_render_pass *pass, struct wlr_box b, double ox, double oy, uint32_t argb) {
	b.x -= (int)ox; b.y -= (int)oy;
	wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){ .box = b, .color = ui_color(argb) });
}

/* s cut to fit max_w px, ending in "…": the longest prefix (whole UTF-8
 * characters, no trailing space) that fits with it; s itself if it fits */
static const char *fit(const char *s, int px, int max_w, char *out, size_t n) {
	if (max_w <= 0 || text_width(s, px) <= max_w) return s;
	size_t len = strlen(s), lo = 0, hi = len < n - 4 ? len : n - 4;
	while (lo < hi) {   /* the largest prefix length that fits */
		size_t mid = (lo + hi + 1) / 2;
		while (mid > lo && ((unsigned char)s[mid] & 0xc0) == 0x80) mid--;   /* a character's start */
		if (mid == lo) { hi = lo; break; }
		memcpy(out, s, mid);
		strcpy(out + mid, "…");
		if (text_width(out, px) <= max_w) lo = mid; else hi = mid - 1;
	}
	while (lo > 0 && ((unsigned char)s[lo] & 0xc0) == 0x80) lo--;
	while (lo > 0 && s[lo - 1] == ' ') lo--;
	if (lo == 0) return s;   /* not even one character: clip as before */
	memcpy(out, s, lo);
	strcpy(out + lo, "…");
	return out;
}

int ui_text(struct wlr_render_pass *pass, const char *s, int px, uint32_t argb, int x, int y,
		double ox, double oy, int max_w, bool centre) {
	char cut[512];
	s = fit(s, px, max_w, cut, sizeof(cut));
	struct wlr_texture *t = text_get(s, px, argb);
	if (!t) return 0;
	int w = (int)t->width;
	if (max_w > 0 && w > max_w) w = max_w;
	if (centre) x -= w / 2;
	wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
		.texture = t, .dst_box = { x - (int)ox, y - (int)oy, w, (int)t->height },
		.src_box = { 0, 0, w, t->height },
	});
	return w;
}

uint32_t ui_hue(const char *s) {
	uint32_t h = 2166136261u;
	for (; s && *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
	static const uint32_t pal[] = { 0xff3f7fd6, 0xffd6543f, 0xff3fb27f, 0xffb23fa8, 0xffd69a3f,
		0xff3fa8b2, 0xff7a5cd6, 0xff8fb23f };
	int n = theme_list_count("icon.fallback_palette");   /* a theme's own palette */
	uint32_t c;
	if (n > 0 && theme_list_color("icon.fallback_palette", (int)(h % (uint32_t)n), &c)) return c;
	return pal[h % (sizeof(pal) / sizeof(pal[0]))];
}

void ui_icon(struct wlr_render_pass *pass, const char *icon, const char *label, struct wlr_box b,
		double ox, double oy, float alpha) {
	struct wlr_texture *t = icon && *icon ? icon_get(icon, b.width) : NULL;
	if (t) {
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = t, .dst_box = { b.x - (int)ox, b.y - (int)oy, b.width, b.height },
			.filter_mode = WLR_SCALE_FILTER_BILINEAR, .alpha = alpha < 1 ? &alpha : NULL });
		return;
	}
	uint32_t c = ui_hue(label);
	c = (c & 0x00ffffff) | ((uint32_t)(alpha * 255) << 24);
	ui_rect(pass, b, ox, oy, c);
	char g[8] = "?";
	if (label && *label) {
		int n = ((unsigned char)label[0] >= 0xc0) ? ((unsigned char)label[0] >= 0xf0 ? 4 : (unsigned char)label[0] >= 0xe0 ? 3 : 2) : 1;
		memcpy(g, label, n);
		g[n] = 0;
		if (n == 1 && g[0] >= 'a' && g[0] <= 'z') g[0] -= 32;
	}
	ui_text(pass, g, b.height * 70 / 100, 0xffffffff, b.x + b.width / 2, b.y + b.height * 4 / 100, ox, oy, 0, true);
}

void ui_widget(struct wlr_render_pass *pass, struct wlr_box b, double ox, double oy, double u,
		const char *comp, enum widget_kind kind, enum wstate state) {
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, u);
	widget_box(c, comp, kind, state, (struct cbox){ b.x, b.y, b.width, b.height });
}
