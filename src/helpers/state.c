/* panorama-state: where every window sits, for apps and scripts (IDEAS 89).
 *
 * Panorama tells apps they are full screen size and scales them into
 * tiles, so an app cannot see from its size whether it is in front, a
 * small tile or a quarter of a shared cell. Old window states ("minimized")
 * do not say it either. This helper answers, in plain text lines over a
 * Unix socket: nothing here depends on Wayland or X, so the same API works
 * on any backend Panorama runs on. A separate process (TECH: no monolith):
 * it reads what outside programs send.
 *
 * The compositor sends the whole state on stdin when it changes, ending
 * with "done":
 *   layout screen=WL-1 size=1920x1080 mode=auto level=optimal n=4 front_k=3 scene=custom
 *   win id=3 pid=123 app=foot screen=WL-1 state=front focus=1 tile=1270x714 area=44 buffer=1920x1080 cell=0,0,3 sub=0 render=full asleep=0
 * tile: its size on screen; buffer: the size it draws at (the canvas, 90)
 * state: front | tile | shared | hidden | maximized | fullscreen (no bars) | window (free layout)
 *
 * The socket is $PANORAMA_STATE (set for every app Panorama starts).
 * A client sends one line:
 *   watch self       its own windows: its pid, a process it started, or
 *                    the window it runs in (a shell in a terminal)
 *   watch pid <n>    the windows of that process and its children
 *   watch app <id>   the windows of that app id
 *   watch all        every window
 *   get [...]        as watch, but once: the lines, "done", then close
 * Then it gets the matching lines and "done"; while watching, after every
 * change, the lines that changed, "gone id=<n>" for a window that went
 * (or "gone screen=<name>"), and "done". The layout lines always come.
 * Theme (105): `theme generation=N<TAB>directory` goes to every watcher.
 * The directory is "builtin" for safe mode. A generation change means
 * reload, including edits of the same theme and inherited source files.
 *
 * Notifications (IDEAS 98): add "notes" to the request ("watch self notes",
 * "watch notes": notes only) for lines
 *   note id=7 urgency=1 time=<unix s> default=0|1 app=<id><TAB><summary><TAB><body>
 * and "gone note=<id>". On the same connection, later lines act on them:
 *   dismiss <id>     invoke <id> (its default action)     clear
 *
 * Icons (any watcher): `icon <px> <key>` asks the compositor to put an icon
 * in the icon cache (key: icon_key in icon_cache.h). `icons generation=N`
 * goes to every watcher; it changes when one an app asked for is there or
 * known missing: look in the cache again. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define MAXE 512
#define MAXC 64

struct ent { char key[64]; int pid; char app[128]; char line[1600]; };
static struct ent cur[MAXE], next[MAXE];
static int ncur, nnext;

enum { NONE, ALL, PID, APP, SELF, NOTES_ONLY };
static struct client {
	int fd, mode, pid;
	bool once, notes;
	char app[128];
	char in[256]; size_t nin;
} cl[MAXC];
static int ncl;
static const char *path;

static void field(const char *line, const char *name, char *out, size_t n) {
	out[0] = 0;
	size_t l = strlen(name);
	for (const char *p = line; (p = strstr(p, name)); p += l) {
		if ((p == line || p[-1] == ' ') && p[l] == '=') {
			p += l + 1;
			size_t k = strcspn(p, " ");
			if (k >= n) k = n - 1;
			memcpy(out, p, k);
			out[k] = 0;
			return;
		}
	}
}

static int parent_of(int pid) {
	char p[64], buf[512];
	snprintf(p, sizeof(p), "/proc/%d/stat", pid);
	FILE *f = fopen(p, "r");
	if (!f) return 0;
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	char *e = strrchr(buf, ')');   /* the name may hold spaces */
	int ppid = 0;
	if (e) sscanf(e + 2, "%*c %d", &ppid);
	return ppid;
}

/* pid, or a process pid started (apps run under sh -c and scopes) */
static bool from(int want, int pid) {
	for (int i = 0; i < 64 && pid > 1; i++, pid = parent_of(pid)) {
		if (pid == want) return true;
	}
	return false;
}

static bool match(const struct client *c, const struct ent *e) {
	if (!strncmp(e->key, "note ", 5)) return c->notes;
	if (strncmp(e->key, "win ", 4)) return true;   /* layout/theme lines: everyone */
	switch (c->mode) {
	case ALL: return true;
	case PID: return from(c->pid, e->pid);
	case APP: return !strcmp(c->app, e->app);
	case SELF: return from(c->pid, e->pid) || from(e->pid, c->pid);   /* or a shell in it */
	default: return false;
	}
}

