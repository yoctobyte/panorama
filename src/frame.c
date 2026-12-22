/* Panorama: window frames drawn by Panorama (IDEAS 105, step 6). Which
 * windows get one is decided in protocols.c (frame_wanted); this draws
 * them with the theme's frame widgets (title bar, buttons, border) and
 * says what a pointer press on one means. A frame takes its room from the
 * tile: the app's picture fits below the title bar (window_transform).
 * Full screen and maximized windows and small tiles show none. */
#include <math.h>
#include <string.h>
#include "canvas_wlr.h"
#include "frame.h"
#include "panorama.h"
#include "theme.h"
#include "widget.h"

/* frame sizes (u: pixels per unit at 1080 lines). The frame is part of
 * the window's picture: the app is sized as if framed on the whole screen
 * (frame_room), and a tile shows that picture scaled, frame and all. In
 * tile render mode the app has the tile's own size: the frame as is. */
static double unit(struct pano_window *w) {
	struct wlr_box sb;
	if (!w->sh || !shell_box(w->sh, &sb) || sb.height <= 0 || sb.width <= 0) return 1;
	double k = window_render(w) == RENDER_TILE ? 1 : fmin(w->cur.w / sb.width, w->cur.h / sb.height);
	return sb.height / 1080.0 * fmin(1, k);
}

static void sizes(double u, int *bar, int *border, int *button) {
	struct canvas c = { NULL, NULL, u };
	*bar = widget_height(&c, NULL, WK_TITLEBAR);
	*border = wpx(&c, NULL, WK_FRAME_BORDER, W_NORMAL, WP_BORDER_WIDTH);
	if (*border < 0) *border = 0;
	*button = widget_height(&c, NULL, WK_FRAME_BUTTON);
	if (*button > *bar) *button = *bar;
}

/* the button under the pointer, and the one held down (it acts when
 * released over itself) */
static struct { struct pano_window *hw, *pw; enum frame_part hover, pressed; } F;

static bool is_button(enum frame_part p) { return p == FRAME_MINIMIZE || p == FRAME_MAXIMIZE || p == FRAME_CLOSE; }

void frame_pointer(struct pano_server *server, double lx, double ly) {
	struct wlr_surface *s;
	double sx, sy;
	struct pano_window *w = window_at(server, lx, ly, &s, &sx, &sy);
	enum frame_part p = w ? frame_hit(w, lx, ly) : FRAME_NONE;
	if (!is_button(p)) { p = FRAME_NONE; w = NULL; }
	if (w != F.hw || p != F.hover) {
		F.hw = w;
		F.hover = p;
		server_schedule_frame(server);
	}
}

void frame_press(struct pano_window *w, enum frame_part p) {
	F.pw = w;
	F.pressed = p;
	server_schedule_frame(w->server);
}

void frame_act(struct pano_window *w, enum frame_part p) {
	if (p == FRAME_CLOSE && !strcmp(theme_behaviour("close_button"), "minimize")) p = FRAME_MINIMIZE;
	if (p == FRAME_CLOSE) shell_close(w);
	else if (p == FRAME_MINIMIZE) shell_minimize(w);
	else if (p == FRAME_MAXIMIZE) shell_maximize(w);
}

bool frame_release(struct pano_server *server, double lx, double ly) {
	if (!F.pw) return false;
	struct pano_window *w = F.pw;
	enum frame_part p = F.pressed;
	F.pw = NULL;
	F.pressed = FRAME_NONE;
	server_schedule_frame(server);
	if (frame_hit(w, lx, ly) == p) frame_act(w, p);   /* released elsewhere: nothing */
	return true;
}

void frame_forget(struct pano_window *w) {
	if (F.hw == w) { F.hw = NULL; F.hover = FRAME_NONE; }
	if (F.pw == w) { F.pw = NULL; F.pressed = FRAME_NONE; }
}

static enum frame_part part_of(enum frame_button k) {
	return k == FB_MINIMIZE ? FRAME_MINIMIZE : k == FB_MAXIMIZE ? FRAME_MAXIMIZE : FRAME_CLOSE;
}

bool frame_shown(struct pano_window *w) {
	if (!w->frame || !w->mapped || !w->visible || !w->sh || w->sh->fullscreen == w) return false;
	struct wlr_box sb;
	double su = shell_box(w->sh, &sb) ? sb.height / 1080.0 : 1;
	return w->cur.w >= theme_size("frame.min_tile") * su;
}

bool frame_drawn_for(struct pano_window *w) {
	return w->frame && w->sh && w->sh->fullscreen != w;
}

struct pano_rect frame_inner(struct pano_window *w) {
	struct pano_rect r = w->cur;
	if (!frame_shown(w)) return r;
	int bar, bw, bb;
	sizes(unit(w), &bar, &bw, &bb);
	return (struct pano_rect){ r.x + bw, r.y + bw + bar, r.w - 2 * bw, r.h - 2 * bw - bar };
}

void frame_room(struct pano_window *w, int screen_h, int *dw, int *dh) {
	*dw = *dh = 0;
	if (!frame_drawn_for(w) || screen_h <= 0) return;
	int bar, bw, bb;
	sizes(screen_h / 1080.0, &bar, &bw, &bb);
	*dw = 2 * bw;
	*dh = 2 * bw + bar;
}

