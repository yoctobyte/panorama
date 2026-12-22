#include <math.h>
/* Panorama: widgets. See widget.h and widget_def.h. */
#include <stdio.h>
#include <string.h>
#include "widget.h"

/* ---- properties ---- */

const char *wkey(char *buf, size_t n, const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	char base[64];
	if (s != W_NORMAL) {
		snprintf(base, sizeof(base), "%s.%s.%s", widget_names[w], wstate_names[s], wprop_names[p]);
		if (!theme_known(base)) s = W_NORMAL;
	}
	if (s == W_NORMAL) snprintf(base, sizeof(base), "%s.%s", widget_names[w], wprop_names[p]);
	if (comp && *comp) snprintf(buf, n, "%s.%s", comp, base);
	else snprintf(buf, n, "%s", base);
	return buf;
}

/* A size a renderer computes from its own layout today (a share of a row's
 * height): the theme's value when the theme sets it, for this place or the
 * widget, else today's. u: pixels per 1080 lines. */
int wmetric(const char *comp, enum widget_kind w, enum wprop p, double u, int today) {
	char k[96], g[96];
	wkey(k, sizeof(k), comp, w, W_NORMAL, p);
	wkey(g, sizeof(g), NULL, w, W_NORMAL, p);
	if (theme_has(k)) return (int)lround(theme_num(k) * u);
	if (theme_has(g)) return (int)lround(theme_num(g) * u);
	return today;
}

uint32_t wcolor(const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	char k[96];
	return theme_color(wkey(k, sizeof(k), comp, w, s, p));
}

double wsize(const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	char k[96];
	return theme_size(wkey(k, sizeof(k), comp, w, s, p));
}

int wpx(struct canvas *c, const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	return cv_px(c, wsize(comp, w, s, p));
}

const char *wstr(const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	char k[96];
	return theme_str(wkey(k, sizeof(k), comp, w, s, p));
}

struct theme_paint wpaint(const char *comp, enum widget_kind w, enum wstate s, enum wprop p) {
	char k[96];
	return theme_paint(wkey(k, sizeof(k), comp, w, s, p));
}

/* the widget has this property (the catalogue) */
static bool has(const char *comp, enum widget_kind w, enum wprop p) {
	char k[96];
	snprintf(k, sizeof(k), "%s.%s", widget_names[w], wprop_names[p]);
	return theme_known(k);
}

static enum calign align(const char *comp, enum widget_kind w, enum wstate s) {
	if (!has(comp, w, WP_ALIGN)) return ALIGN_LEFT;
	const char *a = wstr(comp, w, s, WP_ALIGN);
	return !strcmp(a, "centre") ? ALIGN_CENTRE : !strcmp(a, "right") ? ALIGN_RIGHT : ALIGN_LEFT;
}

/* ---- the common body ---- */

static void fill(struct canvas *c, struct cbox b, struct theme_paint p, int r) {
	switch (p.kind) {
	case PAINT_SOLID: cv_rounded(c, b, r, p.a); break;
	case PAINT_GRADIENT: cv_gradient_rounded(c, b, p.a, p.b, p.vertical, r); break;
	case PAINT_IMAGE:
		if (!cv_picture(c, p.image, b, 1)) cv_rect(c, b, theme_color("color.surface"));   /* not loaded (yet) */
		break;
	}
}

