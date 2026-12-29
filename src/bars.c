/* Panorama: the status tile and the edge bars (IDEAS 3, 24, 36-41).
 *
 * No permanent bars: moving to an edge brings out that edge's bar, each
 * edge a category: north = running, south = launch, east = system,
 * west = files. A circle with the pointer (or MOD+B) shows all four.
 * Drawn with plain rectangles and text (text.c). */
#define _GNU_SOURCE
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wlr/render/pass.h>
#include "dock.h"
#include "bars.h"

/* the time the clocks show; PANORAMA_FIXED_TIME (seconds since 1970) pins
 * it, so two builds draw the same picture (tools/look-compare) */
static time_t shown_time(void) {
	const char *f = getenv("PANORAMA_FIXED_TIME");
	return f && *f ? (time_t)atoll(f) : time(NULL);
}
#include "keys.h"
#include "mip.h"
#include "icon.h"
#include "system.h"
#include "ui.h"
#include "canvas_wlr.h"
#include "widget.h"
#include "search.h"
#include "startmenu.h"
#include "calendar.h"
#include "theme.h"
#include <wlr/util/log.h>
#include "config.h"
#include "notify.h"
#include "text.h"
#include "lock.h"
#include "kbd.h"
#include "a11y.h"

enum { N, S, E, W, NBARS };

struct item {
	struct wlr_box box;                /* layout coords */
	char label[96];
	char glyph[8];                     /* no icon: a letter on a colour */
	char icon[256];                    /* icon name or path (icon.c) */
	uint32_t color;
	bool dim, current;
	int kind;                          /* what a click does */
	struct pano_window *win;
	char cmd[512];
	int action;                        /* quick settings / power: what a click does */
	int slider;                        /* 1 volume, 2 brightness */
	double value;                      /* the slider's 0..1 */
};
enum { ITEM_WINDOW, ITEM_LAUNCH, ITEM_FILE, ITEM_INFO, ITEM_QS, ITEM_POWER, ITEM_TRAY, ITEM_MODE };
#define MODE_LEVEL 10   /* ITEM_MODE actions: 0..2 layout, MODE_LEVEL + level */
#define QS_NOTIFY (-2)   /* a quick-settings row that opens the notification tile */
#define POWER_LOGOUT 100

#define MAX_ITEMS 64
static struct {
	bool want[NBARS];                  /* shown, wanted */
	double t[NBARS];                   /* 0 hidden .. 1 out (animated) */
	bool all;
	struct timespec all_since;
	struct item items[NBARS][MAX_ITEMS];
	int nitems[NBARS];
	/* the circle gesture */
	struct { double x, y; uint64_t ms; } samples[64];
	int nsamples;
	/* launchers, read once */
	struct { char name[64]; char exec[256]; char icon[256]; } launch[24];
	int nlaunch;
	bool launch_read;
	int confirm; uint64_t confirm_ms;  /* power: the button that asked "Sure?" (action + 1) */
	uint64_t edge_since[NBARS];        /* the pointer rests at this edge since (0: not there) */
	int kside1;                        /* the bar picked by keyboard, + 1 (0: none; 41) */
	int ksel;                          /* its highlighted item */
	int corner1;                       /* the corner the pointer is in, + 1 (0: none) */
	uint64_t corner_since;
	bool corner_done;                  /* fired; again only after leaving it */
	struct wl_event_source *dwell;     /* looks again when the rest is long enough */
	int run_head_y;                    /* west: where "RUNNING" goes (0: no apps) */
} B;

/* The top bar is gone (95): it was in the way of moving and maximizing at
 * the top edge. Running apps are in the west bar now. */
#define NORTH_BAR 0
/* a bar opens when the pointer rests at its edge this long (96): passing
 * by on the way to a tile at the edge does not pop it */
#define EDGE_DWELL_MS 250
/* the corners (84, feature-corners; behaviour.corners: on): resting in one
 * opens what people expect there instead of the two edges' bars. A little
 * longer than an edge: a quick throw to a maximized app's close button
 * stays the app's. */
#define CORNER_DWELL_MS 400
enum { C_NONE = -1, C_NW, C_NE, C_SE, C_SW };

static uint32_t hue_color(const char *s) {
	if (theme_list_count("icon.fallback_palette") > 0) return ui_hue(s);   /* a theme's own palette */
	uint32_t h = 2166136261u;
	for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
	double hue = (h % 360) / 60.0, c = 0.55, x = c * (1 - fabs(fmod(hue, 2) - 1)), m = 0.25;
	double r = 0, g = 0, b = 0;
	switch ((int)hue) {
	case 0: r = c; g = x; break; case 1: r = x; g = c; break; case 2: g = c; b = x; break;
	case 3: g = x; b = c; break; case 4: r = x; b = c; break; default: r = c; b = x; break;
	}
	return 0xff000000u | (uint32_t)((r + m) * 255) << 16 | (uint32_t)((g + m) * 255) << 8 | (uint32_t)((b + m) * 255);
}

/* ---- launchers: ~/.config/panorama/launch (desktop ids, one per line),
 * else a few usual ones that exist ---- */

/* An app by desktop id, from the index helper's list (search.c): the
 * compositor does not parse desktop files itself. */
static bool read_desktop(const char *id, char *name, size_t nn, char *exec, size_t en, char *icon, size_t in) {
	const char *n, *e, *i;
	if (!search_app(id, &n, &e, &i)) return false;
	snprintf(name, nn, "%s", n);
	snprintf(exec, en, "%s", e);
	snprintf(icon, in, "%s", i);
	return true;
}

static void read_launchers(void) {
	if (!search_apps_ready()) return;   /* the index is not in yet: try at the next frame */
	B.launch_read = true;
	B.nlaunch = 0;
	char path[512];
	snprintf(path, sizeof(path), "%s/.config/panorama/launch", getenv("HOME") ? getenv("HOME") : "");
	const char *defaults[] = { "foot", "firefox", "firefox_firefox", "org.gnome.TextEditor", "org.gnome.Nautilus",
		"org.gnome.Calculator", "org.gnome.Ptyxis", "org.gnome.Settings", "gimp", "vlc", "mpv", "code", NULL };
	char ids[24][128];
	int nids = 0;
	FILE *f = fopen(path, "r");
	if (f) {
		char line[256];
		while (nids < 24 && fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\r\n#")] = 0;
			if (line[0]) snprintf(ids[nids++], sizeof(ids[0]), "%s", line);
		}
		fclose(f);
	} else {
		for (int i = 0; defaults[i] && nids < 24; i++) snprintf(ids[nids++], sizeof(ids[0]), "%s", defaults[i]);
	}
	for (int i = 0; i < nids && B.nlaunch < 24; i++) {
		if (read_desktop(ids[i], B.launch[B.nlaunch].name, sizeof(B.launch[0].name),
				B.launch[B.nlaunch].exec, sizeof(B.launch[0].exec),
				B.launch[B.nlaunch].icon, sizeof(B.launch[0].icon))) {
			B.nlaunch++;
		}
	}
}

