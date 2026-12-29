/* Panorama: the task overview and killer (IDEAS 76).
 *
 * Each window's process comes from its Wayland connection; its CPU and
 * memory are those of its whole process tree (foot -e top counts top),
 * measured every 2 s by the panorama-status helper. Every window is pinged; one that does not
 * answer is marked "not responding" and its close button kills it.
 * Shown on the tiles in the overview (MOD+Tab, scene 5). MOD+Q closes
 * politely; MOD+Shift+Q kills. */
#define _DEFAULT_SOURCE
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/util/log.h>
#include "tasks.h"
#include "bars.h"
#include "ui.h"
#include "system.h"

static struct pano_server *srv;
static uint64_t last_ms;

static struct wl_listener *ping_timeouts;

struct pinger { struct wl_listener timeout; struct pano_window *win; };

static void on_ping_timeout(struct wl_listener *listener, void *data) {
	struct pinger *p = wl_container_of(listener, p, timeout);
	if (!p->win->unresponsive) {
		wlr_log(WLR_INFO, "not responding: %s (pid %d)",
			win_app_id(p->win) ? win_app_id(p->win) : "?", p->win->pid);
	}
	p->win->unresponsive = true;
	p->win->ping_failed = true;
	server_schedule_frame(srv);
}

void tasks_init(struct pano_server *server) {
	srv = server;
	server->xdg_shell->ping_timeout = 4000;
	(void)ping_timeouts;
}

void tasks_window_new(struct pano_window *win) {
	win->pid = win_pid(win);
	struct pinger *p = calloc(1, sizeof(*p));
	p->win = win;
	p->timeout.notify = on_ping_timeout;
	wl_signal_add(win_ping_timeout_signal(win), &p->timeout);
	win->pinger = p;
}

void tasks_window_gone(struct pano_window *win) {
	struct pinger *p = win->pinger;
	if (!p) return;
	wl_list_remove(&p->timeout.link);
	free(p);
	win->pinger = NULL;
}

/* Every 2 s: ping each window, and ask the status helper for each app's
 * process tree (the /proc reading happens there, not here). */
void tasks_tick(struct pano_server *server) {
	uint64_t now = now_ms();
	if (now - last_ms < 2000) return;
	last_ms = now;
	char list[4096] = "";
	size_t len = 0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped) continue;
		if (win_ping_idle(w)) {
			/* the last ping is over: answered, unless it timed out */
			if (!w->ping_failed && w->unresponsive) {
				w->unresponsive = false;
				server_schedule_frame(server);
			}
			w->ping_failed = false;
			win_ping(w);
		}
		if (w->pid > 1 && len < sizeof(list) - 16) len += snprintf(list + len, sizeof(list) - len, " %d", w->pid);
	}
	if (len) system_ask_pids(list);
	if (tasks_show(server)) server_schedule_frame(server);
}

bool tasks_show(struct pano_server *server) {
	return server->shell->in_overview || server->shell->scene == SCENE_OVERVIEW;
}

const char *tasks_summary(struct pano_window *win) {
	static char s[96];
	if (win->unresponsive) snprintf(s, sizeof(s), "not responding");
	else if (win->pid > 1 && win->rss_mb > 0) snprintf(s, sizeof(s), "%.0f%% CPU  ·  %.0f MB", win->cpu, win->rss_mb);
	else s[0] = 0;
	return s;
}

static struct wlr_box close_box(struct pano_window *win, double u) {
	int sz = (int)lround(fmax(22 * u, fmin(40 * u, win->cur.h / 8)));
	return (struct wlr_box){ (int)lround(win->cur.x + win->cur.w) - sz - (int)lround(6 * u),
		(int)lround(win->cur.y) + (int)lround(6 * u), sz, sz };
}

void tasks_render(struct pano_server *server, struct wlr_render_pass *pass, struct pano_window *win,
		double ox, double oy, double u) {
	bool show = tasks_show(server);
	if (!show && !win->unresponsive) return;
	struct pano_rect r = win->cur;
	if (win->unresponsive) {
		ui_rect(pass, (struct wlr_box){ (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) },
			ox, oy, theme_color("tasks.unresponsive.overlay"));
	}
	/* a strip along the bottom: the app, its CPU and memory */
	int px = (int)lround(fmax(11 * u, fmin(20 * u, r.h / 12)));
	int sh = px * 2;
	struct wlr_box strip = { (int)lround(r.x), (int)lround(r.y + r.h) - sh, (int)lround(r.w), sh };
	ui_widget(pass, strip, ox, oy, u, "tasks", WK_PANEL, W_NORMAL);
	if (win->unresponsive) ui_rect(pass, strip, ox, oy, theme_color("tasks.panel.urgent.bg"));
	char line[160];
	const char *id = win_app_id(win) ? win_app_id(win) : "app";
	const char *dot = strrchr(id, '.'), *name = bars_app_name(win_app_id(win));
	snprintf(line, sizeof(line), "%s  ·  %s%s", name ? name : dot && dot[1] ? dot + 1 : id, tasks_summary(win),
		win->unresponsive ? "  ·  close kills it" : "");
	ui_text(pass, line, px, theme_color(win->unresponsive ? "tasks.urgent.fg" : "tasks.panel.fg"), strip.x + px / 2, strip.y + px / 3, ox, oy, strip.width - px, false);
	if (!show) return;
	/* the close button */
	struct wlr_box c = close_box(win, u);
	ui_widget(pass, c, ox, oy, u, "tasks", WK_BUTTON, win->unresponsive ? W_ACTIVE : W_NORMAL);
	ui_text(pass, "×", c.height * 65 / 100, theme_color("tasks.button.fg"), c.x + c.width / 2, c.y + c.height / 12, ox, oy, 0, true);
}

void tasks_close(struct pano_window *win, bool force) {
	if (!win) return;
	if (!force && !win->unresponsive) {
		shell_close(win);
		return;
	}
	if (win->pid > 1 && win->pid != getpid()) {
		wlr_log(WLR_INFO, "kill %d (%s)", win->pid, win_app_id(win) ? win_app_id(win) : "?");
		kill(win->pid, SIGKILL);
	}
}

bool tasks_click(struct pano_server *server, double x, double y) {
	if (!tasks_show(server)) return false;
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return false;
	double u = sb.height / 1080.0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped || !w->visible) continue;
		struct wlr_box c = close_box(w, u);
		if (x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height) {
			tasks_close(w, false);
			return true;
		}
	}
	return false;
}
