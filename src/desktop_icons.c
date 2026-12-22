/* Panorama: icons on the desktop (behaviour.desktop_icons: files; Win95).
 * Home first, then the files in the XDG desktop folder (XDG_DESKTOP_DIR in
 * user-dirs.dirs, else ~/Desktop), in columns from the work area's top
 * left. A click selects, a double click opens (config_open_cmd). Windows
 * cover them. Styled as the desktop place's tile widget (desktop.tile.fg,
 * desktop.tile.active.bg, icon_size, text_size). */
#define _GNU_SOURCE
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "canvas_wlr.h"
#include "config.h"
#include "desktop_icons.h"
#include "dock.h"
#include "panorama.h"
#include "theme.h"
#include "widget.h"

#define MAXI 48
struct icon { char label[128]; char path[PATH_MAX]; char icon[64]; };
static struct icon items[MAXI];
static int nitems;
static time_t scanned;
static int selected = -1, last_click = -1;
static uint32_t last_ms;

bool desktop_icons_on(void) {
	return !strcmp(theme_behaviour("desktop_icons"), "files");
}

static void desktop_dir(char *out, size_t n) {
	const char *home = getenv("HOME");
	if (!home) home = "/";
	snprintf(out, n, "%s/Desktop", home);
	const char *cfg = getenv("XDG_CONFIG_HOME");
	char p[PATH_MAX];
	if (cfg && *cfg) snprintf(p, sizeof(p), "%s/user-dirs.dirs", cfg);
	else snprintf(p, sizeof(p), "%s/.config/user-dirs.dirs", home);
	FILE *f = fopen(p, "r");
	if (!f) return;
	char line[PATH_MAX];
	while (fgets(line, sizeof(line), f)) {
		char *v;
		if (strncmp(line, "XDG_DESKTOP_DIR=\"", 17)) continue;
		v = line + 17;
		char *end = strchr(v, '"');
		if (!end) break;
		*end = 0;
		if (!strncmp(v, "$HOME", 5)) snprintf(out, n, "%s%s", home, v + 5);
		else if (v[0] == '/') snprintf(out, n, "%s", v);
		break;
	}
	fclose(f);
}

static void add(const char *label, const char *path, const char *icon) {
	if (nitems >= MAXI) return;
	struct icon *i = &items[nitems++];
	snprintf(i->label, sizeof(i->label), "%s", label);
	snprintf(i->path, sizeof(i->path), "%s", path);
	snprintf(i->icon, sizeof(i->icon), "%s", icon);
}

/* read again at most every 3 seconds */
static void scan(void) {
	time_t now = time(NULL);
	if (scanned && now - scanned < 3) return;
	scanned = now;
	nitems = 0;
	const char *home = getenv("HOME");
	add("Home", home ? home : "/", "user-home");
	char dir[PATH_MAX];
	desktop_dir(dir, sizeof(dir));
	struct dirent **list = NULL;
	int n = scandir(dir, &list, NULL, alphasort);
	for (int k = 0; k < n; k++) {
		const char *name = list[k]->d_name;
		if (name[0] != '.') {
			char p[PATH_MAX];
			snprintf(p, sizeof(p), "%s/%s", dir, name);
			struct stat st;
			bool is_dir = stat(p, &st) == 0 && S_ISDIR(st.st_mode);
			add(name, p, is_dir ? "folder" : "text-x-generic");
		}
		free(list[k]);
	}
	free(list);
	if (selected >= nitems) selected = -1;
}

static double unit(struct wlr_box sb) { return sb.height / 1080.0; }

/* the place of icon i: columns from the work area's top left */
static struct wlr_box cell(struct pano_shell *sh, int i) {
	struct wlr_box sb, wb;
	shell_box(sh, &sb);
	dock_work_box(sh, sb, &wb);
	double u = unit(sb);
	int w = (int)(96 * u), h = (int)(88 * u), m = (int)(8 * u);
	int rows = (wb.height - m) / h;
	if (rows < 1) rows = 1;
	return (struct wlr_box){ wb.x + m + (i / rows) * w, wb.y + m + (i % rows) * h, w - m, h - m };
}

void desktop_icons_render(struct pano_shell *sh, struct wlr_render_pass *pass, double ox, double oy) {
	struct wlr_box sb;
	if (!desktop_icons_on() || !shell_box(sh, &sb)) return;
	scan();
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, unit(sb));
	for (int i = 0; i < nitems; i++) {
		struct wlr_box b = cell(sh, i);
		widget_tile(c, "desktop", (struct cbox){ b.x, b.y, b.width, b.height }, items[i].icon, items[i].label,
			i == selected && sh == sh->server->shell ? W_ACTIVE : W_NORMAL);
	}
}

bool desktop_icons_click(struct pano_server *server, double x, double y, uint32_t ms) {
	if (!desktop_icons_on()) return false;
	struct pano_shell *sh = server->shell;
	scan();
	int hit = -1;
	for (int i = 0; i < nitems && hit < 0; i++) {
		struct wlr_box b = cell(sh, i);
		if (x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height) hit = i;
	}
	if (hit != selected) server_schedule_frame(server);
	selected = hit;
	if (hit < 0) { last_click = -1; return false; }   /* the bare desktop: as before */
	if (last_click == hit && ms - last_ms < 450) {
		char cmd[PATH_MAX + 64];
		config_open_cmd(items[hit].path, cmd, sizeof(cmd));
		launch(server, cmd);
		last_click = -1;
	} else {
		last_click = hit;
		last_ms = ms;
	}
	return true;
}