static void drop(int i) {
	close(cl[i].fd);
	cl[i] = cl[--ncl];
}

/* false: the client is gone or too slow (its buffer is full): dropped */
static bool put(int i, const char *line) {
	char buf[1700];
	int n = snprintf(buf, sizeof(buf), "%s\n", line);
	if (send(cl[i].fd, buf, (size_t)n, MSG_NOSIGNAL | MSG_DONTWAIT) != n) {
		drop(i);
		return false;
	}
	return true;
}

static bool dump(int i) {
	for (int k = 0; k < ncur; k++) {
		if (match(&cl[i], &cur[k]) && !put(i, cur[k].line)) return false;
	}
	return put(i, "done");
}

static void gone_line(const struct ent *e, char *out, size_t n) {
	if (!strncmp(e->key, "win ", 4)) snprintf(out, n, "gone id=%s", e->key + 4);
	else if (!strncmp(e->key, "note ", 5)) snprintf(out, n, "gone note=%s", e->key + 5);
	else snprintf(out, n, "gone screen=%s", e->key + 7);
}

/* a new state from the compositor: tell each watcher what changed */
static void commit(void) {
	for (int i = 0; i < ncl; i++) {
		if (cl[i].mode == NONE) continue;
		bool sent = false, ok = true;
		for (int k = 0; k < nnext && ok; k++) {
			if (!match(&cl[i], &next[k])) continue;
			int j;
			for (j = 0; j < ncur && strcmp(cur[j].key, next[k].key); j++) {}
			if (j < ncur && !strcmp(cur[j].line, next[k].line)) continue;
			ok = put(i, next[k].line);
			sent = true;
		}
		for (int j = 0; j < ncur && ok; j++) {
			if (!match(&cl[i], &cur[j])) continue;
			int k;
			for (k = 0; k < nnext && strcmp(cur[j].key, next[k].key); k++) {}
			if (k < nnext) continue;
			char g[96];
			gone_line(&cur[j], g, sizeof(g));
			ok = put(i, g);
			sent = true;
		}
		if (!ok) { i--; continue; }   /* dropped: this slot holds another now */
		if (sent && !put(i, "done")) i--;
	}
	memcpy(cur, next, sizeof(cur[0]) * (size_t)nnext);
	ncur = nnext;
	nnext = 0;
}

static void from_compositor(char *line) {
	if (!strcmp(line, "done")) { commit(); return; }
	if (nnext == MAXE) return;
	struct ent *e = &next[nnext];
	char v[64];
	if (!strncmp(line, "win ", 4)) {
		field(line, "id", v, sizeof(v));
		snprintf(e->key, sizeof(e->key), "win %s", v);
		field(line, "pid", v, sizeof(v));
		e->pid = atoi(v);
		field(line, "app", e->app, sizeof(e->app));
	} else if (!strncmp(line, "note ", 5)) {
		field(line, "id", v, sizeof(v));
		snprintf(e->key, sizeof(e->key), "note %s", v);
		e->pid = 0;
		e->app[0] = 0;
	} else if (!strncmp(line, "icons ", 6)) {
		snprintf(e->key, sizeof(e->key), "icons");
		e->pid = 0;
		e->app[0] = 0;
	} else if (!strncmp(line, "keyboard ", 9)) {   /* feature-keyboard-layouts */
		snprintf(e->key, sizeof(e->key), "keyboard");
		e->pid = 0;
		e->app[0] = 0;
	} else if (!strncmp(line, "theme ", 6)) {
		snprintf(e->key, sizeof(e->key), "theme");
		e->pid = 0;
		e->app[0] = 0;
	} else if (!strncmp(line, "layout ", 7)) {
		field(line, "screen", v, sizeof(v));
		snprintf(e->key, sizeof(e->key), "layout %s", v);
		e->pid = 0;
		e->app[0] = 0;
	} else {
		return;
	}
	snprintf(e->line, sizeof(e->line), "%s", line);
	nnext++;
}

