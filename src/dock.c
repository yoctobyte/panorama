/* Panorama: docks (IDEAS 105, 109; feature-theme-skin-containers). A theme
 * may ask for strips that are always there and take their room from the
 * windows:
 *   skin.taskbar: dock south|north N   Win95: Start, a button per window,
 *                                      the tray, the clock;
 *   skin.topbar: dock north|south N    GNOME: Activities, the clock in
 *                                      the middle, tray and system right;
 *   skin.sidebar: dock west|east N     Ubuntu's dock: the favourites,
 *                                      then the running apps.
 * Bare full screen covers them; maximize leaves them. Sizes are theme
 * pixels at 1080 lines. Each is styled as its own place (taskbar.*,
 * topbar.*, sidebar.*: panel, button, field). A horizontal dock spans the
 * screen; a side dock sits between the others. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <wlr/render/pass.h>
#include <wlr/types/wlr_output_layout.h>
#include "bars.h"
#include "dock.h"
#include "notify.h"
#include "startmenu.h"
#include "calendar.h"
#include "panorama.h"
#include "text.h"
#include "theme.h"
#include "ui.h"

enum dock_kind { D_TASKBAR, D_TOPBAR, D_SIDEBAR, D_COUNT };
static const char *const dock_name[D_COUNT] = { "taskbar", "topbar", "sidebar" };

#define MAXB 64
enum part { P_START, P_WIN, P_TRAY, P_CLOCK, P_ACTIVITIES, P_SYSTEM, P_LAUNCH };
struct button {
	struct wlr_box box;
	enum dock_kind dock;
	enum part part;
	struct pano_window *win;
	int index;   /* tray item, launcher */
};
static struct button btn[MAXB];
static int nbtn;
static struct wlr_box boxes[D_COUNT];
static bool on[D_COUNT];
static int pressed = -1;

/* bare full screen covers the docks; the overview keeps them (GNOME's
 * activities keep the top bar and the dock) */
static bool is_shown(struct pano_shell *sh) {
	return !(sh->bare && sh->fullscreen == sh->bare);
}

/* the place a theme asks for, when Panorama can do it */
static bool dock_place(enum dock_kind k, struct place *p) {
	*p = theme_place(dock_name[k]);
	if (p->container != CONT_DOCK) return false;
	if (k == D_SIDEBAR) return p->side == SIDE_WEST || p->side == SIDE_EAST;
	return p->side == SIDE_SOUTH || p->side == SIDE_NORTH;
}

static int thick(const struct place *p, double def, struct wlr_box sb) {
	int t = (int)lround((p->size > 0 ? p->size : def) * sb.height / 1080.0);
	return t < 8 ? 8 : t;
}

/* every dock's box on this screen: horizontal ones first, side ones between */
static bool dock_boxes(struct pano_shell *sh, struct wlr_box sb) {
	bool any = false;
	struct wlr_box rest = sb;
	for (int k = 0; k < D_COUNT; k++) {
		struct place p;
		on[k] = is_shown(sh) && dock_place(k, &p);
		if (!on[k]) continue;
		any = true;
		if (k == D_SIDEBAR) continue;
		int t = thick(&p, 30, sb);
		if (p.side == SIDE_NORTH) {
			boxes[k] = (struct wlr_box){ sb.x, rest.y, sb.width, t };
			rest.y += t; rest.height -= t;
		} else {
			boxes[k] = (struct wlr_box){ sb.x, rest.y + rest.height - t, sb.width, t };
			rest.height -= t;
		}
	}
	if (on[D_SIDEBAR]) {
		struct place p;
		dock_place(D_SIDEBAR, &p);
		int t = thick(&p, 64, sb);
		boxes[D_SIDEBAR] = (struct wlr_box){ p.side == SIDE_WEST ? rest.x : rest.x + rest.width - t, rest.y, t, rest.height };
	}
	return any;
}

