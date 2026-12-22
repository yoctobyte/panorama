/* Panorama: the calendar (behaviour.clock_click: calendar; GNOME). A month
 * popup at a dock's clock: the month and year with arrows to the one
 * before and after, the weekdays from Monday, today marked. A click
 * elsewhere or Escape closes it. Styled as the clock place (clock.panel.*,
 * clock.title.*, clock.item.* for the days, clock.toggle.active.* for
 * today). */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <xkbcommon/xkbcommon.h>
#include "calendar.h"
#include "canvas_wlr.h"
#include "dock.h"
#include "panorama.h"
#include "widget.h"

static struct {
	bool open;
	int x, y;          /* the anchor: centre of the clock's edge facing the screen */
	bool below;        /* the popup hangs below the anchor (a top bar) */
	int year, month;   /* shown: month 0..11 */
} C;

static double unit(struct pano_server *server) {
	struct wlr_box sb;
	return screen_box(server, &sb) ? sb.height / 1080.0 : 1;
}

static struct wlr_box frame_box(struct pano_server *server) {
	double u = unit(server);
	int w = (int)(7 * 44 * u + 24 * u), h = (int)((48 + 30 + 6 * 38) * u + 24 * u);
	int x = C.x - w / 2;
	struct wlr_box sb;
	if (screen_box(server, &sb)) {
		if (x + w > sb.x + sb.width) x = sb.x + sb.width - w;
		if (x < sb.x) x = sb.x;
	}
	return (struct wlr_box){ x, C.below ? C.y + (int)(6 * u) : C.y - h - (int)(6 * u), w, h };
}

static struct wlr_box arrow_box(struct pano_server *server, int dir) {
	struct wlr_box f = frame_box(server);
	double u = unit(server);
	int s = (int)(36 * u);
	return (struct wlr_box){ dir < 0 ? f.x + (int)(12 * u) : f.x + f.width - (int)(12 * u) - s, f.y + (int)(12 * u), s, s };
}

bool calendar_open(void) { return C.open; }

void calendar_toggle(struct pano_server *server, int x, int y, bool below) {
	if (C.open) { calendar_close(server); return; }
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	C.open = true;
	C.x = x; C.y = y; C.below = below;
	C.year = tm.tm_year + 1900; C.month = tm.tm_mon;
	server_schedule_frame(server);
}

void calendar_close(struct pano_server *server) {
	if (!C.open) return;
	C.open = false;
	server_schedule_frame(server);
}

static bool inside(struct wlr_box b, double x, double y) {
	return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}

static void step(int d) {
	C.month += d;
	if (C.month < 0) { C.month = 11; C.year--; }
	if (C.month > 11) { C.month = 0; C.year++; }
}

bool calendar_click(struct pano_server *server, double x, double y) {
	if (!C.open) return false;
	for (int d = -1; d <= 1; d += 2) {
		if (inside(arrow_box(server, d), x, y)) { step(d); server_schedule_frame(server); return true; }
	}
	if (inside(frame_box(server), x, y)) return true;
	calendar_close(server);
	/* elsewhere: only closes it; on the dock's other buttons the click goes on */
	return dock_at(server, x, y) != 1;
}

bool calendar_key(struct pano_server *server, uint32_t sym) {
	if (!C.open) return false;
	if (sym == XKB_KEY_Escape) calendar_close(server);
	else if (sym == XKB_KEY_Left || sym == XKB_KEY_Page_Up) step(-1);
	else if (sym == XKB_KEY_Right || sym == XKB_KEY_Page_Down) step(1);
	else return false;
	server_schedule_frame(server);
	return true;
}

static int days_in(int year, int month) {
	static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
	return d[month] + (month == 1 && leap);
}

void calendar_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!C.open) return;
	double u = unit(server);
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, u);
	struct wlr_box f = frame_box(server);
	widget_panel(c, "clock", (struct cbox){ f.x, f.y, f.width, f.height });
	struct tm first = { .tm_year = C.year - 1900, .tm_mon = C.month, .tm_mday = 1, .tm_hour = 12 };
	mktime(&first);
	char title[64];
	strftime(title, sizeof(title), "%B %Y", &first);
	int px = (int)(20 * u), spx = (int)(15 * u);
	uint32_t fg = wcolor("clock", WK_ITEM, W_NORMAL, WP_FG), dim = wcolor("clock", WK_ITEM, W_DISABLED, WP_FG);
	cv_text(c, title, px, wcolor("clock", WK_TITLE, W_NORMAL, WP_FG), f.x + f.width / 2, f.y + (int)(18 * u), f.width, ALIGN_CENTRE);
	for (int d = -1; d <= 1; d += 2) {
		struct wlr_box a = arrow_box(server, d);
		widget_button(c, "clock", (struct cbox){ a.x, a.y, a.width, a.height }, d < 0 ? "<" : ">", W_NORMAL);
	}
	int cell = (int)(44 * u), rowh = (int)(38 * u), x0 = f.x + (int)(12 * u), y0 = f.y + (int)(60 * u);
	/* weekday names from Monday: 2024-01-01 was one */
	for (int i = 0; i < 7; i++) {
		struct tm wd = { .tm_year = 124, .tm_mon = 0, .tm_mday = 1 + i, .tm_hour = 12 };
		mktime(&wd);
		char n[16];
		strftime(n, sizeof(n), "%a", &wd);
		cv_text(c, n, spx, dim, x0 + i * cell + cell / 2, y0, cell, ALIGN_CENTRE);
	}
	y0 += (int)(30 * u);
	time_t now = time(NULL);
	struct tm today;
	localtime_r(&now, &today);
	int lead = (first.tm_wday + 6) % 7, n = days_in(C.year, C.month);
	for (int d = 1; d <= n; d++) {
		int k = lead + d - 1;
		struct cbox b = { x0 + (k % 7) * cell + (int)(3 * u), y0 + (k / 7) * rowh, cell - (int)(6 * u), rowh - (int)(4 * u) };
		bool is_today = d == today.tm_mday && C.month == today.tm_mon && C.year == today.tm_year + 1900;
		if (is_today) widget_box(c, "clock", WK_TOGGLE, W_ACTIVE, b);
		char s[4];
		snprintf(s, sizeof(s), "%d", d);
		cv_text(c, s, spx, is_today ? wcolor("clock", WK_TOGGLE, W_ACTIVE, WP_FG) : fg,
			b.x + b.w / 2, b.y + (b.h - spx * 5 / 4) / 2, b.w, ALIGN_CENTRE);
	}
}
