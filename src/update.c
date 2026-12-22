/* Panorama: update in place (IDEAS 100). MOD+U, or SIGUSR2 (tools/
 * panorama-update after a build): Panorama replaces itself by the build at
 * its own path and keeps the layout, so it can be developed while it is in
 * daily use.
 *
 *   1. The new build is tried first, headless (a few seconds): a build that
 *      does not start never takes the session down; a notice says so.
 *   2. The layout is saved: each screen's mode, level and grid, each app's
 *      command line, folder, cell, size, focus and full screen.
 *   3. The apps are asked to close. One that stays (it asks about unsaved
 *      work) stops the update: a notice says which; MOD+U again goes on.
 *   4. Panorama ends cleanly and exec()s the new build (same pid: the
 *      session watchdog keeps watching), which starts the apps again and
 *      puts each back where it was as its window comes.
 *
 * Wayland apps cannot outlive their compositor, so they restart: a shell
 * in a terminal starts fresh (tmux keeps its sessions). Keeping the apps
 * themselves alive needs the shell as a reloadable part of a core that
 * never restarts: decide-live-reload. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>
#include "panorama.h"
#include "update.h"

#define MAXR 64
static struct {
	char self[PATH_MAX];          /* the binary's path at start: the new build lands there */
	char **argv;
	char file[PATH_MAX];          /* the saved layout */
	/* trying the new build */
	pid_t test_pid;
	int test_fd;
	struct wl_event_source *test_src, *test_timer;
	/* closing the apps */
	struct wl_event_source *close_timer;
	bool closing, force;
	/* restoring */
	struct entry {
		char app[128], screen[64];
		int k, r, c, sub, ws;
		bool has_pos, focus, full, bare, has_free;
		struct pano_rect free;
		bool used;
	} pend[MAXR];
	int npend;
	uint64_t restore_ms;
} U = { .test_fd = -1 };

/* the app's command line, quoted for sh; false: not known */
bool proc_command(int pid, char *out, size_t n) {
	out[0] = 0;
	if (pid <= 0) return false;
	char p[64], buf[4096];
	snprintf(p, sizeof(p), "/proc/%d/cmdline", pid);
	int fd = open(p, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	ssize_t r = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (r <= 0) return false;
	buf[r] = 0;
	size_t k = 0;
	for (char *a = buf; a < buf + r && k + 4 < n; a += strlen(a) + 1) {
		if (k) out[k++] = ' ';
		out[k++] = '\'';
		for (char *c = a; *c && k + 6 < n; c++) {
			if (*c == '\'') { memcpy(out + k, "'\\''", 4); k += 4; } else out[k++] = *c;
		}
		out[k++] = '\'';
	}
	out[k] = 0;
	return k > 0;
}

static const char *screen_name(struct pano_shell *sh) {
	return sh && sh->output ? sh->output->wlr_output->name : "-";
}

/* ---- 2. saving ---- */

static int save(struct pano_server *server) {
	FILE *f = fopen(U.file, "w");
	if (!f) return -1;
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		struct pano_shell *sh = &o->shell;
		fprintf(f, "shell screen=%s mode=%d level=%d auto_n=%d fixed_n=%d centre=%d ws=%d\n", screen_name(sh),
			sh->free_mode ? 2 : sh->auto_mode ? 1 : 0, sh->auto_level, sh->grid.auto_n, sh->grid.fixed_n, sh->grid.centre, sh->ws);
	}
	int n = 0;
	struct pano_window *w;
	/* oldest first: they come back in the same order */
	wl_list_for_each_reverse(w, &server->windows, link) {
		if (!w->mapped) continue;
		const char *id = win_app_id(w);
		if (id && !strcmp(id, "panorama-notify")) continue;   /* comes back by itself with a notification */
		char cmd[4096], cwdp[64], cwd[PATH_MAX] = "";
		if (!proc_command(w->pid, cmd, sizeof(cmd))) { n++; continue; }
		snprintf(cwdp, sizeof(cwdp), "/proc/%d/cwd", w->pid);
		ssize_t l = readlink(cwdp, cwd, sizeof(cwd) - 1);
		cwd[l > 0 ? l : 0] = 0;
		struct pano_shell *sh = w->sh;
		char app[128];
		snprintf(app, sizeof(app), "%s", id && *id ? id : "-");
		for (char *p = app; *p; p++) if (*p == ' ' || *p == '\t') *p = '_';
		fprintf(f, "app id=%s screen=%s k=%d r=%d c=%d has_pos=%d sub=%d focus=%d full=%d bare=%d has_free=%d ws=%d free=%.0f,%.0f,%.0f,%.0f\t%s\t%s\n",
			app, screen_name(sh), w->k, w->r, w->c, w->has_pos, w->sub, sh && sh->focus == w,
			sh && sh->fullscreen == w, sh && sh->bare == w, w->has_free, w->ws,
			w->free.x, w->free.y, w->free.w, w->free.h, cwd, cmd);
	}
	fclose(f);
	return n;   /* apps whose command line could not be read */
}