bool dock_work_box(struct pano_shell *sh, struct wlr_box sb, struct wlr_box *wb) {
	*wb = sb;
	if (!dock_boxes(sh, sb)) return false;
	for (int k = 0; k < D_COUNT; k++) {
		if (!on[k]) continue;
		struct wlr_box b = boxes[k];
		if (k == D_SIDEBAR) {
			if (b.x == wb->x) wb->x += b.width;
			wb->width -= b.width;
		} else {
			if (b.y == wb->y) wb->y += b.height;
			wb->height -= b.height;
		}
	}
	return true;
}

bool dock_edge(struct pano_shell *sh, int side) {
	struct wlr_box sb;
	if (!shell_box(sh, &sb) || !dock_boxes(sh, sb)) return false;
	for (int k = 0; k < D_COUNT; k++) {
		struct place p;
		if (on[k] && dock_place(k, &p) && (int)p.side == side) return true;
	}
	return false;
}

static const char *win_label(struct pano_window *w) {
	const char *t = win_title(w);
	if (t && *t) return t;
	t = win_app_id(w);
	return t && *t ? t : "?";
}

static void put(enum dock_kind d, enum part part, struct wlr_box b, struct pano_window *w, int index) {
	if (nbtn < MAXB) btn[nbtn++] = (struct button){ b, d, part, w, index };
}

static int count_windows(struct pano_shell *sh) {
	int n = 0;
	struct pano_window *w;
	wl_list_for_each(w, &sh->server->windows, link) if (w->mapped && w->sh == sh) n++;
	return n;
}

/* the right end of a bar: tray icons, then (taskbar) the clock; returns
 * where they start */
static int tray_and_clock(enum dock_kind d, struct wlr_box b, int pad, int px, int right) {
	int h = b.height - 2 * pad;
	if (d == D_TASKBAR) {
		int cw = text_width("00:00", px) + 8 * pad;
		right -= cw;
		put(d, P_CLOCK, (struct wlr_box){ right, b.y + pad, cw, h }, NULL, -1);
	}
	int nt = notify_tray_count();
	if (nt > 12) nt = 12;
	right -= pad + nt * h;
	for (int i = 0; i < nt; i++) put(d, P_TRAY, (struct wlr_box){ right + i * h, b.y + pad, h, h }, NULL, i);
	return right;
}

static int text_px(struct wlr_box b) { return b.height * 45 / 100; }

static void layout_taskbar(struct pano_shell *sh, struct wlr_box b) {
	double u = b.height / 30.0;
	int pad = (int)lround(2 * u), h = b.height - 2 * pad, gap = (int)lround(3 * u);
	int px = text_px((struct wlr_box){ 0, 0, 0, h });
	int sw = text_width("Start", px) + h + 3 * pad;
	put(D_TASKBAR, P_START, (struct wlr_box){ b.x + pad, b.y + pad, sw, h }, NULL, -1);
	int tx = tray_and_clock(D_TASKBAR, b, pad, px, b.x + b.width - pad);
	/* the middle: one button per window, in opening order, at most 160 wide */
	int x0 = b.x + pad + sw + gap * 2, x1 = tx - gap * 2, n = count_windows(sh);
	if (!n || x1 <= x0) return;
	int ww = (x1 - x0) / n - gap, maxw = (int)lround(160 * u);
	if (ww > maxw) ww = maxw;
	if (ww < h) ww = h;
	int x = x0;
	struct pano_window *w;
	wl_list_for_each(w, &sh->server->windows, link) {
		if (!w->mapped || w->sh != sh || !shell_in_set(w) || x + ww > x1 + gap) continue;   /* the set shown (feature-workspaces) */
		put(D_TASKBAR, P_WIN, (struct wlr_box){ x, b.y + pad, ww, h }, w, -1);
		x += ww + gap;
	}
}