/* ---- geometry ---- */

static double unit(struct wlr_box sb) { return sb.height / 2160.0; }   /* 1 = one pixel at 4K */

static struct wlr_box bar_box(struct wlr_box sb, int i, bool slide) {
	double u = unit(sb);
	int nh = (int)lround(200 * u), ew = (int)lround(520 * u), ww = (int)lround(470 * u);   /* 2/3 of before (96) */
	/* a theme with larger row text (contrast) gets a wider files bar, up to
	 * half again, so names fit: the default text is 42% of a 64 u row */
	double def_tpx = 64 * u * 0.42, tpx = wmetric("bars", WK_ROW, WP_TEXT_SIZE, u * 2, (int)lround(def_tpx));
	if (def_tpx > 0 && tpx > def_tpx) ww = (int)lround(ww * fmin(1.5, tpx / def_tpx));
	int top = (int)lround(220 * u);
	double h = slide ? 1 - B.t[i] : 0;
	struct wlr_box b;
	switch (i) {
	case N: b = (struct wlr_box){ sb.x, sb.y - (int)lround(h * nh), sb.width, nh }; break;
	case S: b = (struct wlr_box){ sb.x, sb.y + sb.height - nh + (int)lround(h * nh), sb.width, nh }; break;
	case E: b = (struct wlr_box){ sb.x + sb.width - ew + (int)lround(h * ew), sb.y + top, ew, sb.height - 2 * top }; break;
	default: b = (struct wlr_box){ sb.x - (int)lround(h * ww), sb.y + top, ww, sb.height - 2 * top }; break;
	}
	return b;
}

const char *bars_window_label(struct pano_window *w) {
	const char *id = win_app_id(w);
	if (id && !strncmp(id, "panorama-", 9) && win_title(w) && *win_title(w)) return win_title(w);   /* our own apps */
	if (id && *id) {
		const char *name = bars_app_name(id);
		if (name) return name;
		const char *dot = strrchr(id, '.');
		return dot && dot[1] ? dot + 1 : id;
	}
	return win_title(w) && *win_title(w) ? win_title(w) : "window";
}

/* A running app's desktop file, read once: its Icon= (else the app_id)
 * and its Name= (empty: none). */
struct app_memo { char id[128]; char icon[256]; char name[64]; bool indexed; };
static struct app_memo *app_memo(const char *app_id) {
	static struct app_memo memo[32];
	static int nmemo;
	int i = 0;
	while (i < nmemo && strcmp(memo[i].id, app_id) != 0) i++;
	if (i < nmemo && memo[i].indexed) return &memo[i];
	if (i == nmemo) i = nmemo < 32 ? nmemo++ : 31;
	/* read before the app index was in: read again once it is */
	memo[i].indexed = search_apps_ready();
	char exec[256];
	snprintf(memo[i].id, sizeof(memo[i].id), "%s", app_id);
	memo[i].name[0] = 0;
	if (!read_desktop(app_id, memo[i].name, sizeof(memo[i].name), exec, sizeof(exec), memo[i].icon, sizeof(memo[i].icon)) || !memo[i].icon[0]) {
		snprintf(memo[i].icon, sizeof(memo[i].icon), "%s", app_id);
	}
	return &memo[i];
}

const char *bars_app_icon(const char *app_id) {
	return app_id && *app_id ? app_memo(app_id)->icon : NULL;
}

/* "Firefox" for firefox, "Mousepad" for org.xfce.mousepad; NULL: no Name= */
const char *bars_app_name(const char *app_id) {
	if (!app_id || !*app_id) return NULL;
	struct app_memo *m = app_memo(app_id);
	return m->name[0] ? m->name : NULL;
}

