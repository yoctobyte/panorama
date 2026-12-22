/* Panorama: the theme in the compositor (IDEAS 105): which one (the
 * setting, PANORAMA_THEME for tests), what it wishes for, and live reload:
 * an edit to theme.yaml shows at once (inotify), no restart, no build.
 * inotify sees nothing on 9p, NFS, sshfs and the like, so a light poll
 * (a stat of each theme file every 2 s) catches edits there too. */
#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <dirent.h>
#include <stdint.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wlr/util/log.h>
#include "panorama.h"
#include "config.h"
#include "theme.h"
#include "appearance.h"
#include "theme_live.h"
#include "a11y.h"
#include "text.h"

static struct {
	struct pano_server *server;
	int fd;
	struct wl_event_source *src, *settle, *poll;
	uint64_t print;  /* the theme files as last loaded (poll fallback) */
	char name[256];
	char told[64];   /* the theme whose wishes were noticed */
} L = { .fd = -1 };

static void log_issue(int level, const char *text, void *data) {
	wlr_log(level == THEME_ERROR ? WLR_ERROR : WLR_INFO, "theme: %s%s", level == THEME_WISH ? "wish: " : "", text);
}

static void watch(void) {
	if (L.fd < 0) return;
	/* a fresh inotify set each load (the chain may have changed) */
	close(L.fd);
	if (L.src) wl_event_source_remove(L.src);
	L.src = NULL;
	L.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (L.fd < 0) return;
	for (int i = 0; i < theme_source_count(); i++)
		inotify_add_watch(L.fd, theme_source(i), IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE | IN_DELETE);
}

static int readable(int fd, uint32_t mask, void *data);

#define POLL_MS 2000

static uint64_t mix(uint64_t h, uint64_t v) {
	h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
	return h;
}

/* a fingerprint of every file in the theme chain: name, inode, size, mtime */
static uint64_t fingerprint(void) {
	uint64_t h = 1469598103934665603ull;
	for (int i = 0; i < theme_source_count(); i++) {
		const char *dir = theme_source(i);
		DIR *d = opendir(dir);
		if (!d) { h = mix(h, 0xdead); continue; }
		struct dirent *e;
		while ((e = readdir(d))) {
			if (e->d_name[0] == '.') continue;
			struct stat st;
			char path[4096];
			snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
			uint64_t n = 0;
			for (const char *c = e->d_name; *c; c++) n = n * 131 + (unsigned char)*c;
			/* readdir's order is stable for an unchanged folder; sum, so it need not be */
			uint64_t f = mix(n, 0);
			if (stat(path, &st) == 0) {
				f = mix(f, (uint64_t)st.st_ino);
				f = mix(f, (uint64_t)st.st_size);
				f = mix(f, (uint64_t)st.st_mtim.tv_sec);
				f = mix(f, (uint64_t)st.st_mtim.tv_nsec);
			}
			h += f;
		}
		closedir(d);
	}
	return h;
}

static int polled(void *data) {
	if (theme_source_count() && fingerprint() != L.print)
		wl_event_source_timer_update(L.settle, 150);
	wl_event_source_timer_update(L.poll, POLL_MS);
	return 0;
}

static void load(void) {
	struct pano_server *server = L.server;
	theme_load(L.name);
	theme_issues(log_issue, NULL);
	text_set_font(theme_str("font.ui"), theme_dir());
	appearance_apply(server);
	wlr_log(WLR_INFO, "theme: %s (%s), %d wishes", theme_name(), *theme_dir() ? theme_dir() : "built-in", theme_wish_count());
	/* the apps Panorama starts read the same theme */
	if (*theme_dir()) setenv("PANORAMA_THEME_DIR", theme_dir(), 1);
	else unsetenv("PANORAMA_THEME_DIR");
	/* once per theme: say that it wants more than Panorama does */
	if (theme_wish_count() && strcmp(L.told, theme_name())) {
		snprintf(L.told, sizeof(L.told), "%s", theme_name());
		notice(server, "Theme %s: %d wishes Panorama cannot do yet (panorama-theme wants %s)",
			theme_name(), theme_wish_count(), theme_name());
	}
	L.print = fingerprint();
	watch();
	if (L.fd >= 0)
		L.src = wl_event_loop_add_fd(wl_display_get_event_loop(server->wl_display), L.fd, WL_EVENT_READABLE, readable, NULL);
	shell_arrange(server);
	state_changed(server);
	server_schedule_frame(server);
}

static int settled(void *data) {
	load();
	return 0;
}

static int readable(int fd, uint32_t mask, void *data) {
	char buf[4096];
	while (read(fd, buf, sizeof(buf)) > 0) {}
	/* editors write in steps: load once it is quiet */
	wl_event_source_timer_update(L.settle, 150);
	return 0;
}

void theme_start(struct pano_server *server) {
	L.server = server;
	const char *name = getenv("PANORAMA_THEME");
	if (!name || !*name) name = config_get(SET_THEME);
	/* GNOME's high contrast on, no theme chosen: the high-contrast one (111) */
	if (!(getenv("PANORAMA_THEME") && *getenv("PANORAMA_THEME")) && !config_given(SET_THEME) && a11y_high_contrast()) {
		name = "contrast";
		wlr_log(WLR_INFO, "theme: GNOME's high contrast is on: contrast");
	}
	if (server->safe) name = "builtin";   /* safe mode: today's look, nothing read */
	snprintf(L.name, sizeof(L.name), "%s", name && *name ? name : "panorama");
	L.settle = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), settled, NULL);
	/* PANORAMA_THEME_INOTIFY=0: poll only, as on a network filesystem (tests) */
	const char *in = getenv("PANORAMA_THEME_INOTIFY");
	L.fd = in && !strcmp(in, "0") ? -1 : inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	L.poll = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), polled, NULL);
	wl_event_source_timer_update(L.poll, POLL_MS);
	load();
}

void theme_switch(struct pano_server *server, const char *name) {
	snprintf(L.name, sizeof(L.name), "%s", name);
	load();
}