/* ---- 4. going over ---- */

static void go(struct pano_server *server) {
	if (U.close_timer) { wl_event_source_remove(U.close_timer); U.close_timer = NULL; }
	U.closing = false;
	server->update_exec = true;
	wlr_log(WLR_INFO, "update: going over to %s", U.self);
	wl_display_terminate(server->wl_display);
}

void update_exec(struct pano_server *server) {
	if (!server->update_exec) return;
	setenv("PANORAMA_RESTORE", U.file, true);
	unsetenv("WAYLAND_DISPLAY");   /* ours, from before: the new one picks its own */
	execv(U.self, U.argv);
	wlr_log(WLR_ERROR, "update: could not start %s: %m", U.self);
}

/* ---- 3. closing the apps ---- */

static int mapped_count(struct pano_server *server, char *first, size_t n) {
	int k = 0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped && !w->dialog) continue;
		if (!k && first) snprintf(first, n, "%s", win_title(w) && *win_title(w) ? win_title(w) : win_app_id(w) ? win_app_id(w) : "an app");
		k++;
	}
	return k;
}

static int close_check(void *data) {
	struct pano_server *server = data;
	char first[128] = "";
	int left = mapped_count(server, first, sizeof(first));
	if (!left || U.force) { go(server); return 0; }
	if (now_ms() - U.restore_ms > 8000) {
		/* someone asks about unsaved work: the user decides */
		wl_event_source_remove(U.close_timer);
		U.close_timer = NULL;
		U.closing = false;
		notice(server, "Update waits: \"%s\" is still open%s. Answer it, or MOD+U again to go on", first,
			left > 1 ? " (and more)" : "");
		return 0;
	}
	wl_event_source_timer_update(U.close_timer, 200);
	return 0;
}

static void close_apps(struct pano_server *server) {
	int unknown = save(server);
	if (unknown < 0) { notice(server, "Update: cannot write %s", U.file); return; }
	notice(server, unknown ? "Updating: the apps close and come back (%d cannot)" : "Updating: the apps close and come back", unknown);
	struct pano_window *w, *tmp;
	wl_list_for_each_safe(w, tmp, &server->windows, link) if (w->mapped) win_close(w);
	U.closing = true;
	U.restore_ms = now_ms();
	U.close_timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), close_check, server);
	wl_event_source_timer_update(U.close_timer, 200);
}

/* ---- 1. trying the new build ---- */

static void test_done(struct pano_server *server, bool ok, const char *why) {
	if (U.test_src) { wl_event_source_remove(U.test_src); U.test_src = NULL; }
	if (U.test_timer) { wl_event_source_remove(U.test_timer); U.test_timer = NULL; }
	if (U.test_fd >= 0) { close(U.test_fd); U.test_fd = -1; }
	if (U.test_pid > 0) { kill(-U.test_pid, SIGKILL); waitpid(U.test_pid, NULL, 0); }
	U.test_pid = 0;
	if (!ok) {
		wlr_log(WLR_ERROR, "update: the new build failed its test: %s", why);
		notice(server, "Update stopped: the new build %s. Still on this one", why);
		return;
	}
	close_apps(server);
}

static int test_out(int fd, uint32_t mask, void *data) {
	struct pano_server *server = data;
	char buf[512];
	while (read(fd, buf, sizeof(buf)) > 0) {}   /* its log: not needed */
	if (!(mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR))) return 0;
	int st = 0;
	pid_t r = waitpid(U.test_pid, &st, 0);
	U.test_pid = 0;
	if (r > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) test_done(server, true, NULL);
	else {
		char why[64];
		if (r > 0 && WIFSIGNALED(st)) snprintf(why, sizeof(why), "crashed (signal %d)", WTERMSIG(st));
		else snprintf(why, sizeof(why), "did not start (status %d)", r > 0 ? WEXITSTATUS(st) : -1);
		test_done(server, false, why);
	}
	return 0;
}