static void glyph_of(const char *label, char *out) {
	const unsigned char *s = (const unsigned char *)label;
	int n = *s >= 0xf0 ? 4 : *s >= 0xe0 ? 3 : *s >= 0xc0 ? 2 : 1;
	if (!*s) n = 0;
	memcpy(out, s, n);
	out[n] = 0;
	if (n == 1 && out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
}

/* Lay out the items of the horizontal bars (tiles in a centred row). */
static void row_items(struct wlr_box bar, int i, int count) {
	double u = bar.height / 200.0;
	int size = (int)lround(150 * u), gap = (int)lround(28 * u);
	int total = count * size + (count > 0 ? (count - 1) * gap : 0);
	int x = bar.x + (bar.width - total) / 2, y = bar.y + (bar.height - size) / 2;
	for (int k = 0; k < count; k++) {
		B.items[i][k].box = (struct wlr_box){ x + k * (size + gap), y, size, size };
	}
}

static void build_items(struct pano_server *server, struct wlr_box sb) {
	if (!B.launch_read) read_launchers();
	struct wlr_box nb = bar_box(sb, N, true), s_b = bar_box(sb, S, true);
	struct wlr_box eb = bar_box(sb, E, true), wb = bar_box(sb, W, true);
	double u = unit(sb);

	struct pano_window *w;
	int n = 0;
	B.nitems[N] = 0;
	(void)nb;

	/* south: launch */
	n = 0;
	for (int k = 0; k < B.nlaunch && n < MAX_ITEMS; k++) {
		struct item *it = &B.items[S][n++];
		memset(it, 0, sizeof(*it));
		snprintf(it->label, sizeof(it->label), "%s", B.launch[k].name);
		glyph_of(it->label, it->glyph);
		it->color = hue_color(B.launch[k].name);
		snprintf(it->icon, sizeof(it->icon), "%s", B.launch[k].icon);
		it->kind = ITEM_LAUNCH;
		snprintf(it->cmd, sizeof(it->cmd), "%s", B.launch[k].exec);
	}
	bool have_term = false;
	for (int k = 0; k < B.nlaunch; k++) {
		size_t tl = strlen(server->term);
		have_term |= strncmp(B.launch[k].exec, server->term, tl) == 0 &&
			(B.launch[k].exec[tl] == 0 || B.launch[k].exec[tl] == ' ');
	}
	if (!have_term) {
		/* the terminal is always there */
		struct item *it = &B.items[S][n < MAX_ITEMS ? n++ : n - 1];
		memset(it, 0, sizeof(*it));
		snprintf(it->label, sizeof(it->label), "Terminal");
		glyph_of(">", it->glyph);
		it->color = theme_color("bars.icon.terminal");
		it->kind = ITEM_LAUNCH;
		char tc[128];
		snprintf(it->cmd, sizeof(it->cmd), "%s", terminal_cmd(server->term, tc, sizeof(tc)));
	}
	B.nitems[S] = n;
	row_items(s_b, S, n);

	/* east: system. The clock, quick settings (75), power, then the
	 * shell's state and each app's memory (52, 55). */
	n = 0;
	time_t tt = shown_time();
	struct tm tm;
	localtime_r(&tt, &tm);
	int mapped = 0;
	wl_list_for_each(w, &server->windows, link) if (w->mapped) mapped++;
	int x0 = eb.x + (int)lround(40 * u), wd = eb.width - (int)lround(80 * u);
	int y = eb.y + (int)lround(40 * u);
#define EAST_ITEM(kind_, h_) ({ struct item *it_ = &B.items[E][n < MAX_ITEMS - 1 ? n++ : n]; \
		memset(it_, 0, sizeof(*it_)); it_->kind = (kind_); \
		it_->box = (struct wlr_box){ x0, y, wd, (int)lround((h_) * u) }; it_; })
	struct item *it = EAST_ITEM(ITEM_INFO, 110);
	strftime(it->label, sizeof(it->label), "%H:%M", &tm);
	y += (int)lround(124 * u);
	it = EAST_ITEM(ITEM_INFO, 32);
	strftime(it->label, sizeof(it->label), "%A %e %B", &tm);
	y += (int)lround(76 * u);

	struct sys_status ss;
	system_get(&ss);
	int row = 64;
	if (ss.net_ok) {
		it = EAST_ITEM(ITEM_QS, row);
		snprintf(it->label, sizeof(it->label), "%s", ss.net);
		snprintf(it->icon, sizeof(it->icon), "%s", ss.net_wifi ? "network-wireless-symbolic" : "network-wired-symbolic");
		it->action = SYS_NET_SETTINGS;
		y += (int)lround((row + 10) * u);
	}
	if (ss.vol_ok) {
		it = EAST_ITEM(ITEM_QS, row);
		snprintf(it->label, sizeof(it->label), ss.muted ? "Muted" : "Volume  %d%%", ss.vol);
		snprintf(it->icon, sizeof(it->icon), ss.muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
		it->action = SYS_MUTE;
		it->slider = 1;
		it->value = ss.muted ? 0 : ss.vol / 100.0;
		y += (int)lround((row + 10) * u);
	}
	if (ss.bright_ok) {
		it = EAST_ITEM(ITEM_QS, row);
		snprintf(it->label, sizeof(it->label), "Brightness  %d%%", ss.bright);
		snprintf(it->icon, sizeof(it->icon), "display-brightness-symbolic");
		it->action = -1;
		it->slider = 2;
		it->value = ss.bright / 100.0;
		y += (int)lround((row + 10) * u);
	}
	if (ss.bat_ok) {
		it = EAST_ITEM(ITEM_QS, row);
		snprintf(it->label, sizeof(it->label), "Battery  %d%%  %s", ss.bat, ss.bat_state);
		snprintf(it->icon, sizeof(it->icon), "battery-symbolic");
		it->action = -1;
		y += (int)lround((row + 10) * u);
	}
	if (notify_own() || notify_count()) {
		it = EAST_ITEM(ITEM_QS, row);
		int c = notify_count();
		if (c) snprintf(it->label, sizeof(it->label), "%d notification%s", c, c == 1 ? "" : "s");
		else snprintf(it->label, sizeof(it->label), "No notifications");
		snprintf(it->icon, sizeof(it->icon), "preferences-system-notifications-symbolic");
		it->action = QS_NOTIFY;
		y += (int)lround((row + 10) * u);
	}
	/* the tray: icons in rows; a click shows the tray tile with the details */
	int nt = notify_tray_count();
	if (nt) {
		int sq = (int)lround(row * u), gap = (int)lround(10 * u);
		int per = (wd + gap) / (sq + gap);
		if (per < 1) per = 1;
		for (int k = 0; k < nt; k++) {
			it = EAST_ITEM(ITEM_TRAY, row);
			it->box.x = x0 + (k % per) * (sq + gap);
			it->box.y = y + (k / per) * (sq + gap);
			it->box.width = sq;
			const char *icon, *label;
			notify_tray_item(k, &icon, &label, &it->current);
			snprintf(it->icon, sizeof(it->icon), "%s", icon);
			snprintf(it->label, sizeof(it->label), "%s", label);
		}
		y += ((nt + per - 1) / per) * (sq + gap);
	}
	/* layout of this screen, by mouse: grid, auto, free; auto's level */
	{
		struct pano_shell *sh = server->shell;
		int cur = sh->free_mode ? 2 : sh->auto_mode ? 1 : 0;
		const char *names[] = { "Grid", "Auto", "Free", "Everything", "Optimal", "Compact" };
		int acts[] = { 0, 1, 2, MODE_LEVEL + AUTO_EVERYTHING, MODE_LEVEL + AUTO_OPTIMAL, MODE_LEVEL + AUTO_COMPACT };
		int gap = (int)lround(12 * u), bw = (wd - gap * 2) / 3;
		for (int k = 0; k < (cur == 1 ? 6 : 3); k++) {
			it = EAST_ITEM(ITEM_MODE, k < 3 ? 64 : 48);
			it->box.x = x0 + (k % 3) * (bw + gap);
			it->box.width = bw;
			it->action = acts[k];
			snprintf(it->label, sizeof(it->label), "%s", names[k]);
			it->current = k < 3 ? k == cur : sh->auto_level == acts[k] - MODE_LEVEL;
			if (k == 2 || k == 5) y += (int)lround((k < 3 ? 74 : 58) * u);
		}
	}
	/* power (97): a click asks, a second click within 4 s does it. What
	 * this machine can do (panorama-power check): sleep on one row, the
	 * rest below; safe mode keeps it too, it is the way out */
	{
		const char *names[2][3] = { { "Suspend", "Hibernate" }, { "Log out", "Restart", "Shut down" } };
		int acts[2][3] = { { SYS_SUSPEND, SYS_HIBERNATE }, { POWER_LOGOUT, SYS_REBOOT, SYS_POWEROFF } };
		int need[2][3] = { { 4, 8 }, { 0, 2, 1 } };
		int gap = (int)lround(12 * u);
		y += (int)lround(10 * u);
		for (int row = 0; row < 2; row++) {
			int nb = 0, which[3];
			for (int k = 0; k < (row ? 3 : 2); k++) if (!need[row][k] || (ss.can_power & need[row][k])) which[nb++] = k;
			if (!nb) continue;
			int bw = (wd - gap * (nb - 1)) / nb;
			for (int j = 0; j < nb; j++) {
				int k = which[j];
				it = EAST_ITEM(ITEM_POWER, 64);
				it->box.x = x0 + j * (bw + gap);
				it->box.width = bw;
				it->action = acts[row][k];
				bool asking = B.confirm == acts[row][k] + 1 && now_ms() - B.confirm_ms < 4000;
				snprintf(it->label, sizeof(it->label), "%s", asking ? "Sure?" : names[row][k]);
				it->current = asking;
			}
			y += (int)lround(84 * u);
		}
		y += (int)lround(16 * u);
	}

	char l[6][96];
	snprintf(l[0], sizeof(l[0]), "%sScene: %s", server->safe ? "SAFE MODE  ·  " : "", scene_name(server->shell->scene));
	if (server->shell->free_mode) snprintf(l[1], sizeof(l[1]), "Layout: free");
	else if (server->shell->auto_mode) snprintf(l[1], sizeof(l[1]), "Layout: auto, %s (%dx%d)",
		auto_level_name(server->shell->auto_level), server->shell->n, server->shell->n);
	else snprintf(l[1], sizeof(l[1]), "Layout: grid %dx%d %s", server->shell->n, server->shell->n,
		server->shell->grid.auto_n ? "(auto)" : "(fixed)");
	snprintf(l[2], sizeof(l[2]), "Render: %s by default", render_name(server->default_render));
	/* memory (52, 55): per app ~3 buffers of the size it draws at
	 * (double/triple buffering), plus our halvings for small tiles */
	double bytes = 0;
	int frozen = 0, napps = 0;
	char app[16][96];
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped) continue;
		struct wlr_surface *srf = win_surface(w);
		double bb = (double)srf->current.buffer_width * srf->current.buffer_height * 4 * 3 + mip_bytes(w);
		bytes += bb;
		frozen += w->frozen;
		if (napps < 16) {
			snprintf(app[napps++], sizeof(app[0]), "%s  ·  %s  ·  %.0f MB", bars_window_label(w),
				w->frozen ? "asleep" : w->budget_tile ? "tile (memory)" : render_name(window_render(w)), bb / (1024.0 * 1024));
		}
	}
	snprintf(l[3], sizeof(l[3]), "%d apps, %d asleep", mapped, frozen);
	/* short: the bar is narrow (it cut "GPU full, CPU drawing: ~ 0.06 GB") */
	snprintf(l[4], sizeof(l[4]), "%s ~ %.2f GB", server->cpu_render || server->gpu_full ? "CPU drawing," : "GPU memory",
		bytes / (1024.0 * 1024 * 1024));
	for (int k = 0; k < 5 + napps; k++) {
		int px = k < 5 ? 30 : 24;
		if (y + (int)lround(px * u) > eb.y + eb.height) break;
		it = EAST_ITEM(ITEM_INFO, px);
		if (k >= 5) it->box.x += (int)lround(16 * u);
		snprintf(it->label, sizeof(it->label), "%s", k < 5 ? l[k] : app[k - 5]);
		y += (int)lround((px + (k == 4 ? 40 : k < 5 ? 16 : 10)) * u);
	}
