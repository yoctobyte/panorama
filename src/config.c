/* Panorama: settings. See config.h. */
#define _DEFAULT_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <wlr/util/log.h>
#include "config.h"
#include "system.h"
#include "ui.h"
#include "widget.h"
#include "theme.h"
#include "theme_live.h"

struct def {
	const char *key, *label;
	const char *const *options;   /* first that is installed is the default */
	bool check_tool;              /* options are commands: only installed ones count */
};

static const char *const terminals[] = { "foot", "kitty", "alacritty", "wezterm", "gnome-terminal --", "ptyxis --", "konsole -e", "xterm -e", NULL };
static const char *const openers[] = { "xdg-open", "nautilus", "thunar", "dolphin", "pcmanfm", "nemo", NULL };
static const char *const net_apps[] = { "nm-connection-editor", "gnome-control-center network", "plasma-open-settings kcm_networkmanagement", NULL };
static const char *const audio_apps[] = { "pavucontrol", "gnome-control-center sound", "pwvucontrol", "helvum", NULL };
static const char *const monitor_apps[] = { "gnome-system-monitor", "plasma-systemmonitor", "btop", "htop", "top", NULL };
static const char *const renders[] = { "full", "tile", "slow", "snapshot", NULL };
static const char *const yesno[] = { "yes", "no", NULL };
static const char *const unpacks[] = { "smart", "repack", "grow", NULL };
static const char *const layouts[] = { "auto", "grid", "free", NULL };   /* auto first: the default */
/* themes (105): the shipped ones; any folder name in ~/.config/panorama/themes works too */
static const char *const themes[] = { "panorama", "win95", "ubuntu", "contrast", NULL };
static const char *const levels[] = { "optimal", "everything", "compact", NULL };
/* the owner's open questions (decide-several-big-blocks, decide-children-
 * memory): today's behaviour first, the other answers ready */
static const char *const bigblocks[] = { "one", "marked", NULL };
static const char *const childrens[] = { "shared", "per_window", "per_window_app", NULL };
static const char *const offon[] = { "off", "on", NULL };   /* off first: the default */
static const char *const canvases[] = { "1080p", "900p", "720p", "screen", "front", NULL };   /* 1080p first: the default */

static const struct def defs[SET_COUNT] = {
	[SET_TERMINAL] = { "terminal", "Terminal", terminals, true },
	[SET_FILES] = { "files", "Open files with", openers, true },
	[SET_NETWORK] = { "network_app", "Network settings", net_apps, true },
	[SET_AUDIO] = { "audio_app", "Audio settings", audio_apps, true },
	[SET_MONITOR] = { "monitor_app", "Task manager app", monitor_apps, true },
	[SET_RENDER] = { "render", "Small tiles render", renders, false },
	[SET_HELP_START] = { "help_at_start", "Key help at start", yesno, false },
	[SET_MONITOR_START] = { "monitor_at_start", "Monitor at start", yesno, false },
	[SET_UNPACK] = { "unpack", "Open a shared cell", unpacks, false },
	[SET_LAYOUT] = { "layout", "Layout at start", layouts, false },
	[SET_AUTO_LEVEL] = { "auto_level", "Auto level at start", levels, false },
	[SET_CLOCK_APP] = { "clock_app", "Clock app at start", yesno, false },
	[SET_THEME] = { "theme", "Theme", themes, false },
	[SET_CANVAS] = { "canvas", "App canvas", canvases, false },
	[SET_BIG_BLOCKS] = { "big_blocks", "Big blocks (grid)", bigblocks, false },
	[SET_CHILDREN] = { "children", "Children (scene 3)", childrens, false },
	[SET_WORKSPACES] = { "workspaces", "Window sets (F1-F4)", offon, false },
	[SET_LOCK_SUSPEND] = { "lock_on_suspend", "Lock before suspend", yesno, false },
};

static char values[SET_COUNT][128];
static bool given[SET_COUNT];   /* set in the file, not a default */
static struct pano_server *srv;
static struct wlr_box rows[SET_COUNT];

const char *config_terminal(int i) {
	return i >= 0 && i < (int)(sizeof(terminals) / sizeof(terminals[0])) ? terminals[i] : NULL;
}

static bool usable(const struct def *d, const char *opt) {
	if (!d->check_tool) return true;
	char tool[128];
	return sscanf(opt, "%127s", tool) == 1 && tool_exists(tool);
}

static void path(char *out, size_t n) {
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	if (xdg && *xdg) snprintf(out, n, "%s/panorama/config", xdg);
	else snprintf(out, n, "%s/.config/panorama/config", home ? home : "");
}

