/* Panorama: foreground priority (user 2026-11-27). The app in front gets
 * more CPU and disk time; apps out of sight get less. The work (systemd)
 * is in the panorama-prio helper; here we only say, once a second, which
 * process is front, visible or hidden, and only when that changes. */
#include <stdio.h>
#include <string.h>
#include <wlr/util/log.h>
#include "helper.h"
#include "panorama.h"

enum { HIDDEN = 1, VISIBLE, FRONT };
static const char *const names[] = { "", "hidden", "visible", "front" };

static struct helper *prio;
#define MAXP 128
static struct { int pid, level; } sent[MAXP];
static int nsent;

static void on_line(const char *line, void *data) {
	if (!strncmp(line, "set ", 4)) wlr_log(WLR_DEBUG, "prio: %s", line);
	else if (!strncmp(line, "memory ", 7)) wlr_log(WLR_INFO, "prio: %s", line);
}

static void on_state(bool up, void *data) {
	nsent = 0;   /* a new helper knows nothing: say it all again */
}

void prio_init(struct pano_server *server) {
	prio = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-prio", on_line, on_state, NULL);
}

static int level_of(struct pano_server *server, struct pano_window *w) {
	if (w->dialog) w = w->owner;
	if (!w || !w->mapped || !w->visible || w->frozen) return HIDDEN;
	if (w == server->shell->focus || (w->sh && w->sh->fullscreen == w)) return FRONT;
	return VISIBLE;
}

void prio_tick(struct pano_server *server) {
	if (!prio || !helper_up(prio)) return;
	int pids[MAXP], levels[MAXP], n = 0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (w->pid <= 1 || (!w->mapped && !w->dialog)) continue;
		int lv = level_of(server, w), i;
		for (i = 0; i < n && pids[i] != w->pid; i++) {}
		if (i == n) {
			if (n == MAXP) continue;
			pids[n] = w->pid; levels[n++] = lv;
		} else if (lv > levels[i]) {
			levels[i] = lv;   /* a process with several windows: its best */
		}
	}
	char line[64];
	for (int i = 0; i < n; i++) {
		int j;
		for (j = 0; j < nsent && sent[j].pid != pids[i]; j++) {}
		if (j < nsent && sent[j].level == levels[i]) continue;
		snprintf(line, sizeof(line), "prio %d %s", pids[i], names[levels[i]]);
		helper_send(prio, line);
	}
	for (int j = 0; j < nsent; j++) {
		int i;
		for (i = 0; i < n && pids[i] != sent[j].pid; i++) {}
		if (i == n) {
			snprintf(line, sizeof(line), "gone %d", sent[j].pid);
			helper_send(prio, line);
		}
	}
	for (int i = 0; i < n; i++) { sent[i].pid = pids[i]; sent[i].level = levels[i]; }
	nsent = n;
}