static void layout_topbar(struct pano_shell *sh, struct wlr_box b) {
	double u = b.height / 32.0;
	int pad = (int)lround(3 * u), h = b.height - 2 * pad;
	int px = text_px((struct wlr_box){ 0, 0, 0, h });
	put(D_TOPBAR, P_ACTIVITIES, (struct wlr_box){ b.x + pad * 3, b.y + pad, text_width("Activities", px) + 6 * pad, h }, NULL, -1);
	int cw = text_width("Wed 30 Sep  00:00", px) + 8 * pad;
	put(D_TOPBAR, P_CLOCK, (struct wlr_box){ b.x + (b.width - cw) / 2, b.y + pad, cw, h }, NULL, -1);
	int sw = h * 3;
	put(D_TOPBAR, P_SYSTEM, (struct wlr_box){ b.x + b.width - pad * 3 - sw, b.y + pad, sw, h }, NULL, -1);
	tray_and_clock(D_TOPBAR, b, pad, px, b.x + b.width - pad * 4 - sw);
}

static void layout_sidebar(struct pano_shell *sh, struct wlr_box b) {
	double u = b.width / 64.0;
	int pad = (int)lround(6 * u), s = b.width - 2 * pad, y = b.y + pad;
	const char *name, *exec, *icon;
	for (int i = 0; i < 16 && bars_launcher(i, &name, &exec, &icon) && y + s <= b.y + b.height - pad; i++, y += s + pad)
		put(D_SIDEBAR, P_LAUNCH, (struct wlr_box){ b.x + pad, y, s, s }, NULL, i);
	y += pad;
	struct pano_window *w;
	wl_list_for_each(w, &sh->server->windows, link) {
		if (!w->mapped || w->sh != sh || y + s > b.y + b.height - pad) continue;
		put(D_SIDEBAR, P_WIN, (struct wlr_box){ b.x + pad, y, s, s }, w, -1);
		y += s + pad;
	}
}

static void layout(struct pano_shell *sh) {
	nbtn = 0;
	if (on[D_TASKBAR]) layout_taskbar(sh, boxes[D_TASKBAR]);
	if (on[D_TOPBAR]) layout_topbar(sh, boxes[D_TOPBAR]);
	if (on[D_SIDEBAR]) layout_sidebar(sh, boxes[D_SIDEBAR]);
}

static struct wlr_box sb_of(struct pano_shell *sh) {
	struct wlr_box sb = { 0 };
	shell_box(sh, &sb);
	return sb;
}

static struct wlr_box square(struct wlr_box b, int pct) {
	int ic = (b.height < b.width ? b.height : b.width) * pct / 100;
	return (struct wlr_box){ b.x + (b.width - ic) / 2, b.y + (b.height - ic) / 2, ic, ic };
}

static void clock_text(char *out, size_t n, bool date) {
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(out, n, date ? "%a %e %b  %H:%M" : "%H:%M", &tm);
}

