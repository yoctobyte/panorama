/* Panorama: the start menu (IDEAS 105; skin.start_menu: popup south left).
 * A popup over the taskbar's Start button with the start menu's parts:
 * favourites (the launchers), files (the home folder, search), system
 * (settings, log out, restart, shut down; the power rows ask "Sure?"
 * first). Opened by Start, or by the modifier pressed alone
 * (behaviour.mod_tap: start_menu). Styled as the `start_menu` place
 * (start_menu.panel.*, start_menu.row.*, start_menu.separator.*). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xkbcommon/xkbcommon.h>
#include "bars.h"
#include "canvas_wlr.h"
#include "config.h"
#include "dock.h"
#include "panorama.h"
#include "search.h"
#include "startmenu.h"
#include "system.h"
#include "lock.h"
#include "theme.h"
#include "widget.h"

enum kind { K_LAUNCH, K_FILES, K_SEARCH, K_SETTINGS, K_LOGOUT, K_REBOOT, K_POWEROFF, K_SUSPEND, K_HIBERNATE, K_LOCK, K_SWITCH, K_SEP };
struct row { enum kind kind; char label[64]; char icon[256]; char cmd[256]; };

#define MAXR 32
static struct {
	bool open;
	struct row rows[MAXR];
	int n, hover;
	int x, y, w;           /* bottom left anchor (layout), width; down: top left */
	bool down;             /* the power popup (the top right corner): hangs down */
	int confirm;           /* a power row that asked "Sure?" (index + 1) */
	uint64_t confirm_ms;
} S = { .hover = -1 };

static uint64_t ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static double unit(struct pano_server *server) {
	struct wlr_box sb;
	return screen_box(server, &sb) ? sb.height / 1080.0 : 1;
}

static void add(enum kind k, const char *label, const char *icon, const char *cmd) {
	if (S.n >= MAXR) return;
	struct row *r = &S.rows[S.n++];
	r->kind = k;
	snprintf(r->label, sizeof(r->label), "%s", label ? label : "");
	snprintf(r->icon, sizeof(r->icon), "%s", icon ? icon : "");
	snprintf(r->cmd, sizeof(r->cmd), "%s", cmd ? cmd : "");
}

static void build(void) {
	S.n = 0;
	const char *name, *exec, *icon;
	for (int i = 0; i < 16 && bars_launcher(i, &name, &exec, &icon); i++) add(K_LAUNCH, name, icon, exec);
	add(K_SEP, NULL, NULL, NULL);
	add(K_FILES, "Files", "folder", NULL);
	add(K_SEARCH, "Find...", "system-search", NULL);
	add(K_SETTINGS, "Settings", "preferences-system", NULL);
	add(K_SEP, NULL, NULL, NULL);
	struct sys_status ss;
	system_get(&ss);
	if (lock_available()) add(K_LOCK, "Lock", "system-lock-screen", NULL);
	if (lock_available() && lock_switch_cmd()) add(K_SWITCH, "Switch user", "system-switch-user", NULL);
	add(K_LOGOUT, "Log out", "system-log-out", NULL);
	if (ss.can_power & 2) add(K_REBOOT, "Restart", "system-reboot", NULL);
	if (ss.can_power & 1) add(K_POWEROFF, "Shut down", "system-shutdown", NULL);
}

/* the top right corner (feature-corners): only the power rows */
static void build_power(void) {
	S.n = 0;
	struct sys_status ss;
	system_get(&ss);
	if (ss.can_power & 4) add(K_SUSPEND, "Suspend", "system-suspend", NULL);
	if (ss.can_power & 8) add(K_HIBERNATE, "Hibernate", "system-hibernate", NULL);
	if (ss.can_power & 2) add(K_REBOOT, "Restart", "system-reboot", NULL);
	if (ss.can_power & 1) add(K_POWEROFF, "Shut down", "system-shutdown", NULL);
	if (S.n) add(K_SEP, NULL, NULL, NULL);
	if (lock_available()) add(K_LOCK, "Lock", "system-lock-screen", NULL);
	if (lock_available() && lock_switch_cmd()) add(K_SWITCH, "Switch user", "system-switch-user", NULL);
	add(K_LOGOUT, "Log out", "system-log-out", NULL);
}

static int row_h(struct pano_server *server, int i) {
	double u = unit(server);
	return (int)(S.rows[i].kind == K_SEP ? 10 * u : 36 * u);
}

static struct wlr_box frame_box(struct pano_server *server) {
	double u = unit(server);
	int h = (int)(8 * u);
	for (int i = 0; i < S.n; i++) h += row_h(server, i);
	return (struct wlr_box){ S.x, S.down ? S.y : S.y - h, S.w, h };
}

static struct wlr_box row_box(struct pano_server *server, int i) {
	struct wlr_box f = frame_box(server);
	double u = unit(server);
	int y = f.y + (int)(4 * u);
	for (int k = 0; k < i; k++) y += row_h(server, k);
	return (struct wlr_box){ f.x + (int)(4 * u), y, f.width - (int)(8 * u), row_h(server, i) };
}

bool startmenu_open(void) { return S.open; }