void widget_box(struct canvas *c, const char *comp, enum widget_kind w, enum wstate s, struct cbox b) {
	/* a widget image (9-slice) replaces bg, border and bevel (105) */
	if (has(comp, w, WP_IMAGE)) {
		char k[96], path[512];
		if (*theme_image(wkey(k, sizeof(k), comp, w, s, WP_IMAGE), path, sizeof(path)) && cv_nine(c, path, b)) return;
	}
	int r = has(comp, w, WP_RADIUS) ? wpx(c, comp, w, s, WP_RADIUS) : 0;
	if (has(comp, w, WP_SHADOW)) {
		const char *sh = wstr(comp, w, s, WP_SHADOW);
		if (strcmp(sh, "none"))
			cv_shadow(c, b, !strcmp(sh, "soft"), wpx(c, comp, w, s, WP_SHADOW_OFFSET), r, wcolor(comp, w, s, WP_SHADOW_COLOR));
	}
	if (has(comp, w, WP_BG)) fill(c, b, wpaint(comp, w, s, WP_BG), r);
	const char *bv = has(comp, w, WP_BEVEL) ? wstr(comp, w, s, WP_BEVEL) : "none";
	if (strcmp(bv, "none")) {
		/* held down or chosen: a raised edge sinks */
		bool raised = !strcmp(bv, "raised") && s != W_PRESSED && s != W_ACTIVE;
		int bw = cv_px(c, 2) > 1 ? cv_px(c, 2) : 1;
		cv_bevel(c, b, raised, bw, wcolor(comp, w, s, WP_LIGHT), wcolor(comp, w, s, WP_DARK));
	} else if (has(comp, w, WP_BORDER_WIDTH)) {
		int bw = wpx(c, comp, w, s, WP_BORDER_WIDTH);
		if (bw > 0) cv_border(c, b, bw, wcolor(comp, w, s, WP_BORDER));
	}
}

struct cbox widget_inner(struct canvas *c, const char *comp, enum widget_kind w, struct cbox b) {
	int px = has(comp, w, WP_PAD_X) ? wpx(c, comp, w, W_NORMAL, WP_PAD_X) : 0;
	int py = has(comp, w, WP_PAD_Y) ? wpx(c, comp, w, W_NORMAL, WP_PAD_Y) : 0;
	return (struct cbox){ b.x + px, b.y + py, b.w - 2 * px, b.h - 2 * py };
}

int widget_height(struct canvas *c, const char *comp, enum widget_kind w) {
	if (has(comp, w, WP_HEIGHT)) return wpx(c, comp, w, W_NORMAL, WP_HEIGHT);
	int t = has(comp, w, WP_TEXT_SIZE) ? wpx(c, comp, w, W_NORMAL, WP_TEXT_SIZE) : cv_px(c, theme_size("size.text"));
	int py = has(comp, w, WP_PAD_Y) ? wpx(c, comp, w, W_NORMAL, WP_PAD_Y) : 0;
	return t * 5 / 4 + 2 * py;
}

/* a label in a box: vertically centred unless the box is a free area */
static void label(struct canvas *c, const char *comp, enum widget_kind w, enum wstate s, struct cbox b,
		const char *text, uint32_t col, bool top) {
	struct cbox in = widget_inner(c, comp, w, b);
	int px = wpx(c, comp, w, s, WP_TEXT_SIZE);
	enum calign a = align(comp, w, s);
	int x = a == ALIGN_CENTRE ? in.x + in.w / 2 : a == ALIGN_RIGHT ? in.x + in.w : in.x;
	int y = top ? in.y : b.y + (b.h - px * 5 / 4) / 2;
	cv_text(c, text, px, col, x, y, in.w, a);
}

/* ---- the widgets ---- */

void widget_panel(struct canvas *c, const char *comp, struct cbox b) {
	widget_box(c, comp, WK_PANEL, W_NORMAL, b);
	int ah = wpx(c, comp, WK_PANEL, W_NORMAL, WP_ACCENT_HEIGHT);
	if (ah > 0) {
		int r = wpx(c, comp, WK_PANEL, W_NORMAL, WP_RADIUS);
		int in = r > ah ? r : 0;
		cv_rect(c, (struct cbox){ b.x + in, b.y, b.w - 2 * in, ah }, wcolor(comp, WK_PANEL, W_NORMAL, WP_ACCENT));
	}
}

void widget_title(struct canvas *c, const char *comp, struct cbox b, const char *text) {
	label(c, comp, WK_TITLE, W_NORMAL, b, text, wcolor(comp, WK_TITLE, W_NORMAL, WP_FG), true);
}