void dock_render(struct pano_shell *sh, struct wlr_render_pass *pass, double ox, double oy) {
	struct wlr_box sb;
	if (!shell_box(sh, &sb) || !dock_boxes(sh, sb)) return;
	layout(sh);
	double wu = sb.height / 1080.0;
	for (int k = 0; k < D_COUNT; k++) if (on[k]) ui_widget(pass, boxes[k], ox, oy, wu, dock_name[k], WK_PANEL, W_NORMAL);
	for (int i = 0; i < nbtn; i++) {
		struct button *k = &btn[i];
		const char *comp = dock_name[k->dock];
		struct wlr_box kb = k->box;
		int px = text_px(kb), ty = kb.y + (kb.height - px * 135 / 100) / 2;
		enum wstate st = pressed == i ? W_PRESSED : W_NORMAL;
		switch (k->part) {
		case P_START: {
			ui_widget(pass, kb, ox, oy, wu, comp, WK_BUTTON, st);
			int ic = kb.height * 70 / 100;
			ui_icon(pass, "start-here", "Start", (struct wlr_box){ kb.x + (kb.height - ic) / 2, kb.y + (kb.height - ic) / 2, ic, ic }, ox, oy, 1);
			ui_text(pass, "Start", px, wcolor(comp, WK_BUTTON, st, WP_FG), kb.x + kb.height, ty, ox, oy, kb.width - kb.height, false);
			break;
		}
		case P_ACTIVITIES: {
			enum wstate s = sh->in_overview ? W_ACTIVE : st;
			ui_widget(pass, kb, ox, oy, wu, comp, WK_BUTTON, s);
			ui_text(pass, "Activities", px, wcolor(comp, WK_BUTTON, s, WP_FG), kb.x + kb.width / 2, ty, ox, oy, kb.width, true);
			break;
		}
		case P_SYSTEM: {
			ui_widget(pass, kb, ox, oy, wu, comp, WK_BUTTON, bars_all() ? W_ACTIVE : st);
			int ic = kb.height * 60 / 100, x = kb.x + (kb.width - 3 * ic) / 2;
			static const char *const icons[3] = { "network-wired", "audio-volume-high", "system-shutdown" };
			static const char *const labels[3] = { "Network", "Volume", "Power" };
			for (int j = 0; j < 3; j++)
				ui_icon(pass, icons[j], labels[j], (struct wlr_box){ x + j * ic, kb.y + (kb.height - ic) / 2, ic * 85 / 100, ic * 85 / 100 }, ox, oy, 1);
			break;
		}
		case P_WIN: {
			bool active = k->win == sh->focus;
			enum wstate s = active ? W_ACTIVE : st;
			const char *ic = bars_app_icon(win_app_id(k->win));
			ui_widget(pass, kb, ox, oy, wu, comp, WK_BUTTON, s);
			if (k->dock == D_SIDEBAR) {
				ui_icon(pass, ic ? ic : "", win_label(k->win), square(kb, 70), ox, oy, k->win->minimized ? 0.6f : 1);
				/* a running app's dot, on the screen side */
				int d = kb.width / 12 + 1;
				bool west = boxes[D_SIDEBAR].x == sb.x;
				ui_rect(pass, (struct wlr_box){ west ? boxes[D_SIDEBAR].x + d / 2 : boxes[D_SIDEBAR].x + boxes[D_SIDEBAR].width - d - d / 2,
					kb.y + (kb.height - d) / 2, d, d }, ox, oy, wcolor(comp, WK_BUTTON, W_ACTIVE, WP_ACCENT));
				break;
			}
			int icw = kb.height * 70 / 100;
			ui_icon(pass, ic ? ic : "", win_label(k->win), (struct wlr_box){ kb.x + (kb.height - icw) / 2, kb.y + (kb.height - icw) / 2, icw, icw }, ox, oy, 1);
			ui_text(pass, win_label(k->win), px, wcolor(comp, WK_BUTTON, s, WP_FG), kb.x + kb.height, ty, ox, oy, kb.width - kb.height - kb.height / 6, false);
			break;
		}
		case P_LAUNCH: {
			const char *name, *exec, *icon;
			if (!bars_launcher(k->index, &name, &exec, &icon)) break;
			ui_widget(pass, kb, ox, oy, wu, comp, WK_BUTTON, st);
			ui_icon(pass, icon, name, square(kb, 70), ox, oy, 1);
			break;
		}
		case P_TRAY: {
			const char *icon, *label;
			bool att;
			notify_tray_item(k->index, &icon, &label, &att);
			if (att) ui_rect(pass, kb, ox, oy, wcolor(comp, WK_BUTTON, W_ACTIVE, WP_BG));
			ui_icon(pass, icon, label, square(kb, 70), ox, oy, 1);
			break;
		}
		case P_CLOCK: {
			char t[48];
			bool top = k->dock == D_TOPBAR;
			clock_text(t, sizeof(t), top);
			enum widget_kind wk = top ? WK_BUTTON : WK_FIELD;
			ui_widget(pass, kb, ox, oy, wu, comp, wk, st);
			ui_text(pass, t, px, wcolor(comp, wk, st, WP_FG), kb.x + kb.width / 2, ty, ox, oy, kb.width, true);
			break;
		}
		}
	}
}