#undef EAST_ITEM
	B.nitems[E] = n;

	/* west: files (the home folder) above, running apps below (95) */
	n = 0;
	const char *home = getenv("HOME");
	struct dirent **list = NULL;
	int count = home ? scandir(home, &list, NULL, alphasort) : 0;
	y = wb.y + (int)lround(40 * u);
	/* bars.row.height when the theme sets it (in the drawing's unit, u * 2):
	 * a theme with larger text and icons needs taller rows (contrast) */
	int rowh = wmetric("bars", WK_ROW, WP_HEIGHT, u * 2, (int)lround(64 * u)), pitch = rowh + (int)lround(6 * u);
	int running = 0;
	wl_list_for_each(w, &server->windows, link) if (w->mapped && w->sh == server->shell) running++;
	int rows = (wb.height - (int)lround(130 * u)) / pitch;   /* both lists, under two headings */
	int run_rows = running < rows / 2 ? running : rows / 2;
	if (running && run_rows < 1) run_rows = 1;
	int file_end = wb.y + wb.height - (running ? run_rows * pitch + (int)lround(80 * u) : 0);
	for (int k = 0; k < count; k++) {
		if (list[k]->d_name[0] != '.' && n < MAX_ITEMS && y + rowh < file_end) {
			struct item *it = &B.items[W][n++];
			memset(it, 0, sizeof(*it));
			snprintf(it->label, sizeof(it->label), "%s", list[k]->d_name);
			glyph_of(it->label, it->glyph);
			it->color = list[k]->d_type == DT_DIR ? theme_color("bars.icon.directory") : theme_color("bars.icon.file");
			it->kind = ITEM_FILE;
			char p[1024];
			snprintf(p, sizeof(p), "%s/%s", home, list[k]->d_name);
			config_open_cmd(p, it->cmd, sizeof(it->cmd));
			it->box = (struct wlr_box){ wb.x + (int)lround(30 * u), y, wb.width - (int)lround(60 * u), rowh };
			y += pitch;
		}
		free(list[k]);
	}
	free(list);
	B.run_head_y = 0;
	if (running) {
		y = file_end + (int)lround(20 * u);
		B.run_head_y = y;
		y += (int)lround(50 * u);
		int shown = 0;
		wl_list_for_each(w, &server->windows, link) {
			if (!w->mapped || w->sh != server->shell || n >= MAX_ITEMS || shown >= run_rows) continue;
			shown++;
			struct item *it = &B.items[W][n++];
			memset(it, 0, sizeof(*it));
			snprintf(it->label, sizeof(it->label), "%s", bars_window_label(w));
			glyph_of(it->label, it->glyph);
			it->color = hue_color(win_app_id(w) ? win_app_id(w) : it->label);
			const char *ic = bars_app_icon(win_app_id(w));
			if (ic) snprintf(it->icon, sizeof(it->icon), "%s", ic);
			it->dim = w->k == 0 || !shell_in_set(w);   /* hidden, or in another window set */
			it->current = server->shell->focus == w;
			it->kind = ITEM_WINDOW;
			it->win = w;
			it->box = (struct wlr_box){ wb.x + (int)lround(30 * u), y, wb.width - (int)lround(60 * u), rowh };
			y += pitch;
		}
	}
	B.nitems[W] = n;
}

/* ---- drawing ---- */

static void draw_tile(struct wlr_render_pass *pass, struct item *it, double u, double ox, double oy) {
	struct wlr_box b = it->box;
	if (it->current) ui_rect(pass, (struct wlr_box){ b.x - 4, b.y - 4, b.width + 8, b.height + 8 }, ox, oy, theme_color("bars.tile.accent"));
	ui_widget(pass, b, ox, oy, u * 2, "bars", WK_TILE, W_NORMAL);
	int ic = b.width * 48 / 100;
	struct wlr_box icon = { b.x + (b.width - ic) / 2, b.y + b.height * 14 / 100, ic, ic };
	struct wlr_texture *tex = win_icon(it->win, ic);
	if (!tex && it->icon[0]) tex = icon_get(it->icon, ic);
	if (tex) {
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = tex, .dst_box = { icon.x - (int)ox, icon.y - (int)oy, icon.width, icon.height },
			.filter_mode = WLR_SCALE_FILTER_BILINEAR, .alpha = it->dim ? &(float){ 0.45f } : NULL });
	} else {
		ui_rect(pass, icon, ox, oy, it->dim ? (it->color & 0x00ffffff) | 0x70000000 : it->color);
		ui_text(pass, it->glyph, ic * 70 / 100, theme_color("bars.icon.fg"), icon.x + ic / 2, icon.y + ic * 8 / 100, ox, oy, 0, true);
	}
	ui_text(pass, it->label, b.height * 15 / 100, it->dim ? theme_color("bars.tile.fg_dim") : theme_color("bars.tile.fg"),
		b.x + b.width / 2, b.y + b.height * 70 / 100, ox, oy, b.width - 8, true);
}

