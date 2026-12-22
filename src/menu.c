/* Panorama: the window menu (IDEAS 93). A right click on a window that
 * does not have the focus opens Panorama's own menu for it, not the app's:
 * a tile out of focus takes no app input (a left click focuses it, or
 * swaps it into the big picture). Items: bring to front, duplicate, full
 * screen, in the free layout keep (or forget) its size and place (17, 21),
 * close (kill when it does not answer). Escape or a click elsewhere
 * closes the menu. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>
#include "panorama.h"
#include "menu.h"
#include "tasks.h"
#include "ui.h"
#include "canvas_wlr.h"
#include "widget.h"
#include "update.h"
#include "prefs.h"

enum item { FRONT, DUPLICATE, FULL, KEEP, CLOSE, NITEMS };

static struct {
	bool open;
	struct pano_window *win;
	double x, y;          /* top left, layout coordinates */
	int hover;            /* a row */
	int ids[NITEMS], n;   /* the rows: which items this window gets */
	char cmd[1024];       /* for duplicate: the app's own command line */
} M = { .hover = -1 };

static const char *label(int i) {
	switch (i) {
	case FRONT: return "Bring to front";
	case DUPLICATE: return "Duplicate";
	case FULL: return "Full screen";
	case KEEP: return M.win && prefs_pinned(win_app_id(M.win)) ? "Forget size and place" : "Keep size and place";
	case CLOSE: return M.win && M.win->unresponsive ? "Kill (not answering)" : "Close";
	}
	return "";
}

/* sizes follow the screen: 1 = a pixel at 1080 lines */
static double unit(struct pano_server *server) {
	struct wlr_box sb;
	return screen_box(server, &sb) ? sb.height / 1080.0 : 1;
}

static struct wlr_box item_box(struct pano_server *server, int i) {
	double u = unit(server);
	int w = (int)(260 * u), h = (int)(40 * u), title = (int)(34 * u);
	return (struct wlr_box){ (int)M.x, (int)M.y + title + i * h, w, h };
}

static struct wlr_box frame_box(struct pano_server *server) {
	double u = unit(server);
	struct wlr_box b = item_box(server, M.n - 1);
	return (struct wlr_box){ (int)M.x, (int)M.y, b.width, b.y + b.height - (int)M.y + (int)(8 * u) };
}

bool menu_open(void) { return M.open; }

void menu_show(struct pano_server *server, struct pano_window *win, double x, double y) {
	M.open = true;
	M.win = win;
	M.hover = -1;
	M.n = 0;
	for (int i = 0; i < NITEMS; i++)
		if (i != KEEP || (win->sh && win->sh->free_mode && win->has_free && win_app_id(win))) M.ids[M.n++] = i;
	proc_command(win->pid, M.cmd, sizeof(M.cmd));
	/* keep it on the screen */
	struct wlr_box sb;
	M.x = x; M.y = y;
	if (screen_box(server, &sb)) {
		struct wlr_box f = frame_box(server);
		if (M.x + f.width > sb.x + sb.width) M.x = sb.x + sb.width - f.width;
		if (M.y + f.height > sb.y + sb.height) M.y = sb.y + sb.height - f.height;
		if (M.x < sb.x) M.x = sb.x;
		if (M.y < sb.y) M.y = sb.y;
	}
	server_schedule_frame(server);
}

void menu_close(struct pano_server *server) {
	if (!M.open) return;
	M.open = false;
	M.win = NULL;
	server_schedule_frame(server);
}

void menu_window_gone(struct pano_server *server, struct pano_window *win) {
	if (M.open && M.win == win) menu_close(server);
}

static bool inside(struct wlr_box b, double x, double y) {
	return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}

bool menu_motion(struct pano_server *server, double x, double y) {
	if (!M.open) return false;
	int h = -1;
	for (int i = 0; i < M.n; i++) if (inside(item_box(server, i), x, y)) h = i;
	if (h != M.hover) { M.hover = h; server_schedule_frame(server); }
	return inside(frame_box(server), x, y);
}

static void run(struct pano_server *server, int i) {
	struct pano_window *w = M.win;
	menu_close(server);
	if (!w || !w->mapped) return;
	switch (i) {
	case FRONT: shell_promote(w); shell_focus(w); break;
	case DUPLICATE:
		if (M.cmd[0]) launch(server, M.cmd);
		else notice(server, "Cannot tell how this app was started");
		break;
	case FULL: shell_toggle_fullscreen(w); break;
	case KEEP: {
		struct wlr_box sb;
		bool on = !prefs_pinned(win_app_id(w));
		if (shell_box(w->sh, &sb)) prefs_pin(win_app_id(w), on, w->free, sb);
		notice(server, on ? "%s will open here, this big" : "%s: size and place forgotten", win_app_id(w));
		break;
	}
	case CLOSE: tasks_close(w, w->unresponsive); break;
	}
}

bool menu_click(struct pano_server *server, double x, double y) {
	if (!M.open) return false;
	for (int i = 0; i < M.n; i++) {
		if (inside(item_box(server, i), x, y)) { run(server, M.ids[i]); return true; }
	}
	menu_close(server);   /* a click elsewhere only closes it */
	return true;
}

bool menu_key(struct pano_server *server, uint32_t sym) {
	if (!M.open) return false;
	if (sym == XKB_KEY_Escape) menu_close(server);
	else if (sym == XKB_KEY_Down) M.hover = (M.hover + 1) % M.n;
	else if (sym == XKB_KEY_Up) M.hover = (M.hover + M.n - 1) % M.n;
	else if ((sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) && M.hover >= 0) run(server, M.ids[M.hover]);
	server_schedule_frame(server);
	return true;   /* the menu takes the keyboard while open */
}

void menu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!M.open || !M.win) return;
	/* drawn by the theme's widgets (105) */
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, unit(server));
	struct wlr_box f = frame_box(server);
	widget_panel(c, "menu", (struct cbox){ f.x, f.y, f.width, f.height });
	const char *t = win_title(M.win);
	if (!t || !*t) t = win_app_id(M.win);
	widget_title(c, "menu", (struct cbox){ f.x, f.y, f.width, f.height }, t ? t : "window");
	for (int i = 0; i < M.n; i++) {
		struct wlr_box b = item_box(server, i);
		int id = M.ids[i];
		bool off = id == DUPLICATE && !M.cmd[0];
		widget_item(c, "menu", (struct cbox){ b.x, b.y, b.width, b.height }, label(id),
			off ? W_DISABLED : i == M.hover ? W_HOVER : W_NORMAL, id == CLOSE);
	}
}