static int test_timeout(void *data) {
	test_done(data, false, "hung at start");
	return 0;
}

void update_request(struct pano_server *server) {
	if (U.closing) { U.force = true; close_check(server); return; }   /* again: go on */
	if (U.test_pid > 0) return;
	if (server->safe) { notice(server, "No update in safe mode"); return; }
	if (!U.self[0] || access(U.self, X_OK) != 0) { notice(server, "Update: no build at %s", U.self); return; }
	U.force = false;
	notice(server, "Update: trying the new build...");
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) return;
	pid_t pid = fork();
	if (pid == 0) {
		setpgid(0, 0);
		dup2(p[1], 1);
		dup2(p[1], 2);
		/* headless, on the CPU, nothing of the session's: start, then end at once */
		setenv("WLR_BACKENDS", "headless", true);
		setenv("WLR_RENDERER", "pixman", true);
		setenv("PANORAMA_NO_HELP", "1", true);
		setenv("PANORAMA_NO_CLOCK", "1", true);
		unsetenv("PANORAMA_HEARTBEAT");
		unsetenv("PANORAMA_RESTORE");
		unsetenv("WAYLAND_DISPLAY");
		unsetenv("DISPLAY");
		execl(U.self, U.self, "-s", "kill $PANORAMA_PID", (char *)NULL);
		_exit(127);
	}
	close(p[1]);
	if (pid < 0) { close(p[0]); return; }
	U.test_pid = pid;
	U.test_fd = p[0];
	fcntl(U.test_fd, F_SETFL, O_NONBLOCK);
	struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
	U.test_src = wl_event_loop_add_fd(loop, U.test_fd, WL_EVENT_READABLE, test_out, server);
	U.test_timer = wl_event_loop_add_timer(loop, test_timeout, server);
	wl_event_source_timer_update(U.test_timer, 20000);
}

static int on_usr2(int sig, void *data) {
	update_request(data);
	return 0;
}

/* ---- restoring, in the new build ---- */

static void field(const char *line, const char *name, char *out, size_t n) {
	out[0] = 0;
	size_t l = strlen(name);
	for (const char *p = line; (p = strstr(p, name)); p += l) {
		if ((p == line || p[-1] == ' ') && p[l] == '=') {
			p += l + 1;
			size_t k = strcspn(p, " \t");
			if (k >= n) k = n - 1;
			memcpy(out, p, k);
			out[k] = 0;
			return;
		}
	}
}

static int ifield(const char *line, const char *name) {
	char v[32];
	field(line, name, v, sizeof(v));
	return atoi(v);
}

static struct pano_shell *shell_named(struct pano_server *server, const char *name) {
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) if (!strcmp(o->wlr_output->name, name)) return &o->shell;
	return NULL;
}

bool update_restoring(void) {
	return getenv("PANORAMA_RESTORE") != NULL;
}