/* the slider of a quick-settings row: the right part of it */
static struct wlr_box slider_box(struct item *it) {
	struct wlr_box b = it->box;
	int sw = b.width * 45 / 100;
	return (struct wlr_box){ b.x + b.width - sw, b.y + b.height * 40 / 100, sw, b.height * 20 / 100 };
}

static void draw_east(struct wlr_render_pass *pass, struct item *it, int k, double u, double ox, double oy) {
	struct wlr_box b = it->box;
	switch (it->kind) {
	case ITEM_QS: {
		ui_widget(pass, b, ox, oy, u * 2, "bars", WK_ROW, W_NORMAL);
		int ic = b.height * 60 / 100, pad = b.height * 20 / 100;
		ui_icon(pass, it->icon, it->label, (struct wlr_box){ b.x + pad, b.y + (b.height - ic) / 2, ic, ic }, ox, oy, 1);
		int px = b.height * 36 / 100;
		int maxw = (it->slider ? b.width * 55 / 100 : b.width) - ic - pad * 3;
		ui_text(pass, it->label, px, theme_color("bars.row.fg"), b.x + ic + pad * 2, b.y + (b.height - px * 135 / 100) / 2, ox, oy, maxw, false);
		if (it->slider) {
			struct wlr_box s = slider_box(it);
			s.width -= pad;
			/* the shared slider (bars.slider.*: by default a flat track
			 * filling its box, no knob) */
			struct canvas_wlr cw;
			struct canvas *c = canvas_wlr(&cw, pass, ox, oy, u * 2);
			widget_slider(c, "bars", (struct cbox){ s.x, s.y, s.width, s.height }, it->value, W_NORMAL);
		}
		break;
	}
	case ITEM_TRAY: {
		ui_widget(pass, b, ox, oy, u * 2, "bars", WK_ROW, W_NORMAL);
		if (it->current) ui_rect(pass, b, ox, oy, theme_color("bars.tray.active.bg"));
		int ic = b.height * 70 / 100;
		ui_icon(pass, it->icon, it->label, (struct wlr_box){ b.x + (b.width - ic) / 2, b.y + (b.height - ic) / 2, ic, ic }, ox, oy, 1);
		break;
	}
	case ITEM_MODE: {
		ui_widget(pass, b, ox, oy, u * 2, "bars", WK_TOGGLE, it->current ? W_ACTIVE : W_NORMAL);
		int px = b.height * 40 / 100;
		ui_text(pass, it->label, px, wcolor("bars", it->kind == ITEM_MODE ? WK_TOGGLE : WK_BUTTON, it->current ? W_ACTIVE : W_NORMAL, WP_FG), b.x + b.width / 2, b.y + (b.height - px * 135 / 100) / 2, ox, oy, b.width - 8, true);
		break;
	}
	case ITEM_POWER: {
		ui_widget(pass, b, ox, oy, u * 2, "bars", WK_BUTTON, it->current ? W_ACTIVE : W_NORMAL);
		int px = b.height * 34 / 100;
		ui_text(pass, it->label, px, wcolor("bars", it->kind == ITEM_MODE ? WK_TOGGLE : WK_BUTTON, it->current ? W_ACTIVE : W_NORMAL, WP_FG), b.x + b.width / 2, b.y + (b.height - px * 135 / 100) / 2, ox, oy, b.width - 8, true);
		break;
	}
	default:
		ui_text(pass, it->label, b.height, k == 0 ? theme_color("bars.clock.fg") : theme_color("bars.info.fg"), b.x, b.y, ox, oy, b.width, false);
	}
}

/* the notice (91): top centre, over everything, full screen too */
void notice_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!server->notice_ms || now_ms() >= server->notice_ms) return;
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return;
	double u = unit(sb);
	int px = (int)lround(48 * u), pad = (int)lround(28 * u);
	int w = text_width(server->notice, px) + 2 * pad;
	if (w > sb.width - 2 * pad) w = sb.width - 2 * pad;
	struct wlr_box b = { sb.x + (sb.width - w) / 2, sb.y + (int)lround(60 * u), w, px * 3 / 2 + 2 * pad };
	ui_widget(pass, b, ox, oy, u * 2, "bars", WK_NOTICE, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ b.x, b.y + b.height - (int)lround(6 * u), b.width, (int)lround(6 * u) }, ox, oy, theme_color("bars.notice.accent"));
	ui_text(pass, server->notice, px, theme_color("bars.notice.fg"), b.x + b.width / 2, b.y + pad, ox, oy, w - 2 * pad, true);
}

void bars_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return;
	bool any = false;
	for (int i = 0; i < NBARS; i++) any |= B.t[i] > 0.001;
	if (!any) return;
	build_items(server, sb);
	double u = unit(sb);
	for (int i = 0; i < NBARS; i++) {
		if (B.t[i] <= 0.001) continue;
		struct wlr_box b = bar_box(sb, i, true);
		ui_widget(pass, b, ox, oy, u * 2, "bars", WK_PANEL, W_NORMAL);
		const char *names[] = { "", "FAVOURITES", "SYSTEM", "FILES" };
		int lp = (int)lround(22 * u);
		if (i == N) ui_text(pass, names[i], lp, theme_color("bars.title.fg"), b.x + (int)(40 * u), b.y + (int)(16 * u), ox, oy, 0, false);
		if (i == S) ui_text(pass, names[i], lp, theme_color("bars.title.fg"), b.x + (int)(40 * u), b.y + b.height - lp - (int)(24 * u), ox, oy, 0, false);
		if (i == W) ui_text(pass, names[i], lp, theme_color("bars.title.fg"), b.x + (int)(30 * u), b.y + (int)(12 * u), ox, oy, 0, false);
		if (i == W && B.run_head_y) ui_text(pass, "RUNNING", lp, theme_color("bars.title.fg"), b.x + (int)(30 * u), B.run_head_y, ox, oy, 0, false);
		if (B.kside1 == i + 1 && B.ksel < B.nitems[i]) {   /* the keyboard's item: a frame around it */
			struct wlr_box h = B.items[i][B.ksel].box;
			int t = (int)fmax(2, 3 * u);
			uint32_t c = theme_color("focus.outline");
			ui_rect(pass, (struct wlr_box){ h.x - t, h.y - t, h.width + 2 * t, t }, ox, oy, c);
			ui_rect(pass, (struct wlr_box){ h.x - t, h.y + h.height, h.width + 2 * t, t }, ox, oy, c);
			ui_rect(pass, (struct wlr_box){ h.x - t, h.y, t, h.height }, ox, oy, c);
			ui_rect(pass, (struct wlr_box){ h.x + h.width, h.y, t, h.height }, ox, oy, c);
		}
		for (int k = 0; k < B.nitems[i]; k++) {
			struct item *it = &B.items[i][k];
			if (i == N || i == S) {
				draw_tile(pass, it, u, ox, oy);
			} else if (i == E) {
				draw_east(pass, it, k, u, ox, oy);
			} else {
				/* sizes: bars.row.icon_size, text_size, pad_x when the theme sets them */
				int ic = wmetric("bars", WK_ROW, WP_ICON_SIZE, u * 2, it->box.height * 70 / 100);
				int tpx = wmetric("bars", WK_ROW, WP_TEXT_SIZE, u * 2, it->box.height * 42 / 100);
				int gap = wmetric("bars", WK_ROW, WP_PAD_X, u * 2, (int)(20 * u));
				struct wlr_box icon = { it->box.x, it->box.y + (it->box.height - ic) / 2, ic, ic };
				/* today's place for today's size; a themed size is centred */
				int ty = tpx == it->box.height * 42 / 100 ? it->box.y + it->box.height * 22 / 100
					: it->box.y + (it->box.height - tpx * 135 / 100) / 2;
				if (it->current) ui_widget(pass, (struct wlr_box){ it->box.x - (int)(10 * u), it->box.y, it->box.width + (int)(20 * u), it->box.height },
					ox, oy, u * 2, "bars", WK_ROW, W_ACTIVE);
				struct wlr_texture *tex = win_icon(it->win, ic);
				if (!tex && it->icon[0]) tex = icon_get(it->icon, ic);
				if (tex) {
					wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
						.texture = tex, .dst_box = { icon.x - (int)ox, icon.y - (int)oy, icon.width, icon.height },
						.filter_mode = WLR_SCALE_FILTER_BILINEAR, .alpha = it->dim ? &(float){ 0.45f } : NULL });
				} else {
					ui_rect(pass, icon, ox, oy, it->color);
					ui_text(pass, it->glyph, ic * 65 / 100, theme_color("bars.icon.fg"), icon.x + ic / 2, icon.y + ic / 10, ox, oy, 0, true);
				}
				ui_text(pass, it->label, tpx, wcolor("bars", WK_ROW, it->current ? W_ACTIVE : W_NORMAL, it->dim ? WP_FG_DIM : WP_FG), icon.x + ic + gap,
					ty, ox, oy, it->box.width - ic - gap, false);
			}
		}
	}
}