/* the buttons, in the theme's order, at its side of the bar */
static int buttons(struct pano_window *w, struct wlr_box bar, int bsize, struct wlr_box *box, enum frame_button *kind) {
	int n = 0, gap = bsize / 5, count = theme_list_count("frame.buttons");
	if (count > 3) count = 3;
	bool left = theme_is("frame.buttons_side", "left");
	int x = left ? bar.x + gap : bar.x + bar.width - gap;
	for (int i = 0; i < count; i++) {
		/* left: in order from the edge; right: the last one at the edge */
		int idx = left ? i : count - 1 - i;
		char item[32];
		theme_list_item("frame.buttons", idx, item, sizeof(item));
		enum frame_button k;
		if (!strcmp(item, "minimize")) k = FB_MINIMIZE;
		else if (!strcmp(item, "maximize")) k = FB_MAXIMIZE;
		else if (!strcmp(item, "close")) k = FB_CLOSE;
		else continue;
		int bx = left ? x : x - bsize;
		box[n] = (struct wlr_box){ bx, bar.y + (bar.height - bsize) / 2, bsize, bsize };
		kind[n++] = k;
		x = left ? x + bsize + gap : x - bsize - gap;
	}
	return n;
}

static struct wlr_box bar_box(struct pano_window *w, int bar, int bw) {
	return (struct wlr_box){ (int)lround(w->cur.x) + bw, (int)lround(w->cur.y) + bw, (int)lround(w->cur.w) - 2 * bw, bar };
}

void frame_render(struct wlr_render_pass *pass, struct pano_window *w, double ox, double oy) {
	if (!frame_shown(w)) return;
	double u = unit(w);
	int bar, bw, bsize;
	sizes(u, &bar, &bw, &bsize);
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, u);
	bool focused = w->sh->focus == w;
	struct wlr_box b = bar_box(w, bar, bw);
	struct wlr_box bx[3];
	enum frame_button k[3];
	int n = buttons(w, b, bsize, bx, k);
	/* the title stops before the buttons */
	struct cbox tb = { b.x, b.y, b.width, b.height };
	for (int i = 0; i < n; i++) {
		if (theme_is("frame.buttons_side", "left")) {
			int e = bx[i].x + bx[i].width - tb.x;
			if (e > 0 && e < tb.w) { tb.x += e; tb.w -= e; }
		} else if (bx[i].x < tb.x + tb.w) {
			tb.w = bx[i].x - tb.x;
		}
	}
	/* the bar over its full width, then the title in its part */
	enum wstate s = focused ? W_FOCUSED : W_NORMAL;
	widget_titlebar(c, NULL, (struct cbox){ b.x, b.y, b.width, b.height }, "", focused);
	const char *title = win_title(w);
	if (!title || !*title) title = win_app_id(w);
	int px = wpx(c, NULL, WK_TITLEBAR, s, WP_TEXT_SIZE), pad = wpx(c, NULL, WK_TITLEBAR, s, WP_PAD_X);
	if (title && *title && tb.w > 2 * pad)
		cv_text(c, title, px, wcolor(NULL, WK_TITLEBAR, s, WP_FG), tb.x + pad, tb.y + (tb.h - px * 5 / 4) / 2, tb.w - 2 * pad, ALIGN_LEFT);
	for (int i = 0; i < n; i++) {
		enum frame_part p = part_of(k[i]);
		enum wstate bs = F.pw == w && F.pressed == p ? W_PRESSED : F.hw == w && F.hover == p ? W_HOVER : W_NORMAL;
		widget_frame_button(c, NULL, (struct cbox){ bx[i].x, bx[i].y, bx[i].width, bx[i].height }, k[i], bs);
	}
	if (bw > 0)
		widget_frame_border(c, NULL, (struct cbox){ (int)lround(w->cur.x) + bw, (int)lround(w->cur.y) + bw,
			(int)lround(w->cur.w) - 2 * bw, (int)lround(w->cur.h) - 2 * bw }, focused);
}

enum frame_part frame_hit(struct pano_window *w, double lx, double ly) {
	if (!frame_shown(w)) return FRAME_NONE;
	int bar, bw, bsize;
	sizes(unit(w), &bar, &bw, &bsize);
	struct wlr_box b = bar_box(w, bar, bw);
	if (lx < w->cur.x || lx >= w->cur.x + w->cur.w || ly < w->cur.y || ly >= w->cur.y + w->cur.h) return FRAME_NONE;
	if (ly >= b.y && ly < b.y + b.height && lx >= b.x && lx < b.x + b.width) {
		struct wlr_box bx[3];
		enum frame_button k[3];
		int n = buttons(w, b, bsize, bx, k);
		for (int i = 0; i < n; i++)
			if (lx >= bx[i].x && lx < bx[i].x + bx[i].width && ly >= bx[i].y && ly < bx[i].y + bx[i].height)
				return part_of(k[i]);
		return FRAME_TITLE;
	}
	struct pano_rect in = frame_inner(w);
	if (lx < in.x || lx >= in.x + in.w || ly < in.y || ly >= in.y + in.h) return FRAME_BORDER;
	return FRAME_NONE;
}