static void request(int i, char *line) {
	struct client *c = &cl[i];
	char verb[16] = "", what[16] = "", arg[128] = "";
	sscanf(line, "%15s %15s %127s", verb, what, arg);
	/* an icon an app wants in the cache: to the compositor */
	if (!strncmp(line, "icon ", 5) && strlen(line) < 300) {
		printf("%s\n", line);
		fflush(stdout);
		return;
	}
	/* pointer warp (NNT), and test input (the compositor obeys those only
	 * with PANORAMA_TEST_POINTER) */
	if (!strncmp(line, "pointer ", 8) && strlen(line) < 100) {
		printf("%s\n", line);
		fflush(stdout);
		return;
	}
	/* acting on notifications: to the compositor */
	if (!strcmp(verb, "dismiss") || !strcmp(verb, "invoke") || !strcmp(verb, "clear")) {
		unsigned id = 0;
		sscanf(line, "%*s %u", &id);
		printf("%s %u\n", verb, id);
		fflush(stdout);
		return;
	}
	bool once = !strcmp(verb, "get");
	/* "notes" anywhere: the notification lines too */
	c->notes = false;
	if (!strcmp(arg, "notes")) { c->notes = true; arg[0] = 0; }
	if (!strcmp(what, "notes")) {
		c->notes = true;
		c->mode = NOTES_ONLY;
		if (dump(i) && once) drop(i);
		return;
	}
	if (!once && strcmp(verb, "watch")) { put(i, "error unknown request"); return; }
	if (!what[0] || !strcmp(what, "all")) {
		c->mode = ALL;
	} else if (!strcmp(what, "self")) {
		struct ucred cr;
		socklen_t l = sizeof(cr);
		if (getsockopt(c->fd, SOL_SOCKET, SO_PEERCRED, &cr, &l) < 0) { put(i, "error no peer"); return; }
		c->mode = SELF;
		c->pid = cr.pid;
	} else if (!strcmp(what, "pid") && atoi(arg) > 0) {
		c->mode = PID;
		c->pid = atoi(arg);
	} else if (!strcmp(what, "app") && arg[0]) {
		c->mode = APP;
		snprintf(c->app, sizeof(c->app), "%s", arg);
	} else {
		put(i, "error watch self | pid <n> | app <id> | all");
		return;
	}
	if (dump(i) && once) drop(i);
}

static void cleanup(int sig) {
	(void)sig;
	unlink(path);
	_exit(0);
}

int main(void) {
	path = getenv("PANORAMA_STATE");
	if (!path || !*path) { fprintf(stderr, "panorama-state: no PANORAMA_STATE\n"); return 1; }
	signal(SIGPIPE, SIG_IGN);
	signal(SIGTERM, cleanup);
	int ls = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	if (ls < 0 || strlen(path) >= sizeof(a.sun_path)) return 1;
	strcpy(a.sun_path, path);
	unlink(path);   /* left over from a helper that died */
	if (bind(ls, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(ls, 16) < 0) {
		perror("panorama-state");
		return 1;
	}
	char in[65536];
	size_t nin = 0;
	for (;;) {
		struct pollfd pf[2 + MAXC];
		pf[0] = (struct pollfd){ .fd = 0, .events = POLLIN };
		pf[1] = (struct pollfd){ .fd = ls, .events = POLLIN };
		int nc = ncl;
		for (int i = 0; i < nc; i++) pf[2 + i] = (struct pollfd){ .fd = cl[i].fd, .events = POLLIN };
		if (poll(pf, (nfds_t)(2 + nc), -1) < 0) {
			if (errno == EINTR) continue;
			break;
		}
		if (pf[1].revents & POLLIN) {
			int fd = accept4(ls, NULL, NULL, SOCK_CLOEXEC);
			if (fd >= 0 && ncl < MAXC) cl[ncl++] = (struct client){ .fd = fd };
			else if (fd >= 0) close(fd);
		}
		/* clients, from the end: a drop moves the last one into its slot */
		for (int i = nc - 1; i >= 0; i--) {
			if (!pf[2 + i].revents) continue;
			struct client *c = &cl[i];
			ssize_t r = recv(c->fd, c->in + c->nin, sizeof(c->in) - 1 - c->nin, MSG_DONTWAIT);
			if (r <= 0) { drop(i); continue; }
			c->nin += (size_t)r;
			char *nl = memchr(c->in, '\n', c->nin);
			if (!nl && c->nin == sizeof(c->in) - 1) { drop(i); continue; }
			if (!nl) continue;
			*nl = 0;
			if (nl > c->in && nl[-1] == '\r') nl[-1] = 0;
			char req[256];
			snprintf(req, sizeof(req), "%s", c->in);
			c->nin = 0;   /* one request per connection is the protocol; more are read anew */
			request(i, req);
		}
		/* the compositor last: an update may drop clients, moving them */
		if (pf[0].revents) {
			ssize_t r = read(0, in + nin, sizeof(in) - 1 - nin);
			if (r <= 0) break;   /* the compositor is gone */
			nin += (size_t)r;
			char *s = in, *nl;
			while ((nl = memchr(s, '\n', nin - (size_t)(s - in)))) {
				*nl = 0;
				from_compositor(s);
				s = nl + 1;
			}
			nin -= (size_t)(s - in);
			memmove(in, s, nin);
			if (nin == sizeof(in) - 1) nin = 0;   /* a line too long: skip it */
		}
	}
	unlink(path);
	return 0;
}