void widget_item(struct canvas *c, const char *comp, struct cbox b, const char *text, enum wstate s, bool danger) {
	widget_box(c, comp, WK_ITEM, s, b);
	uint32_t col = s == W_DISABLED ? wcolor(comp, WK_ITEM, s, WP_FG)
		: danger ? wcolor(comp, WK_ITEM, s, WP_DANGER) : wcolor(comp, WK_ITEM, s, WP_FG);
	label(c, comp, WK_ITEM, s, b, text, col, true);
}

void widget_button(struct canvas *c, const char *comp, struct cbox b, const char *text, enum wstate s) {
	widget_box(c, comp, WK_BUTTON, s, b);
	label(c, comp, WK_BUTTON, s, b, text, wcolor(comp, WK_BUTTON, s, WP_FG), false);
}

void widget_row(struct canvas *c, const char *comp, struct cbox b, const char *icon, const char *text,
		const char *detail, enum wstate s) {
	widget_box(c, comp, WK_ROW, s, b);
	struct cbox in = widget_inner(c, comp, WK_ROW, b);
	int is = wpx(c, comp, WK_ROW, s, WP_ICON_SIZE);
	if (is > in.h) is = in.h;
	int x = in.x;
	if (icon || text) {
		cv_image(c, icon, text, (struct cbox){ x, b.y + (b.h - is) / 2, is, is }, 1);
		x += is + wpx(c, comp, WK_ROW, s, WP_PAD_X) / 2;
	}
	int px = wpx(c, comp, WK_ROW, s, WP_TEXT_SIZE);
	int y = b.y + (b.h - px * 5 / 4) / 2;
	int dw = detail && *detail ? cv_text_width(c, detail, px * 4 / 5) : 0;
	if (dw > in.w / 3) dw = in.w / 3;
	cv_text(c, text, px, wcolor(comp, WK_ROW, s, WP_FG), x, y, in.x + in.w - x - (dw ? dw + px : 0), ALIGN_LEFT);
	if (dw) cv_text(c, detail, px * 4 / 5, wcolor(comp, WK_ROW, s, WP_FG_DIM), in.x + in.w, y + px / 8, dw, ALIGN_RIGHT);
}

void widget_tile(struct canvas *c, const char *comp, struct cbox b, const char *icon, const char *text, enum wstate s) {
	widget_box(c, comp, WK_TILE, s, b);
	struct cbox in = widget_inner(c, comp, WK_TILE, b);
	int px = wpx(c, comp, WK_TILE, s, WP_TEXT_SIZE);
	int is = wpx(c, comp, WK_TILE, s, WP_ICON_SIZE);
	int room = in.h - px * 5 / 4;
	if (is > room) is = room;
	if (is > in.w) is = in.w;
	cv_image(c, icon, text, (struct cbox){ in.x + (in.w - is) / 2, in.y, is, is }, 1);
	cv_text(c, text, px, wcolor(comp, WK_TILE, s, WP_FG), in.x + in.w / 2, in.y + is + px / 4, in.w, ALIGN_CENTRE);
}

void widget_toggle(struct canvas *c, const char *comp, struct cbox b, const char *const *labels, int n, int on, int hover) {
	for (int i = 0; i < n; i++) {
		struct cbox p = { b.x + b.w * i / n, b.y, b.w * (i + 1) / n - b.w * i / n, b.h };
		enum wstate s = i == on ? W_ACTIVE : i == hover ? W_HOVER : W_NORMAL;
		widget_box(c, comp, WK_TOGGLE, s, p);
		int px = wpx(c, comp, WK_TOGGLE, s, WP_TEXT_SIZE);
		cv_text(c, labels[i], px, wcolor(comp, WK_TOGGLE, s, WP_FG), p.x + p.w / 2, p.y + (p.h - px * 5 / 4) / 2,
			p.w - wpx(c, comp, WK_TOGGLE, s, WP_PAD_X), ALIGN_CENTRE);
	}
}

