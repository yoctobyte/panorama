/* Panorama: the client side of the panorama-status helper. See system.h. */
#define _GNU_SOURCE   /* pipe2 */
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "helper.h"
#include "system.h"
#include "config.h"

static struct pano_server *srv;
static struct helper *status;
static struct sys_status st;
static struct sys_monitor mon;
static bool mon_new;

bool tool_exists(const char *name) {
	const char *path = getenv("PATH");
	char buf[4096];
	snprintf(buf, sizeof(buf), "%s", path ? path : "/usr/bin:/bin");
	for (char *save = NULL, *d = strtok_r(buf, ":", &save); d; d = strtok_r(NULL, ":", &save)) {
		char p[1024];
		snprintf(p, sizeof(p), "%s/%s", d, name);
		if (access(p, X_OK) == 0) return true;
	}
	return false;
}

static void push(float *ring, float v) {
	ring[mon.head] = v;
}

static void on_line(const char *line, void *data) {
	int a, b, c;
	double x, y;
	char text[256];
	if (sscanf(line, "net %d %255[^\n]", &a, text) == 2) {
		st.net_ok = true; st.net_wifi = a;
		snprintf(st.net, sizeof(st.net), "%s", text);
	} else if (sscanf(line, "vol %d %d", &a, &b) == 2) {
		st.vol_ok = true; st.vol = a; st.muted = b;
	} else if (sscanf(line, "bright %d", &a) == 1) {
		st.bright_ok = true; st.bright = a;
	} else if (sscanf(line, "bat %d %31[^\n]", &a, text) >= 1) {
		st.bat_ok = true; st.bat = a;
		snprintf(st.bat_state, sizeof(st.bat_state), "%s", strchr(line + 4, ' ') ? strchr(line + 4, ' ') + 1 : "");
	} else if (sscanf(line, "power %d", &a) == 1) {
		st.can_power = a;
	} else if (sscanf(line, "cpu %lf", &x) == 1) {
		/* the cpu line opens a new second */
		mon.head = (mon.head + 1) % MON_N;
		if (mon.n < MON_N) mon.n++;
		push(mon.cpu, (float)x);
		/* carry the others until their line comes */
		int prevh = (mon.head + MON_N - 1) % MON_N;
		mon.mem[mon.head] = mon.mem[prevh]; mon.rx[mon.head] = 0; mon.tx[mon.head] = 0;
		mon.gpu[mon.head] = mon.gpu[prevh]; mon.vram[mon.head] = mon.vram[prevh];
		mon_new = true;
	} else if (sscanf(line, "mem %lf %lf", &x, &y) == 2) {
		mon.mem_used_mb = x; mon.mem_total_mb = y;
		push(mon.mem, y > 0 ? (float)(100 * x / y) : 0);
	} else if (sscanf(line, "netio %lf %lf", &x, &y) == 2) {
		push(mon.rx, (float)x); push(mon.tx, (float)y);
	} else if (sscanf(line, "gpu %d %d %d", &a, &b, &c) == 3) {
		mon.has_gpu = true;
		mon.vram_used_mb = b; mon.vram_total_mb = c;
		push(mon.gpu, (float)a); push(mon.vram, c > 0 ? (float)(100.0 * b / c) : 0);
	} else if (sscanf(line, "proc %d %lf %lf", &a, &x, &y) == 3) {
		struct pano_window *w;
		wl_list_for_each(w, &srv->windows, link) {
			if (w->pid == a) { w->cpu = x; w->rss_mb = y; }
		}
	}
}

static void on_state(bool up, void *data) {
	st = (struct sys_status){ .up = up };   /* down: every row hides until it is back */
	server_schedule_frame(srv);
}

void system_init(struct pano_server *server) {
	srv = server;
	status = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-status", on_line, on_state, NULL);
}

void system_get(struct sys_status *out) {
	*out = st;
}

const struct sys_monitor *system_monitor(void) {
	return &mon;
}

void system_ask_pids(const char *list) {
	char line[4096];
	snprintf(line, sizeof(line), "pids %s", list);
	helper_send(status, line);
}