void status_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct pano_shell *sh = server->shell;
	if (!sh->has_status || sh->fullscreen || shell_find_app(sh, "panorama-clock")) return;
	struct pano_rect r = sh->status;
	struct wlr_box sb;
	screen_box(server, &sb);
	ui_widget(pass, (struct wlr_box){ (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) },
		ox, oy, r.h / 1080.0, "status", WK_PANEL, W_NORMAL);
	time_t tt = shown_time();
	struct tm tm;
	localtime_r(&tt, &tm);
	char hm[16], sec[8], date[64], info[96];
	strftime(hm, sizeof(hm), "%H:%M", &tm);
	strftime(sec, sizeof(sec), "%S", &tm);
	strftime(date, sizeof(date), "%A %e %B", &tm);
	int mapped = 0;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) if (w->mapped && w->sh == sh) mapped++;
	snprintf(info, sizeof(info), "%s%d apps  ·  %s", server->safe ? "SAFE MODE  ·  " : "", mapped, scene_name(sh->scene));
	if (kbd_count() > 1)   /* several keyboard layouts: the one in use (feature-keyboard-layouts) */
		snprintf(info + strlen(info), sizeof(info) - strlen(info), "  ·  %s", kbd_name());
	if (shell_sets_on())   /* window sets: the one shown (feature-workspaces) */
		snprintf(info + strlen(info), sizeof(info) - strlen(info), "  ·  set %d", sh->ws + 1);
	double fs = r.h / 9.0;            /* like the mock-up: sizes follow the tile */
	int x = (int)lround(r.x + fs * 1.2);
	int y = (int)lround(r.y + r.h * 0.18);
	int wd = ui_text(pass, hm, (int)lround(fs * 3.4), theme_color("status.title.fg"), x, y, ox, oy, 0, false);
	ui_text(pass, sec, (int)lround(fs * 1.2), theme_color("status.seconds.fg"), x + wd + (int)(fs * 0.2), y + (int)lround(fs * 1.9), ox, oy, 0, false);
	ui_text(pass, date, (int)lround(fs * 0.95), theme_color("status.date.fg"), x, y + (int)lround(fs * 3.6), ox, oy, 0, false);
	ui_text(pass, info, (int)lround(fs * 0.62), theme_color("status.title.fg_dim"), x, y + (int)lround(fs * 5.2), ox, oy, 0, false);
}

/* The key help tile (69): a grid cell like the clock; MOD+H toggles it,
 * Esc hides it. The text scales to fit the cell. */
void help_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct pano_shell *sh = server->shell;
	if (!sh->tiles[TILE_HELP].shown) return;
	const char *m = server->mod == WLR_MODIFIER_ALT ? "Alt" : "Super";
	const char *const (*keys)[2] = pano_keys;
	int n = PANO_NKEYS;
	struct pano_rect r = sh->tiles[TILE_HELP].rect;
	if (n > 18) n = 18;
	ui_widget(pass, (struct wlr_box){ (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) },
		ox, oy, r.h / 1080.0, "help", WK_PANEL, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)fmax(2, r.h / 180) },
		ox, oy, theme_color("help.panel.accent"));
	char k[18][48];
	for (int i = 0; i < n; i++) snprintf(k[i], sizeof(k[i]), "%s+%s", m, keys[i][0]);
	/* fit: n lines plus a title, in height and in width */
	double pad = r.h * 0.05;
	int px = (int)(r.h - 2 * pad) / (int)(n * 1.5 + 3);
	for (; px > 6; px--) {
		int kw = 0, dw = 0;
		for (int i = 0; i < n; i++) {
			kw = (int)fmax(kw, text_width(k[i], px));
			dw = (int)fmax(dw, text_width(keys[i][1], px));
		}
		if (kw + px * 1.5 + dw <= r.w - 2 * pad) break;
	}
	int kw = 0;
	for (int i = 0; i < n; i++) kw = (int)fmax(kw, text_width(k[i], px));
	int x = (int)lround(r.x + pad), y = (int)lround(r.y + pad);
	ui_text(pass, "Panorama keys", (int)lround(px * 1.6), theme_color("help.title.fg"), x, y, ox, oy, 0, false);
	y += (int)lround(px * 3);
	for (int i = 0; i < n; i++, y += (int)lround(px * 1.5)) {
		ui_text(pass, k[i], px, theme_color("help.panel.accent"), x, y, ox, oy, 0, false);
		ui_text(pass, keys[i][1], px, theme_color("help.row.fg_dim"), x + kw + (int)lround(px * 1.5), y, ox, oy,
			(int)lround(r.x + r.w - pad) - (x + kw + (int)lround(px * 1.5)), false);
	}
}

/* ---- behaviour ---- */

bool bars_animate(double dt) {
	bool moving = false;
	double a = 1.0 - exp(-dt * 18.0);
	for (int i = 0; i < NBARS; i++) {
		double target = (i != N || NORTH_BAR) && (B.all || B.want[i]) ? 1 : 0;
		double d = target - B.t[i];
		if (fabs(d) < 0.002) B.t[i] = target;
		else { B.t[i] += d * a; moving = true; }
	}
	return moving;
}