void widget_slider(struct canvas *c, const char *comp, struct cbox b, double value, enum wstate s) {
	value = value < 0 ? 0 : value > 1 ? 1 : value;
	int h = wpx(c, comp, WK_SLIDER, s, WP_HEIGHT);
	if (h <= 0) h = b.h;   /* 0: the track fills the box */
	if (h < 2) h = 2;
	int r = wpx(c, comp, WK_SLIDER, s, WP_RADIUS);
	struct cbox track = { b.x, b.y + (b.h - h) / 2, b.w, h };
	widget_box(c, comp, WK_SLIDER, s, track);
	struct cbox done = track;
	done.w = (int)(b.w * value);
	cv_rounded(c, done, r, wcolor(comp, WK_SLIDER, s, WP_ACCENT));
	int k = h * 2 < b.h ? h * 2 : b.h;   /* the knob */
	cv_rounded(c, (struct cbox){ b.x + done.w - k / 2, b.y + (b.h - k) / 2, k, k }, r ? k / 2 : 0, wcolor(comp, WK_SLIDER, s, WP_FG));
}

void widget_field(struct canvas *c, const char *comp, struct cbox b, const char *text, const char *placeholder,
		enum wstate s, int caret) {
	widget_box(c, comp, WK_FIELD, s, b);
	/* bevelled themes: a field is sunken (Windows 95) */
	if (strcmp(wstr(comp, WK_FIELD, s, WP_BEVEL), "none") && !strcmp(wstr(comp, WK_FIELD, s, WP_BEVEL), "raised"))
		cv_bevel(c, b, false, cv_px(c, 2) > 1 ? cv_px(c, 2) : 1, wcolor(comp, WK_FIELD, s, WP_LIGHT), wcolor(comp, WK_FIELD, s, WP_DARK));
	struct cbox in = widget_inner(c, comp, WK_FIELD, b);
	int px = wpx(c, comp, WK_FIELD, s, WP_TEXT_SIZE);
	int y = b.y + (b.h - px * 5 / 4) / 2;
	bool empty = !text || !*text;
	cv_text(c, empty ? placeholder : text, px, wcolor(comp, WK_FIELD, s, empty ? WP_FG_DIM : WP_FG), in.x, y, in.w, ALIGN_LEFT);
	if (caret >= 0 && s == W_FOCUSED) {
		char part[512];
		snprintf(part, sizeof(part), "%.*s", caret, empty ? "" : text);
		int x = in.x + (*part ? cv_text_width(c, part, px) : 0);
		cv_rect(c, (struct cbox){ x, y, cv_px(c, 2) > 1 ? cv_px(c, 2) : 1, px * 5 / 4 }, wcolor(comp, WK_FIELD, s, WP_ACCENT));
	}
}

void widget_badge(struct canvas *c, const char *comp, struct cbox b, const char *text) {
	widget_box(c, comp, WK_BADGE, W_NORMAL, b);
	label(c, comp, WK_BADGE, W_NORMAL, b, text, wcolor(comp, WK_BADGE, W_NORMAL, WP_FG), false);
}

void widget_notice(struct canvas *c, const char *comp, struct cbox b, const char *text) {
	widget_box(c, comp, WK_NOTICE, W_NORMAL, b);
	label(c, comp, WK_NOTICE, W_NORMAL, b, text, wcolor(comp, WK_NOTICE, W_NORMAL, WP_FG), false);
}

void widget_tooltip(struct canvas *c, const char *comp, struct cbox b, const char *text) {
	widget_box(c, comp, WK_TOOLTIP, W_NORMAL, b);
	label(c, comp, WK_TOOLTIP, W_NORMAL, b, text, wcolor(comp, WK_TOOLTIP, W_NORMAL, WP_FG), false);
}

void widget_separator(struct canvas *c, const char *comp, struct cbox b) {
	int t = wpx(c, comp, WK_SEPARATOR, W_NORMAL, WP_HEIGHT);
	if (t < 1) t = 1;
	struct cbox in = widget_inner(c, comp, WK_SEPARATOR, b);
	cv_rect(c, (struct cbox){ in.x, b.y + (b.h - t) / 2, in.w, t }, wcolor(comp, WK_SEPARATOR, W_NORMAL, WP_FG));
}