static int hit(struct pano_server *server, double x, double y, struct pano_shell **on_sh) {
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		struct wlr_box sb;
		struct pano_shell *sh = &o->shell;
		if (!shell_box(sh, &sb) || !dock_boxes(sh, sb)) continue;
		bool in_any = false;
		for (int k = 0; k < D_COUNT; k++) {
			struct wlr_box b = boxes[k];
			if (on[k] && x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height) in_any = true;
		}
		if (!in_any) continue;
		*on_sh = sh;
		layout(sh);
		for (int i = 0; i < nbtn; i++) {
			struct wlr_box k = btn[i].box;
			if (x >= k.x && y >= k.y && x < k.x + k.width && y < k.y + k.height) return i;
		}
		return -2;   /* the strip itself */
	}
	return -1;
}

int dock_at(struct pano_server *server, double x, double y) {
	struct pano_shell *sh = NULL;
	int i = hit(server, x, y, &sh);
	if (i == -1) return 0;
	return i >= 0 && (btn[i].part == P_START || btn[i].part == P_CLOCK) ? 2 : 1;
}

bool dock_press(struct pano_server *server, double x, double y, bool secondary) {
	struct pano_shell *sh = NULL;
	int i = hit(server, x, y, &sh);
	if (i == -1) return false;
	if (i < 0) return true;
	struct button *k = &btn[i];
	switch (k->part) {
	case P_START:
		/* the start menu, when the theme asks for it; else the edge bars,
		 * which hold its parts (favourites, files, system) */
		if (theme_place("start_menu").container == CONT_POPUP) startmenu_toggle(server);
		else bars_show_all(server, !bars_all());
		break;
	case P_ACTIVITIES:
		shell_toggle_overview(server, NULL);
		break;
	case P_SYSTEM:
		bars_show_all(server, !bars_all());   /* the east bar holds quick settings and power */
		break;
	case P_LAUNCH: {
		const char *name, *exec, *icon;
		if (bars_launcher(k->index, &name, &exec, &icon)) launch(server, exec);
		break;
	}
	case P_WIN: {
		struct pano_window *w = k->win;
		bool front = w == sh->focus && w->visible && !w->minimized;
		if (front && !strcmp(theme_behaviour("taskbar_click_active"), "minimize")) shell_minimize(w);
		else {
			if (w->k == 0) w->k = 1;
			shell_restore(w);
			shell_focus(w);
			shell_arrange(server);
		}
		break;
	}
	case P_TRAY:
		notify_tray_activate(server, k->index, x, y, secondary);
		break;
	case P_CLOCK: {
		/* the calendar (clock_click: calendar), hanging from the clock */
		if (!strcmp(theme_behaviour("clock_click"), "calendar")) {
			bool top = boxes[k->dock].y == sb_of(sh).y;
			calendar_toggle(server, k->box.x + k->box.width / 2,
				top ? boxes[k->dock].y + boxes[k->dock].height : boxes[k->dock].y, top);
		}
		/* notifications live in the clock (Ubuntu: skin.notifications: in clock) */
		if (!strcmp(theme_place("notifications").host, "clock") && calendar_open()) notify_open(server, false);
		else if (!strcmp(theme_place("notifications").host, "clock") && strcmp(theme_behaviour("clock_click"), "calendar"))
			notify_open(server, false);
		break;
	}
	}
	pressed = i;
	server_schedule_frame(server);
	return true;
}

void dock_release(struct pano_server *server) {
	if (pressed < 0) return;
	pressed = -1;
	server_schedule_frame(server);
}