bool bars_visible(void) {
	for (int i = 0; i < NBARS; i++) if (B.t[i] > 0.001 || B.want[i] || B.all) return true;
	return false;
}

void bars_show_all(struct pano_server *server, bool on) {
	B.all = on;
	B.kside1 = 0;
	if (!on) for (int i = 0; i < NBARS; i++) B.want[i] = false;
	clock_gettime(CLOCK_MONOTONIC, &B.all_since);
	server->animating = true;
	server_schedule_frame(server);
}

bool bars_all(void) { return B.all; }

/* The bars by keyboard (41, feature-bars-keyboard): with all bars out
 * (MOD+B) an arrow picks that side's bar (Down south, Right east, Left
 * west; there is no north bar); then the arrows along it move through its
 * items, Enter takes one as a click would, Escape closes. */
bool bars_keyboard(void) {
	if (B.kside1 && !B.want[B.kside1 - 1]) B.kside1 = 0;   /* the bar went (the pointer moved away): keys are the app's again */
	return B.all || B.kside1;
}

static int ksteps(int side, xkb_keysym_t sym) {
	bool horiz = side == N || side == S;
	if (sym == (horiz ? XKB_KEY_Right : XKB_KEY_Down)) return 1;
	if (sym == (horiz ? XKB_KEY_Left : XKB_KEY_Up)) return -1;
	return 0;
}

bool bars_key(struct pano_server *server, xkb_keysym_t sym) {
	struct wlr_box sb;
	if (!bars_keyboard() || !screen_box(server, &sb)) return false;
	if (sym == XKB_KEY_Escape) { bars_show_all(server, false); return true; }
	if (!B.kside1) {
		int side = sym == XKB_KEY_Down ? S : sym == XKB_KEY_Right ? E : sym == XKB_KEY_Left ? W :
			(sym == XKB_KEY_Up && NORTH_BAR) ? N : -1;
		if (side < 0) return sym == XKB_KEY_Up;   /* no north bar: nothing, but ours */
		if (dock_edge(server->shell, side == S ? SIDE_SOUTH : side == E ? SIDE_EAST : side == W ? SIDE_WEST : SIDE_NORTH)) return true;
		B.all = false;
		for (int i = 0; i < NBARS; i++) B.want[i] = i == side;
		B.kside1 = side + 1;
		B.ksel = 0;
		a11y_say(side == S ? "Favourites" : side == E ? "System" : side == W ? "Files and running apps" : "Bar");
	} else {
		int side = B.kside1 - 1;
		build_items(server, sb);
		int n = B.nitems[side], d = ksteps(side, sym);
		if (d && n) { B.ksel = (B.ksel + d + n) % n; a11y_say(B.items[side][B.ksel].label); }
		else if ((sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) && B.ksel < n) {
			struct wlr_box b = B.items[side][B.ksel].box;
			B.kside1 = 0;   /* a click: the bar may close, as by pointer */
			if (!bars_click(server, b.x + b.width / 2.0, b.y + b.height / 2.0) || B.want[side]) B.kside1 = side + 1;
		}
	}
	server->animating = true;
	server_schedule_frame(server);
	return true;
}

bool bars_launcher(int i, const char **name, const char **exec, const char **icon) {
	if (!B.launch_read) read_launchers();
	if (i < 0 || i >= B.nlaunch) return false;
	*name = B.launch[i].name; *exec = B.launch[i].exec; *icon = B.launch[i].icon;
	return true;
}

static bool in_box(struct wlr_box b, double x, double y) {
	return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}

static double dist_box(struct wlr_box b, double x, double y) {
	double dx = fmax(fmax(b.x - x, 0), x - (b.x + b.width));
	double dy = fmax(fmax(b.y - y, 0), y - (b.y + b.height));
	return hypot(dx, dy);
}

static void dwell_arm(struct pano_server *server, uint64_t ms);

static int dwell_fire(void *data) {
	struct pano_server *server = data;
	if (lock_active()) return 0;   /* locked: nothing opens behind the locker */
	if (server->seat->pointer_state.button_count > 0) {   /* an app's drag: not now (103) */
		for (int i = 0; i < NBARS; i++) B.edge_since[i] = 0;
		if (B.corner1) dwell_arm(server, CORNER_DWELL_MS);   /* a drag that ends in a corner: it still fires */
		return 0;
	}
	bars_motion(server, server->cursor->x, server->cursor->y);
	return 0;
}

static void dwell_arm(struct pano_server *server, uint64_t ms) {
	if (!B.dwell) B.dwell = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), dwell_fire, server);
	if (B.dwell) wl_event_source_timer_update(B.dwell, (int)ms);
}

/* Pointer moved (not dragging). True if the pointer is over a bar. */
static void corner_fire(struct pano_server *server, struct wlr_box sb, int c) {
	wlr_log(WLR_INFO, "corner %s", (const char *[]){ "top left", "top right", "bottom right", "bottom left" }[c]);
	struct wlr_box wb = sb;
	dock_work_box(server->shell, sb, &wb);   /* inside the docks */
	switch (c) {
	case C_NW: shell_toggle_overview(server, NULL); break;
	case C_NE: startmenu_power(server, wb.x + wb.width, wb.y); break;
	case C_SE: calendar_toggle(server, wb.x + wb.width - (int)(340 * sb.height / 1080.0), wb.y + wb.height, false); break;
	case C_SW:
		if (theme_place("start_menu").container == CONT_POPUP) startmenu_toggle(server);
		else search_toggle(server);
		break;
	}
	server->animating = true;
	server_schedule_frame(server);
}

