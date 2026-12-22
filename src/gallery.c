/* Panorama: the widget gallery (IDEAS 105). PANORAMA_GALLERY=1: every
 * widget in every state its theme knows, drawn by the real compositor over
 * the desktop, so a theme can be judged from one screenshot
 * (tools/theme-shot). Rows: widgets; columns: states. */
#include <stdlib.h>
#include <string.h>
#include "canvas_wlr.h"
#include "gallery.h"
#include "widget.h"

bool gallery_on(void) {
	static int on = -1;
	if (on < 0) on = getenv("PANORAMA_GALLERY") && *getenv("PANORAMA_GALLERY") == '1';
	return on;
}

static bool known_state(enum widget_kind w, enum wstate s) {
	if (s == W_NORMAL) return true;
	char k[96];
	/* a state the widget has gives a key of its own */
	for (int p = 0; p < WP_COUNT; p++) {
		snprintf(k, sizeof(k), "%s.%s.%s", widget_names[w], wstate_names[s], wprop_names[p]);
		if (theme_known(k)) return true;
	}
	return false;
}

void gallery_render(struct wlr_render_pass *pass, int width, int height, double ox, double oy) {
	struct canvas_wlr cw;
	double u = height / 1080.0;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, u);
	int x0 = (int)ox, y0 = (int)oy;
	int label_w = (int)(170 * u), pad = (int)(10 * u);
	int cols = W_STATES, rows = WK_COUNT;
	int cw_ = (width - label_w - 2 * pad) / cols, rh = (height - (int)(40 * u) - 2 * pad) / rows;
	widget_panel(c, NULL, (struct cbox){ x0 + pad, y0 + pad, width - 2 * pad, height - 2 * pad });
	int tx = cv_px(c, 14), ts = cv_px(c, 15);
	uint32_t dim = theme_color("color.text_dim");
	char head[96];
	snprintf(head, sizeof(head), "theme: %s", theme_name());
	cv_text(c, head, ts, theme_color("color.text"), x0 + pad + tx, y0 + pad + cv_px(c, 8), label_w, ALIGN_LEFT);
	for (int s = 0; s < cols; s++)
		cv_text(c, wstate_names[s], ts, dim, x0 + pad + label_w + s * cw_ + cw_ / 2, y0 + pad + cv_px(c, 8), cw_, ALIGN_CENTRE);
	static const char *const toggles[] = { "Grid", "Auto", "Free" };
	for (int w = 0; w < rows; w++) {
		int y = y0 + pad + (int)(40 * u) + w * rh;
		cv_text(c, widget_names[w], ts, dim, x0 + pad + tx, y + (rh - ts) / 2, label_w - tx, ALIGN_LEFT);
		for (int s = 0; s < cols; s++) {
			if (!known_state((enum widget_kind)w, (enum wstate)s)) continue;
			struct cbox b = { x0 + pad + label_w + s * cw_ + cv_px(c, 8), y + cv_px(c, 4), cw_ - cv_px(c, 16), rh - cv_px(c, 8) };
			enum wstate st = (enum wstate)s;
			switch ((enum widget_kind)w) {
			case WK_PANEL: widget_panel(c, NULL, b); break;
			case WK_TITLE: widget_title(c, NULL, b, "Title"); break;
			case WK_ITEM: widget_item(c, NULL, b, s == W_NORMAL ? "Item" : "Close", st, s == W_NORMAL ? false : s == W_HOVER); break;
			case WK_BUTTON: widget_button(c, NULL, b, "Button", st); break;
			case WK_ROW: widget_row(c, NULL, b, NULL, "Row", "detail", st); break;
			case WK_TILE: widget_tile(c, NULL, b, NULL, "Tile", st); break;
			case WK_TOGGLE: widget_toggle(c, NULL, b, toggles, 3, s == W_ACTIVE ? 1 : -1, s == W_HOVER ? 2 : -1); break;
			case WK_SLIDER: widget_slider(c, NULL, b, 0.6, st); break;
			case WK_FIELD: widget_field(c, NULL, b, s == W_FOCUSED ? "text" : "", "Search", st, 4); break;
			case WK_BADGE: widget_badge(c, NULL, (struct cbox){ b.x, b.y + b.h / 4, b.w / 3, b.h / 2 }, "12"); break;
			case WK_NOTICE: widget_notice(c, NULL, b, "A notice"); break;
			case WK_TOOLTIP: widget_tooltip(c, NULL, (struct cbox){ b.x, b.y + b.h / 6, b.w * 2 / 3, b.h * 2 / 3 }, "A hint"); break;
			case WK_SEPARATOR: widget_separator(c, NULL, b); break;
			case WK_SCROLLBAR: widget_scrollbar(c, NULL, (struct cbox){ b.x, b.y + b.h / 3, b.w, b.h / 3 }, 0.2, 0.4, st); break;
			case WK_TITLEBAR: widget_titlebar(c, NULL, b, "Window title", s == W_FOCUSED); break;
			case WK_FRAME_BUTTON:
				for (int k = 0; k < 3; k++)
					widget_frame_button(c, NULL, (struct cbox){ b.x + k * (b.h + cv_px(c, 4)), b.y, b.h, b.h }, (enum frame_button)k, st);
				break;
			case WK_FRAME_BORDER: widget_frame_border(c, NULL, (struct cbox){ b.x + 4, b.y + 4, b.w - 8, b.h - 8 }, s == W_FOCUSED); break;
			default: break;
			}
		}
	}
}