void startmenu_show(struct pano_server *server, int x, int y) {
	build();
	S.down = false;
	S.open = true;
	S.hover = -1;
	S.confirm = 0;
	S.x = x;
	S.y = y;
	S.w = (int)(260 * unit(server));
	server_schedule_frame(server);
}

void startmenu_toggle(struct pano_server *server) {
	if (S.open) { startmenu_close(server); return; }
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return;
	int bottom = sb.y + sb.height;
	struct wlr_box wb;
	if (dock_work_box(server->shell, sb, &wb)) bottom = wb.y + wb.height;   /* over the taskbar */
	startmenu_show(server, sb.x, bottom);
}

void startmenu_power(struct pano_server *server, int right, int top) {
	if (S.open && S.down) { startmenu_close(server); return; }
	build_power();
	S.down = true;
	S.open = true;
	S.hover = -1;
	S.confirm = 0;
	S.w = (int)(220 * unit(server));
	S.x = right - S.w;
	S.y = top;
	server_schedule_frame(server);
}

void startmenu_close(struct pano_server *server) {
	if (!S.open) return;
	S.open = false;
	server_schedule_frame(server);
}

static bool inside(struct wlr_box b, double x, double y) {
	return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}

bool startmenu_motion(struct pano_server *server, double x, double y) {
	if (!S.open) return false;
	int h = -1;
	for (int i = 0; i < S.n; i++) if (S.rows[i].kind != K_SEP && inside(row_box(server, i), x, y)) h = i;
	if (h != S.hover) { S.hover = h; server_schedule_frame(server); }
	return inside(frame_box(server), x, y);
}

static void run(struct pano_server *server, int i) {
	struct row *r = &S.rows[i];
	if (r->kind == K_SEP) return;
	bool power = r->kind == K_LOGOUT || r->kind == K_REBOOT || r->kind == K_POWEROFF || r->kind == K_HIBERNATE;
	if (power && !(S.confirm == i + 1 && ms() - S.confirm_ms < 4000)) {
		S.confirm = i + 1;   /* first click: "Sure?" */
		S.confirm_ms = ms();
		server_schedule_frame(server);
		return;
	}
	startmenu_close(server);
	switch (r->kind) {
	case K_LAUNCH: launch(server, r->cmd); break;
	case K_FILES: {
		char cmd[1024];
		const char *home = getenv("HOME");
		config_open_cmd(home ? home : "/", cmd, sizeof(cmd));
		launch(server, cmd);
		break;
	}
	case K_SEARCH: search_toggle(server); break;
	case K_SETTINGS: shell_toggle_tile(server, TILE_SETTINGS); break;
	case K_LOGOUT: wl_display_terminate(server->wl_display); break;
	case K_REBOOT: system_action(SYS_REBOOT, 0); break;
	case K_POWEROFF: system_action(SYS_POWEROFF, 0); break;
	case K_SUSPEND: system_action(SYS_SUSPEND, 0); break;
	case K_LOCK: lock_start(server, NULL); break;
	case K_SWITCH: lock_switch_user(server); break;
	case K_HIBERNATE: system_action(SYS_HIBERNATE, 0); break;
	case K_SEP: break;
	}
}

bool startmenu_click(struct pano_server *server, double x, double y) {
	if (!S.open) return false;
	for (int i = 0; i < S.n; i++)
		if (S.rows[i].kind != K_SEP && inside(row_box(server, i), x, y)) { run(server, i); return true; }
	startmenu_close(server);
	/* a click elsewhere only closes it; on the taskbar's other buttons it goes on */
	return dock_at(server, x, y) != 1;
}

bool startmenu_key(struct pano_server *server, uint32_t sym) {
	if (!S.open) return false;
	int step = sym == XKB_KEY_Down ? 1 : sym == XKB_KEY_Up ? -1 : 0;
	if (sym == XKB_KEY_Escape) startmenu_close(server);
	else if (step) {
		int h = S.hover;
		for (int k = 0; k < S.n; k++) {
			h = (h + step + S.n) % S.n;
			if (S.rows[h].kind != K_SEP) break;
		}
		S.hover = h;
	} else if ((sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) && S.hover >= 0) run(server, S.hover);
	server_schedule_frame(server);
	return true;
}

void startmenu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!S.open) return;
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, unit(server));
	struct wlr_box f = frame_box(server);
	widget_panel(c, "start_menu", (struct cbox){ f.x, f.y, f.width, f.height });
	bool asking = S.confirm && ms() - S.confirm_ms < 4000;
	for (int i = 0; i < S.n; i++) {
		struct wlr_box b = row_box(server, i);
		struct cbox cb = { b.x, b.y, b.width, b.height };
		struct row *r = &S.rows[i];
		if (r->kind == K_SEP) { widget_separator(c, "start_menu", cb); continue; }
		char label[96];
		if (asking && S.confirm == i + 1) snprintf(label, sizeof(label), "%s: sure?", r->label);
		else snprintf(label, sizeof(label), "%s", r->label);
		widget_row(c, "start_menu", cb, r->icon[0] ? r->icon : NULL, label, NULL, i == S.hover ? W_HOVER : W_NORMAL);
	}
}