bool bars_motion(struct pano_server *server, double x, double y) {
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return false;
	if (shell_bare(server) && !B.all) return false;   /* full screen: no bars from the edges (64) */
	bool changed = false;
	double e = 2;
	bool at[NBARS] = { NORTH_BAR && y <= sb.y + e, y >= sb.y + sb.height - 1 - e, x >= sb.x + sb.width - 1 - e, x <= sb.x + e };
	/* a corner: its own thing, not the two bars */
	bool top = y <= sb.y + e, bottom = y >= sb.y + sb.height - 1 - e, left = x <= sb.x + e, right = x >= sb.x + sb.width - 1 - e;
	int corner = !strcmp(theme_behaviour("corners"), "on") && (top || bottom) && (left || right)
		? (top ? (left ? C_NW : C_NE) : (left ? C_SW : C_SE)) : C_NONE;
	if (corner + 1 != B.corner1) { B.corner1 = corner + 1; B.corner_since = now_ms(); B.corner_done = false; }
	if (corner != C_NONE) {
		at[N] = at[S] = at[E] = at[W] = false;
		uint64_t held = now_ms() - B.corner_since;
		if (B.corner_done) {}
		else if (server->seat->pointer_state.button_count > 0) { B.corner_since = now_ms(); dwell_arm(server, CORNER_DWELL_MS); }   /* a drag: not now, but look again */
		else if (held >= CORNER_DWELL_MS) { B.corner_done = true; corner_fire(server, sb, corner); }
		else dwell_arm(server, CORNER_DWELL_MS - held + 5);
	}
	/* a theme's dock has that edge */
	if (dock_edge(server->shell, SIDE_NORTH)) at[N] = false;
	if (dock_edge(server->shell, SIDE_SOUTH)) at[S] = false;
	if (dock_edge(server->shell, SIDE_EAST)) at[E] = false;
	if (dock_edge(server->shell, SIDE_WEST)) at[W] = false;
	double u = unit(sb);
	uint64_t now = now_ms();
	for (int i = 0; i < NBARS; i++) {
		if (!at[i]) B.edge_since[i] = 0;
		else if (!B.edge_since[i]) B.edge_since[i] = now;
		if (at[i] && !B.want[i]) {
			if (now - B.edge_since[i] >= EDGE_DWELL_MS) { B.want[i] = true; changed = true; }
			else dwell_arm(server, EDGE_DWELL_MS - (now - B.edge_since[i]) + 5);
		}
		if (B.want[i] && !B.all && dist_box(bar_box(sb, i, false), x, y) > 90 * u) { B.want[i] = false; changed = true; }
	}

	/* the circle gesture (38) */
	uint64_t ms = now_ms();
	if (B.nsamples == 64) { memmove(B.samples, B.samples + 1, sizeof(B.samples[0]) * 63); B.nsamples--; }
	B.samples[B.nsamples++] = (__typeof__(B.samples[0])){ x, y, ms };
	int first = 0;
	while (first < B.nsamples && B.samples[first].ms + 1300 < ms) first++;
	int n = B.nsamples - first;
	if (!B.all && n >= 16) {
		double cx = 0, cy = 0, rad = 0, sum = 0;
		for (int k = first; k < B.nsamples; k++) { cx += B.samples[k].x; cy += B.samples[k].y; }
		cx /= n; cy /= n;
		for (int k = first; k < B.nsamples; k++) {
			rad += hypot(B.samples[k].x - cx, B.samples[k].y - cy);
			if (k > first) {
				double da = atan2(B.samples[k].y - cy, B.samples[k].x - cx) -
					atan2(B.samples[k - 1].y - cy, B.samples[k - 1].x - cx);
				if (da > M_PI) da -= 2 * M_PI;
				if (da < -M_PI) da += 2 * M_PI;
				sum += da;
			}
		}
		rad /= n;
		if (fabs(sum) > 1.8 * M_PI && rad > 140 * u) {
			B.nsamples = 0;
			bars_show_all(server, true);
			changed = true;
		}
	}
	bool over = false;
	for (int i = 0; i < NBARS; i++) {
		if ((B.all || B.want[i]) && in_box(bar_box(sb, i, false), x, y)) over = true;
	}
	if (B.all && over) clock_gettime(CLOCK_MONOTONIC, &B.all_since);
	if (changed) {
		server->animating = true;
		server_schedule_frame(server);
	}
	return over;
}

/* A click; true if a bar took it. */
/* The wheel over a slider row: volume or brightness in steps of 5. */
bool bars_scroll(struct pano_server *server, double x, double y, double delta) {
	struct wlr_box sb;
	if (!screen_box(server, &sb) || !(B.all || B.want[E]) || !in_box(bar_box(sb, E, false), x, y)) return false;
	build_items(server, sb);
	for (int k = 0; k < B.nitems[E]; k++) {
		struct item *it = &B.items[E][k];
		if (it->kind == ITEM_QS && it->slider && in_box(it->box, x, y) && delta != 0) {
			system_action(it->slider == 1 ? SYS_VOLUME_STEP : SYS_BRIGHT_STEP, delta < 0 ? 5 : -5);
			server_schedule_frame(server);
			return true;
		}
	}
	return true;   /* over the bar: not for the app below */
}

bool bars_click(struct pano_server *server, double x, double y) {
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return false;
	bool over = false;
	for (int i = 0; i < NBARS; i++) {
		if (!(B.all || B.want[i]) || !in_box(bar_box(sb, i, false), x, y)) continue;
		over = true;
		build_items(server, sb);
		for (int k = 0; k < B.nitems[i]; k++) {
			struct item *it = &B.items[i][k];
			if (!in_box(it->box, x, y)) continue;
			if (it->kind == ITEM_WINDOW && it->win && it->win->mapped) {
				if (server->shell->in_overview) shell_toggle_overview(server, it->win);
				else { shell_promote(it->win); shell_focus(it->win); }
			} else if ((it->kind == ITEM_LAUNCH || it->kind == ITEM_FILE) && it->cmd[0]) {
				launch(server, it->cmd);
			} else if (it->kind == ITEM_QS) {
				struct wlr_box s = slider_box(it);
				if (it->slider && in_box((struct wlr_box){ s.x, it->box.y, s.width, it->box.height }, x, y)) {
					int pct = (int)lround((x - s.x) * 100.0 / fmax(1, s.width - it->box.height * 20 / 100));
					pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
					system_action(it->slider == 1 ? SYS_VOLUME_SET : SYS_BRIGHT_SET, pct);
				} else if (it->action == QS_NOTIFY) {
					notify_open(server, false);
				} else if (it->action >= 0) {
					system_action((enum sys_action)it->action, 0);
				}
				return true;   /* settings: the bar stays */
			} else if (it->kind == ITEM_POWER) {
				if (B.confirm == it->action + 1 && now_ms() - B.confirm_ms < 4000) {
					B.confirm = 0;
					if (it->action == POWER_LOGOUT) wl_display_terminate(server->wl_display);
					else system_action((enum sys_action)it->action, 0);
				} else {
					B.confirm = it->action + 1;
					B.confirm_ms = now_ms();
					server_schedule_frame(server);
					return true;
				}
			} else if (it->kind == ITEM_MODE) {
				if (it->action >= MODE_LEVEL - 2) shell_set_auto_level(server, it->action - MODE_LEVEL);
				else shell_set_layout(server, it->action);
				server_schedule_frame(server);
				return true;   /* the bar stays: try another */
			} else if (it->kind == ITEM_INFO) {
				return true;
			} else if (it->kind == ITEM_TRAY) {
				if (!server->shell->tiles[TILE_TRAY].on) shell_toggle_tile(server, TILE_TRAY);
				return true;
			}
			if (B.all) bars_show_all(server, false);
			return true;
		}
	}
	if (!over && B.all) {
		bars_show_all(server, false);   /* and the click goes on to what is under it (103) */
		return false;
	}
	return over;
}

/* Once a second: the clock, and all-bars giving up after 3 s unused. */
void bars_tick(struct pano_server *server) {
	if (B.all) {
		struct timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		if (ts.tv_sec - B.all_since.tv_sec >= 3) bars_show_all(server, false);
	}
	if (bars_visible() || (server->shell->has_status && !server->shell->fullscreen)) {
		server_schedule_frame(server);
	}
}