static void save(void) {
	char p[1024], dir[1024];
	path(p, sizeof(p));
	snprintf(dir, sizeof(dir), "%s", p);
	char *slash = strrchr(dir, '/');
	if (slash) {
		*slash = 0;
		char *s2 = strrchr(dir, '/');
		if (s2) { *s2 = 0; mkdir(dir, 0755); *s2 = '/'; }
		mkdir(dir, 0755);
	}
	char tmp[1100];
	snprintf(tmp, sizeof(tmp), "%s.new", p);
	/* lines that are not ours (keyboard_layouts, comments) stay as they were */
	char keep[64][512];
	int nkeep = 0;
	FILE *old = fopen(p, "r");
	if (old) {
		char line[512];
		while (nkeep < 64 && fgets(line, sizeof(line), old)) {
			line[strcspn(line, "\r\n")] = 0;
			if (!strncmp(line, "# Panorama settings", 19)) continue;
			char k[128] = "";
			sscanf(line, " %127[^= ]", k);
			bool ours = false;
			for (int i = 0; i < SET_COUNT && !ours; i++) ours = !strcmp(k, defs[i].key);
			if (!ours) snprintf(keep[nkeep++], sizeof(keep[0]), "%s", line);
		}
		fclose(old);
	}
	FILE *f = fopen(tmp, "w");
	if (!f) return;
	fprintf(f, "# Panorama settings (also: the settings tile, MOD+,)\n");
	/* only what the user chose: a default not written stays a default */
	for (int i = 0; i < SET_COUNT; i++) if (given[i]) fprintf(f, "%s = %s\n", defs[i].key, values[i]);
	for (int i = 0; i < nkeep; i++) fprintf(f, "%s\n", keep[i]);
	if (fclose(f) == 0) rename(tmp, p);
}

static void apply(void) {
	const char *r = values[SET_RENDER];
	srv->default_render = !strcmp(r, "tile") ? RENDER_TILE : !strcmp(r, "slow") ? RENDER_SLOW
		: !strcmp(r, "snapshot") ? RENDER_SNAPSHOT : RENDER_FULL;
	/* the terminal: PANORAMA_TERM still wins (tests) */
	static char term[128];
	snprintf(term, sizeof(term), "%s", values[SET_TERMINAL]);
	/* "gnome-terminal --" etc.: as the terminal itself, the bare command */
	char *sp = strstr(term, " --");
	if (sp) *sp = 0;
	if (!getenv("PANORAMA_TERM")) srv->term = term;
}

void config_init(struct pano_server *server) {
	srv = server;
	for (int i = 0; i < SET_COUNT; i++) {
		const struct def *d = &defs[i];
		values[i][0] = 0;
		for (int k = 0; d->options[k]; k++) {
			if (usable(d, d->options[k])) { snprintf(values[i], sizeof(values[i]), "%s", d->options[k]); break; }
		}
	}
	snprintf(values[SET_MONITOR_START], sizeof(values[0]), "no");
	/* no GPU: small tiles as snapshots unless the file says otherwise (70) */
	if (server->cpu_render) snprintf(values[SET_RENDER], sizeof(values[0]), "snapshot");
	char p[1024], line[512];
	path(p, sizeof(p));
	FILE *f = server->safe ? NULL : fopen(p, "r");   /* safe mode: defaults only */
	if (server->safe) snprintf(values[SET_LAYOUT], sizeof(values[0]), "grid");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\r\n")] = 0;
			char *eq = strchr(line, '=');
			if (line[0] == '#' || !eq) continue;
			*eq = 0;
			char *k = line, *v = eq + 1;
			while (*k == ' ') k++;
			for (char *e = k + strlen(k); e > k && e[-1] == ' '; ) *--e = 0;
			while (*v == ' ') v++;
			for (int i = 0; i < SET_COUNT; i++) {
				if (!strcmp(k, defs[i].key)) { snprintf(values[i], sizeof(values[i]), "%s", v); given[i] = true; }
			}
		}
		fclose(f);
	}
	apply();
	server->shell->tiles[TILE_HELP].on = config_yes(SET_HELP_START) && !getenv("PANORAMA_NO_HELP");
	server->shell->tiles[TILE_MONITOR].on = config_yes(SET_MONITOR_START);
}

const char *config_get(enum setting s) {
	return values[s];
}

bool config_given(enum setting s) { return given[s]; }

bool config_yes(enum setting s) {
	return !strcmp(values[s], "yes");
}

void config_open_cmd(const char *p, char *out, size_t n) {
	size_t o = (size_t)snprintf(out, n, "%s '", values[SET_FILES][0] ? values[SET_FILES] : "xdg-open");
	for (; *p && o + 6 < n; p++) {
		if (*p == '\'') { memcpy(out + o, "'\\''", 4); o += 4; }
		else out[o++] = *p;
	}
	if (o + 2 <= n) { out[o++] = '\''; out[o] = 0; }
	else out[n - 1] = 0;
}