void widget_scrollbar(struct canvas *c, const char *comp, struct cbox b, double pos, double frac, enum wstate s) {
	/* Bevel belongs to the thumb; the track stays recessed/flat. */
	int r = wpx(c, comp, WK_SCROLLBAR, s, WP_RADIUS);
	fill(c, b, wpaint(comp, WK_SCROLLBAR, s, WP_BG), r);
	bool vertical = b.h >= b.w;
	int len = vertical ? b.h : b.w;
	if (len <= 0) return;
	frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
	pos = pos < 0 ? 0 : pos > 1 ? 1 : pos;
	int l = (int)(len * frac);
	int minimum = cv_px(c, 8);
	if (l < minimum) l = minimum;
	if (l > len) l = len;
	int a = (int)(len * pos);
	if (a > len - l) a = len - l;
	struct cbox t = vertical ? (struct cbox){ b.x, b.y + a, b.w, l } : (struct cbox){ b.x + a, b.y, l, b.h };
	cv_rounded(c, t, r, wcolor(comp, WK_SCROLLBAR, s, WP_ACCENT));
	const char *bevel = wstr(comp, WK_SCROLLBAR, s, WP_BEVEL);
	if (strcmp(bevel, "none"))
		cv_bevel(c, t, !strcmp(bevel, "raised"), cv_px(c, 2) > 1 ? cv_px(c, 2) : 1,
			wcolor(comp, WK_SCROLLBAR, s, WP_LIGHT), wcolor(comp, WK_SCROLLBAR, s, WP_DARK));
}

void widget_titlebar(struct canvas *c, const char *comp, struct cbox b, const char *title, bool focused) {
	enum wstate s = focused ? W_FOCUSED : W_NORMAL;
	widget_box(c, comp, WK_TITLEBAR, s, b);
	label(c, comp, WK_TITLEBAR, s, b, title, wcolor(comp, WK_TITLEBAR, s, WP_FG), false);
}

void widget_frame_button(struct canvas *c, const char *comp, struct cbox b, enum frame_button kind, enum wstate s) {
	widget_box(c, comp, WK_FRAME_BUTTON, s, b);
	/* a plain mark until the theme's glyph images are drawn */
	uint32_t col = kind == FB_CLOSE && s == W_HOVER ? wcolor(comp, WK_FRAME_BUTTON, s, WP_DANGER) : wcolor(comp, WK_FRAME_BUTTON, s, WP_FG);
	int g = wpx(c, comp, WK_FRAME_BUTTON, s, WP_ICON_SIZE), t = cv_px(c, 2) > 1 ? cv_px(c, 2) : 1;
	int x = b.x + (b.w - g) / 2, y = b.y + (b.h - g) / 2;
	switch (kind) {
	case FB_MINIMIZE: cv_rect(c, (struct cbox){ x, y + g - t, g, t }, col); break;
	case FB_MAXIMIZE: cv_border(c, (struct cbox){ x, y, g, g }, t, col); cv_rect(c, (struct cbox){ x, y, g, t * 2 }, col); break;
	case FB_CLOSE:
		for (int i = 0; i < g; i++) {
			cv_rect(c, (struct cbox){ x + i, y + i, t, t }, col);
			cv_rect(c, (struct cbox){ x + g - 1 - i, y + i, t, t }, col);
		}
		break;
	}
}

void widget_frame_border(struct canvas *c, const char *comp, struct cbox b, bool focused) {
	enum wstate s = focused ? W_FOCUSED : W_NORMAL;
	int bw = wpx(c, comp, WK_FRAME_BORDER, s, WP_BORDER_WIDTH);
	if (bw < 1) return;
	cv_border(c, (struct cbox){ b.x - bw, b.y - bw, b.w + 2 * bw, b.h + 2 * bw }, bw, wcolor(comp, WK_FRAME_BORDER, s, WP_BORDER));
}