void update_restore(struct pano_server *server) {
	const char *path = getenv("PANORAMA_RESTORE");
	if (!path) return;
	FILE *f = fopen(path, "r");
	unsetenv("PANORAMA_RESTORE");   /* not for the apps */
	if (!f) return;
	char line[8192];
	int apps = 0;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\n")] = 0;
		char screen[64];
		field(line, "screen", screen, sizeof(screen));
		if (!strncmp(line, "shell ", 6)) {
			struct pano_shell *sh = shell_named(server, screen);
			if (!sh) continue;
			struct pano_shell *keep = server->shell;
			server->shell = sh;
			sh->grid.auto_n = ifield(line, "auto_n");
			sh->grid.fixed_n = ifield(line, "fixed_n");
			sh->grid.centre = ifield(line, "centre");
			shell_set_layout(server, ifield(line, "mode"));
			sh->auto_level = ifield(line, "level");
			sh->ws = ifield(line, "ws");   /* the window set shown (feature-workspaces) */
			if (sh->ws < 0 || sh->ws > 3) sh->ws = 0;
			server->shell = keep;
		} else if (!strncmp(line, "app ", 4) && U.npend < MAXR) {
			char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
			if (!t2) continue;
			*t1 = *t2 = 0;
			const char *cwd = t1 + 1, *cmd = t2 + 1;
			struct entry *e = &U.pend[U.npend++];
			memset(e, 0, sizeof(*e));
			field(line, "id", e->app, sizeof(e->app));
			snprintf(e->screen, sizeof(e->screen), "%s", screen);
			e->k = ifield(line, "k"); e->r = ifield(line, "r"); e->c = ifield(line, "c");
			e->sub = ifield(line, "sub"); e->has_pos = ifield(line, "has_pos");
			e->focus = ifield(line, "focus"); e->full = ifield(line, "full"); e->bare = ifield(line, "bare");
			e->has_free = ifield(line, "has_free");
			e->ws = ifield(line, "ws");
			if (e->ws < 0 || e->ws > 3) e->ws = 0;
			char fr[96];
			field(line, "free", fr, sizeof(fr));
			sscanf(fr, "%lf,%lf,%lf,%lf", &e->free.x, &e->free.y, &e->free.w, &e->free.h);
			/* PANORAMA_SLOT: its window is known for sure when it comes */
			char full[8192 + PATH_MAX];
			snprintf(full, sizeof(full), "%s%s%sexport PANORAMA_SLOT=%d; exec %s",
				*cwd ? "cd '" : "", cwd, *cwd ? "' 2>/dev/null; " : "", U.npend - 1, cmd);
			spawn_app(full);
			apps++;
		}
	}
	fclose(f);
	unlink(path);
	U.restore_ms = now_ms();
	wlr_log(WLR_INFO, "update: back, %d apps coming", apps);
	notice(server, "Updated. %d apps coming back", apps);
}

/* the PANORAMA_SLOT its process got at the restart, or -1 */
static int slot_of(int pid) {
	char p[64], buf[16384];
	snprintf(p, sizeof(p), "/proc/%d/environ", pid);
	int fd = pid > 0 ? open(p, O_RDONLY | O_CLOEXEC) : -1;
	if (fd < 0) return -1;
	ssize_t r = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (r <= 0) return -1;
	buf[r] = 0;
	for (char *s = buf; s < buf + r; s += strlen(s) + 1)
		if (!strncmp(s, "PANORAMA_SLOT=", 14)) return atoi(s + 14);
	return -1;
}

/* a window came: one of ours from before? Put it back: by its slot, else
 * the first of its app still waiting */
bool update_place(struct pano_window *win) {
	if (!U.npend || now_ms() - U.restore_ms > 60000) return false;
	const char *id = win_app_id(win);
	int slot = slot_of(win->pid);
	for (int pass = 0; pass < 2; pass++)
	for (int i = 0; i < U.npend; i++) {
		struct entry *e = &U.pend[i];
		if (e->used || strcmp(e->app, id && *id ? id : "-")) continue;
		if (pass == 0 && i != slot) continue;
		e->used = true;
		struct pano_shell *sh = shell_named(win->server, e->screen);
		if (sh) win->sh = sh;
		else sh = win->sh;
		win->k = e->k > 0 ? e->k : 1;
		win->has_pos = e->has_pos; win->r = e->r; win->c = e->c;
		win->sub = e->sub;
		win->has_free = e->has_free; win->free = e->free;
		win->ws = e->ws;
		if (e->full) sh->fullscreen = win;
		if (e->bare) sh->bare = win;
		if (e->focus || (!sh->focus && shell_in_set(win))) shell_focus(win);
		sh->scene = SCENE_CUSTOM;
		shell_arrange(win->server);
		return true;
	}
	return false;
}

void update_init(struct pano_server *server, char **argv) {
	/* the path it was started by, links unresolved: an install that turns
	 * ".../current" to a new build is followed (tools/plexus-vt) */
	if (argv[0][0] == '/' && access(argv[0], X_OK) == 0) {
		snprintf(U.self, sizeof(U.self), "%s", argv[0]);
	} else {
		ssize_t n = readlink("/proc/self/exe", U.self, sizeof(U.self) - 1);
		U.self[n > 0 ? n : 0] = 0;
		/* rebuilt in place: the running one shows as "(deleted)" */
		char *del = strstr(U.self, " (deleted)");
		if (del) *del = 0;
	}
	U.argv = argv;
	const char *run = getenv("XDG_RUNTIME_DIR");
	snprintf(U.file, sizeof(U.file), "%s/panorama-restore-%d", run && *run ? run : "/tmp", (int)getpid());
	wl_event_loop_add_signal(wl_display_get_event_loop(server->wl_display), SIGUSR2, on_usr2, server);
}