void config_run(enum setting s) {
	const char *v = values[s];
	if (!v[0]) return;
	static const char *const tui[] = { "btop", "htop", "top", "nmtui", NULL };
	char cmd[300];
	for (int i = 0; tui[i]; i++) {
		if (!strcmp(v, tui[i])) {
			snprintf(cmd, sizeof(cmd), "%s -e %s", values[SET_TERMINAL][0] ? srv->term : "foot", v);
			launch(srv, cmd);
			return;
		}
	}
	launch(srv, v);
}

/* ---- the tile ---- */

void settings_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct pano_tile *t = &server->shell->tiles[TILE_SETTINGS];
	if (!t->shown) return;
	struct pano_rect r = t->rect;
	struct wlr_box b = { (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) };
	ui_widget(pass, b, ox, oy, r.h / 1080.0, "settings", WK_PANEL, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ b.x, b.y, b.width, (int)fmax(2, r.h / 180) }, ox, oy, theme_color("settings.panel.accent"));
	double pad = r.h * 0.05;
	int px = (int)fmax(9, r.h / 24);
	int x = (int)lround(r.x + pad), y = (int)lround(r.y + pad);
	ui_text(pass, "Settings", (int)lround(px * 1.5), theme_color("settings.title.fg"), x, y, ox, oy, 0, false);
	ui_text(pass, "click a value to change it", (int)lround(px * 0.8), theme_color("settings.title.fg_dim"), x + (int)(px * 6.5), y + (int)(px * 0.6), ox, oy, 0, false);
	double top = y + px * 2.8, avail = r.y + r.h - pad - top;
	/* a small tile (a 1280x800 or 1366x768 screen): two columns, so a row
	 * stays taller than its text */
	int cols = avail / SET_COUNT < px * 1.4 ? 2 : 1, per = (SET_COUNT + cols - 1) / cols;
	double rowh = avail / per, colw = (b.width - 2 * pad) / cols;
	int lw = (int)(colw * (cols > 1 ? 0.5 : 0.45));
	/* sizes in the tile's own unit: settings.row.text_size, settings.button.text_size
	 * and height when the theme sets them; else in proportion to the tile;
	 * never taller than a row */
	double tu = r.h / 1080.0;
	int cap = (int)fmax(6, rowh * 0.8);
	int lpx = (int)fmin(cap, wmetric("settings", WK_ROW, WP_TEXT_SIZE, tu, px));
	int vpx = (int)fmin(cap, wmetric("settings", WK_BUTTON, WP_TEXT_SIZE, tu, px));
	int bh = (int)fmin(rowh * 0.92, wmetric("settings", WK_BUTTON, WP_HEIGHT, tu, (int)lround(rowh * 0.85)));
	for (int i = 0; i < SET_COUNT; i++) {
		int cx = x + (int)lround((i / per) * colw), ry = (int)lround(top + (i % per) * rowh);
		int gap = cols > 1 ? px : 0;
		ui_text(pass, defs[i].label, lpx, theme_color("settings.row.fg_dim"), cx, ry, ox, oy, lw - px / 2, false);
		rows[i] = (struct wlr_box){ cx + lw, ry - lpx / 4, (int)colw - lw - gap, bh };
		ui_widget(pass, rows[i], ox, oy, tu, "settings", WK_BUTTON, W_NORMAL);
		char v[160];
		snprintf(v, sizeof(v), "%s  ›", values[i][0] ? values[i] : "(none installed)");
		ui_text(pass, v, vpx, theme_color("settings.button.fg"), rows[i].x + px / 2, ry, ox, oy, rows[i].width - px, false);
	}
}

bool settings_click(struct pano_server *server, double x, double y) {
	struct pano_tile *t = &server->shell->tiles[TILE_SETTINGS];
	if (!t->shown) return false;
	if (!(x >= t->rect.x && x < t->rect.x + t->rect.w && y >= t->rect.y && y < t->rect.y + t->rect.h)) return false;
	for (int i = 0; i < SET_COUNT; i++) {
		struct wlr_box b = rows[i];
		if (!(x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height)) continue;
		/* the next usable option after the current one */
		const struct def *d = &defs[i];
		int n = 0, cur = -1;
		while (d->options[n]) { if (!strcmp(d->options[n], values[i])) cur = n; n++; }
		for (int step = 1; step <= n; step++) {
			const char *o = d->options[(cur + step + n) % n];
			if (usable(d, o)) { snprintf(values[i], sizeof(values[i]), "%s", o); break; }
		}
		given[i] = true;
		wlr_log(WLR_INFO, "setting %s = %s", d->key, values[i]);
		save();
		apply();
		if (i == SET_THEME) theme_switch(server, values[i]);   /* at once (105) */
		shell_arrange(server);
		break;
	}
	server_schedule_frame(server);
	return true;   /* a click on the tile is ours, row or not */
}