/* panorama-power (97): what it prints on failure becomes a notice */
static struct { int fd; struct wl_event_source *src; char buf[256]; size_t n; } pw = { .fd = -1 };

static int power_out(int fd, uint32_t mask, void *data) {
	char in[128];
	ssize_t r = mask & WL_EVENT_READABLE ? read(fd, in, sizeof(in)) : 0;
	if (r > 0) {
		size_t k = (size_t)r < sizeof(pw.buf) - 1 - pw.n ? (size_t)r : sizeof(pw.buf) - 1 - pw.n;
		memcpy(pw.buf + pw.n, in, k);
		pw.n += k;
		if (pw.n < sizeof(pw.buf) - 1) return 0;
	}
	pw.buf[pw.n] = 0;
	pw.buf[strcspn(pw.buf, "\n")] = 0;
	if (pw.buf[0]) notice(srv, "%s", pw.buf);
	wl_event_source_remove(pw.src);
	close(pw.fd);
	pw.fd = -1;
	pw.src = NULL;
	return 0;
}

static void power(const char *what) {
	char path[PATH_MAX], cmd[PATH_MAX + 64];
	if (pw.fd >= 0) return;   /* one at a time */
	if (!own_app_path("panorama-power", path, sizeof(path))) { notice(srv, "panorama-power is not installed"); return; }
	snprintf(cmd, sizeof(cmd), "'%s' %s", path, what);
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) return;
	pid_t pid = fork();
	if (pid == 0) {   /* a double fork: init reaps it */
		setsid();
		if (fork() == 0) {
			dup2(p[1], 1);
			dup2(p[1], 2);
			execl("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	close(p[1]);
	if (pid < 0) { close(p[0]); return; }
	waitpid(pid, NULL, 0);
	pw.fd = p[0];
	pw.n = 0;
	pw.src = wl_event_loop_add_fd(wl_display_get_event_loop(srv->wl_display), pw.fd,
		WL_EVENT_READABLE | WL_EVENT_HANGUP, power_out, NULL);
}

void system_action(enum sys_action a, int arg) {
	char cmd[256];
	switch (a) {
	case SYS_VOLUME_SET:
		snprintf(cmd, sizeof(cmd), "wpctl set-volume -l 1.5 @DEFAULT_AUDIO_SINK@ %d%%", arg < 0 ? 0 : arg);
		spawn(cmd);
		st.vol = arg;
		break;
	case SYS_VOLUME_STEP:
		snprintf(cmd, sizeof(cmd), "wpctl set-volume -l 1.5 @DEFAULT_AUDIO_SINK@ %d%%%c", abs(arg), arg < 0 ? '-' : '+');
		spawn(cmd);
		st.vol = st.vol + arg < 0 ? 0 : st.vol + arg > 150 ? 150 : st.vol + arg;
		break;
	case SYS_MUTE:
		spawn("wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle");
		st.muted = !st.muted;
		break;
	case SYS_BRIGHT_SET:
		snprintf(cmd, sizeof(cmd), "brightnessctl -q -c backlight set %d%%", arg < 1 ? 1 : arg);
		spawn(cmd);
		st.bright = arg;
		break;
	case SYS_BRIGHT_STEP:
		snprintf(cmd, sizeof(cmd), "brightnessctl -q -c backlight set %d%%%c", abs(arg), arg < 0 ? '-' : '+');
		spawn(cmd);
		st.bright = st.bright + arg < 1 ? 1 : st.bright + arg > 100 ? 100 : st.bright + arg;
		break;
	case SYS_NET_SETTINGS: config_run(SET_NETWORK); break;
	case SYS_AUDIO_SETTINGS: config_run(SET_AUDIO); break;
	case SYS_SUSPEND: power("suspend"); break;
	case SYS_REBOOT: power("reboot"); break;
	case SYS_POWEROFF: power("poweroff"); break;
	case SYS_HIBERNATE: power("hibernate"); break;
	}
	helper_send(status, "refresh");   /* the helper confirms soon */
}
