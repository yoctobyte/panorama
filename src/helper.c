/* Panorama: helper processes. See helper.h. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wlr/util/log.h>
#include "helper.h"

struct helper {
	struct wl_event_loop *loop;
	char name[64], path[PATH_MAX];
	helper_line_fn on_line;
	helper_state_fn on_state;
	void *data;
	int fd;
	pid_t pid;
	struct wl_event_source *io, *restart;
	char buf[65536];
	size_t len;
	int backoff_ms;
	bool up;
};

static void find_path(struct helper *h) {
	char self[PATH_MAX];
	ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
	if (n > 0) {
		self[n] = 0;
		snprintf(h->path, sizeof(h->path), "%s/%s", dirname(self), h->name);
		if (access(h->path, X_OK) == 0) return;
	}
	snprintf(h->path, sizeof(h->path), "%s", h->name);   /* execvp searches PATH */
}

static void schedule_restart(struct helper *h);

static void down(struct helper *h) {
	if (h->io) wl_event_source_remove(h->io);
	h->io = NULL;
	if (h->fd >= 0) close(h->fd);
	h->fd = -1;
	if (h->pid > 0) {
		kill(h->pid, SIGKILL);
		waitpid(h->pid, NULL, 0);   /* it is gone at once: reap it */
	}
	h->pid = 0;
	h->len = 0;
	if (h->up) {
		h->up = false;
		wlr_log(WLR_ERROR, "helper %s went down; restart in %d ms", h->name, h->backoff_ms);
		if (h->on_state) h->on_state(false, h->data);
	}
	schedule_restart(h);
}

static int readable(int fd, uint32_t mask, void *data) {
	struct helper *h = data;
	if (mask & WL_EVENT_READABLE) {
		ssize_t n = read(fd, h->buf + h->len, sizeof(h->buf) - 1 - h->len);
		if (n > 0) {
			h->len += n;
			h->buf[h->len] = 0;
			char *start = h->buf, *nl;
			while ((nl = memchr(start, '\n', h->buf + h->len - start))) {
				*nl = 0;
				h->on_line(start, h->data);
				start = nl + 1;
			}
			h->len -= start - h->buf;
			memmove(h->buf, start, h->len);
			if (h->len == sizeof(h->buf) - 1) h->len = 0;   /* a runaway line: drop it */
			h->backoff_ms = 1000;   /* it works: next failure restarts quickly */
			return 0;
		}
		if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
	}
	down(h);
	return 0;
}

static bool launch(struct helper *h) {
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) return false;
	pid_t pid = fork();
	if (pid < 0) {
		close(sv[0]); close(sv[1]);
		return false;
	}
	if (pid == 0) {
		dup2(sv[1], 0);
		dup2(sv[1], 1);
		signal(SIGCHLD, SIG_DFL);
		execlp(h->path, h->name, (char *)NULL);
		_exit(127);
	}
	close(sv[1]);
	fcntl(sv[0], F_SETFL, O_NONBLOCK);
	h->fd = sv[0];
	h->pid = pid;
	h->io = wl_event_loop_add_fd(h->loop, h->fd, WL_EVENT_READABLE, readable, h);
	h->up = true;
	wlr_log(WLR_INFO, "helper %s started (pid %d)", h->name, pid);
	if (h->on_state) h->on_state(true, h->data);
	return true;
}

static int restart_cb(void *data) {
	struct helper *h = data;
	if (!launch(h)) schedule_restart(h);
	return 0;
}

static void schedule_restart(struct helper *h) {
	if (!h->restart) h->restart = wl_event_loop_add_timer(h->loop, restart_cb, h);
	wl_event_source_timer_update(h->restart, h->backoff_ms);
	h->backoff_ms = h->backoff_ms * 2 > 30000 ? 30000 : h->backoff_ms * 2;
}

struct helper *helper_start(struct wl_event_loop *loop, const char *name,
		helper_line_fn on_line, helper_state_fn on_state, void *data) {
	/* safe mode: no helpers; every user copes with NULL (the UI shows "-") */
	const char *safe = getenv("PANORAMA_SAFE");
	if (safe && *safe && strcmp(safe, "0") != 0) return NULL;
	struct helper *h = calloc(1, sizeof(*h));
	h->loop = loop;
	snprintf(h->name, sizeof(h->name), "%s", name);
	h->on_line = on_line;
	h->on_state = on_state;
	h->data = data;
	h->fd = -1;
	h->backoff_ms = 1000;
	find_path(h);
	/* first start from the event loop, so the caller has its pointer
	 * before any callback runs */
	h->restart = wl_event_loop_add_timer(h->loop, restart_cb, h);
	wl_event_source_timer_update(h->restart, 1);
	return h;
}

bool helper_send(struct helper *h, const char *line) {
	if (!h || !h->up || h->fd < 0) return false;
	size_t n = strlen(line);
	char buf[4096];
	if (n > sizeof(buf) - 2) return false;
	memcpy(buf, line, n);
	buf[n++] = '\n';
	/* MSG_NOSIGNAL: a dead helper must not kill us with SIGPIPE */
	if (send(h->fd, buf, n, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)n) return true;
	if (errno != EAGAIN) down(h);
	return false;
}

bool helper_up(struct helper *h) {
	return h && h->up;
}
