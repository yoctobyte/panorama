/* Panorama: the notification and tray tiles. See notify.h. */
#define _DEFAULT_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wlr/util/log.h>
#include "helper.h"
#include "notify.h"
#include "ui.h"
#include "canvas_wlr.h"
#include "widget.h"
#include <limits.h>

#define MAX_NOTES 24
#define MAX_TRAY 24

struct note {
	unsigned id;
	int expire, urgency;
	uint64_t t_ms;
	time_t wall;
	char app[128], icon[256], summary[256], body[1024], def[64];
	struct wlr_box box, close;
};

struct titem {
	int id;
	char status[32], title[128], icon[256], pixkey[64];
	bool has_menu;
	struct wlr_box box;
};

static struct {
	struct pano_server *srv;
	struct helper *bus;
	bool known, own_notes, own_tray, auto_shown;
	struct note notes[MAX_NOTES];   /* newest first */
	int nnotes;
	struct titem tray[MAX_TRAY];
	int ntray;
} N;

/* a tray icon's own menu (dbusmenu, 78), drawn like the window menu */
#define MAX_TM 60
static struct {
	bool open, pending;
	int tray;                  /* whose */
	double x, y;               /* top left */
	int n;
	struct { int id, depth; char flags[8], label[160]; } it[MAX_TM];
} TM;

static int field(char **p, char *out, size_t n) {
	char *t = strchr(*p, '\t');
	size_t len = t ? (size_t)(t - *p) : strlen(*p);
	snprintf(out, n, "%.*s", (int)len, *p);
	*p = t ? t + 1 : *p + len;
	return (int)len;
}

static void show_tile(enum pano_tile_kind k, bool on) {
	struct pano_tile *t = &N.srv->shell->tiles[k];
	if (t->on == on) return;
	t->on = on;
	shell_arrange(N.srv);
}

static void remove_note(int i) {
	memmove(&N.notes[i], &N.notes[i + 1], (N.nnotes - i - 1) * sizeof(N.notes[0]));
	N.nnotes--;
	state_changed(N.srv);
	if (N.nnotes == 0 && N.auto_shown) {
		N.auto_shown = false;
		show_tile(TILE_NOTIFY, false);
	}
}

static int find_note(unsigned id) {
	for (int i = 0; i < N.nnotes; i++) if (N.notes[i].id == id) return i;
	return -1;
}

static int find_tray(int id) {
	for (int i = 0; i < N.ntray; i++) if (N.tray[i].id == id) return i;
	return -1;
}

/* the settings portal's values (appearance.c), kept for a new helper */
static char *settings_block;

static void send_settings(void) {
	if (!settings_block || !N.bus || !helper_up(N.bus)) return;
	char *copy = strdup(settings_block);
	if (!copy) return;
	char *save = NULL;
	for (char *l = strtok_r(copy, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) helper_send(N.bus, l);
	helper_send(N.bus, "settings-done");
	free(copy);
}

void notify_settings(const char *block) {
	if (settings_block && !strcmp(settings_block, block)) return;
	free(settings_block);
	settings_block = strdup(block);
	send_settings();
}

static void on_line(const char *cline, void *data) {
	char line[2048];
	snprintf(line, sizeof(line), "%s", cline);
	unsigned id;
	int a, b, off = 0;
	if (sscanf(line, "sleep %d", &a) == 1) {   /* logind (feature-hotplug-lid) */
		server_sleep(N.srv, a == 1);
		if (a == 1) helper_send(N.bus, "sleep-ok");   /* the lock is asked for; its first frame is under way */
		return;
	}
	if (sscanf(line, "names %d %d", &a, &b) == 2) {
		N.known = true;
		N.own_notes = a;
		N.own_tray = b;
		wlr_log(WLR_INFO, "bus: notifications %s, tray %s", a ? "ours" : "taken by another desktop",
			b ? "ours" : "taken by another desktop");
		send_settings();   /* a (new) helper: the settings portal's values */
	} else if (sscanf(line, "notify %u %d %d%n", &id, &a, &b, &off) == 3 && line[off] == '\t') {
		struct note n = { .id = id, .expire = a, .urgency = b, .t_ms = now_ms(), .wall = time(NULL) };
		char *p = line + off + 1;
		field(&p, n.app, sizeof(n.app));
		field(&p, n.icon, sizeof(n.icon));
		field(&p, n.summary, sizeof(n.summary));
		field(&p, n.body, sizeof(n.body));
		field(&p, n.def, sizeof(n.def));
		int i = find_note(id);
		if (i >= 0) remove_note(i);   /* a replacement goes to the top */
		if (N.nnotes == MAX_NOTES) N.nnotes--;
		memmove(&N.notes[1], &N.notes[0], N.nnotes * sizeof(N.notes[0]));
		N.notes[0] = n;
		N.nnotes++;
		if (n.urgency > 0) notify_open(N.srv, true);
	} else if (sscanf(line, "unnotify %u", &id) == 1) {
		int i = find_note(id);
		if (i >= 0) remove_note(i);
	} else if (sscanf(line, "tray %d%n", &a, &off) == 1 && line[off] == '\t') {
		int i = find_tray(a);
		if (i < 0) {
			if (N.ntray == MAX_TRAY) return;
			i = N.ntray++;
		}
		struct titem *t = &N.tray[i];
		memset(t, 0, sizeof(*t));
		t->id = a;
		char *p = line + off + 1;
		field(&p, t->status, sizeof(t->status));
		field(&p, t->title, sizeof(t->title));
		field(&p, t->icon, sizeof(t->icon));
		field(&p, t->pixkey, sizeof(t->pixkey));
		char m[8] = "";
		field(&p, m, sizeof(m));
		t->has_menu = m[0] == '1';
	} else if (sscanf(line, "menuitem %d%n", &a, &off) == 1 && line[off] == '\t') {
		if (!TM.pending || TM.tray != a || TM.n == MAX_TM) return;
		char *p = line + off + 1, num[16], depth[8];
		field(&p, num, sizeof(num));
		field(&p, depth, sizeof(depth));
		TM.it[TM.n].id = atoi(num);
		TM.it[TM.n].depth = atoi(depth);
		field(&p, TM.it[TM.n].flags, sizeof(TM.it[0].flags));
		field(&p, TM.it[TM.n].label, sizeof(TM.it[0].label));
		TM.n++;
		return;
	} else if (sscanf(line, "menuend %d", &a) == 1) {
		if (TM.pending && TM.tray == a) {
			TM.pending = false;
			TM.open = TM.n > 0;
			wlr_log(WLR_INFO, "tray menu: %d items", TM.n);
		}
	} else if (sscanf(line, "untray %d", &a) == 1) {
		if (TM.tray == a) TM.open = TM.pending = false;
		int i = find_tray(a);
		if (i >= 0) {
			memmove(&N.tray[i], &N.tray[i + 1], (N.ntray - i - 1) * sizeof(N.tray[0]));
			N.ntray--;
		}
	} else {
		return;
	}
	state_changed(N.srv);   /* the notifications app watches them (98) */
	server_schedule_frame(N.srv);
}

static void on_state(bool up, void *data) {
	if (up) return;
	/* the bus helper is gone: so are its names, items and notifications */
	N.known = N.own_notes = N.own_tray = false;
	N.ntray = 0;
	N.nnotes = 0;   /* ids start again in the new one */
	if (N.auto_shown) {
		N.auto_shown = false;
		show_tile(TILE_NOTIFY, false);
	}
	server_schedule_frame(N.srv);
}

void notify_init(struct pano_server *server) {
	N.srv = server;
	N.bus = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-bus", on_line, on_state, NULL);
}

bool notify_own(void) {
	return N.own_notes;
}

int notify_tray_count(void) {
	return N.ntray;
}

void notify_tray_item(int i, const char **icon, const char **label, bool *attention) {
	struct titem *t = &N.tray[i];
	*icon = t->pixkey[0] ? t->pixkey : t->icon;
	*label = t->title[0] ? t->title : t->icon;
	*attention = !strcmp(t->status, "NeedsAttention");
}

static void tm_ask(struct pano_server *server, int tray, double x, double y);

void notify_tray_activate(struct pano_server *server, int i, double x, double y, bool secondary) {
	if (i < 0 || i >= N.ntray) return;
	if (secondary) { tm_ask(server, N.tray[i].id, x, y); return; }
	char req[64];
	snprintf(req, sizeof(req), "activate %d %d %d", N.tray[i].id, (int)x, (int)y);
	helper_send(N.bus, req);
}

int notify_count(void) {
	return N.nnotes;
}

/* The notifications app (98) shows them; the built-in tile only when the
 * app is not installed. auto: a notification came in (the app comes up as
 * a tile, not to the front, and leaves when the list is empty) */
void notify_open(struct pano_server *server, bool autom) {
	char p[PATH_MAX];
	if (!server->safe && own_app_path("panorama-notify", p, sizeof(p))) {
		struct pano_window *w = shell_find_app(server->shell, "panorama-notify");
		if (autom) {
			/* one app: a burst of notifications comes before its window does */
			static uint64_t started;
			if (!w && now_ms() - started > 5000) {
				char cmd[PATH_MAX + 16];
				snprintf(cmd, sizeof(cmd), "'%s' --auto", p);
				shell_expect_quiet("panorama-notify");
				spawn_app(cmd);
				started = now_ms();
			}
		} else {
			own_app_toggle(server, "panorama-notify");
		}
		return;
	}
	if (autom) {
		if (!server->shell->tiles[TILE_NOTIFY].on) { N.auto_shown = true; show_tile(TILE_NOTIFY, true); }
	} else {
		shell_toggle_tile(server, TILE_NOTIFY);
	}
}

bool notify_note(int i, unsigned *id, int *urgency, long *wall, const char **app, const char **summary,
		const char **body, bool *has_default, const char **icon) {
	if (i < 0 || i >= N.nnotes) return false;
	struct note *n = &N.notes[i];
	*id = n->id; *urgency = n->urgency; *wall = (long)n->wall;
	*app = n->app; *summary = n->summary; *body = n->body; *has_default = n->def[0] != 0; *icon = n->icon;
	return true;
}

/* from the notifications app, through the state API */
void notify_command(const char *verb, unsigned id) {
	char req[128];
	if (!strcmp(verb, "clear")) {
		for (int i = N.nnotes - 1; i >= 0; i--) {
			snprintf(req, sizeof(req), "dismiss %u", N.notes[i].id);
			helper_send(N.bus, req);
			remove_note(i);
		}
	} else {
		int i = find_note(id);
		if (i < 0) return;
		if (!strcmp(verb, "invoke") && N.notes[i].def[0]) snprintf(req, sizeof(req), "invoke %u %s", id, N.notes[i].def);
		else snprintf(req, sizeof(req), "dismiss %u", id);
		helper_send(N.bus, req);
		remove_note(i);
	}
	server_schedule_frame(N.srv);
}

void notify_tick(struct pano_server *server) {
	uint64_t now = now_ms();
	for (int i = N.nnotes - 1; i >= 0; i--) {
		struct note *n = &N.notes[i];
		/* an app's own timeout; without one they stay in the tile until dismissed */
		if (n->expire > 0 && now - n->t_ms > (uint64_t)n->expire) {
			char req[64];
			snprintf(req, sizeof(req), "expired %u", n->id);
			helper_send(N.bus, req);
			remove_note(i);
			server_schedule_frame(server);
		}
	}
}

static bool in(struct wlr_box b, double x, double y) {
	return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}

static bool in_tile(struct pano_tile *t, double x, double y) {
	return t->shown && x >= t->rect.x && x < t->rect.x + t->rect.w && y >= t->rect.y && y < t->rect.y + t->rect.h;
}

/* ---- the tray menu ---- */

static double tm_unit(struct pano_server *server) {
	struct wlr_box sb;
	return screen_box(server, &sb) ? sb.height / 1080.0 : 1;
}

static struct wlr_box tm_item(struct pano_server *server, int i) {
	double u = tm_unit(server);
	int w = (int)(320 * u), h = (int)(36 * u), title = (int)(30 * u);
	return (struct wlr_box){ (int)TM.x, (int)TM.y + title + i * h, w, h };
}

static struct wlr_box tm_frame(struct pano_server *server) {
	struct wlr_box b = tm_item(server, TM.n - 1);
	return (struct wlr_box){ (int)TM.x, (int)TM.y, b.width, b.y + b.height - (int)TM.y + (int)(8 * tm_unit(server)) };
}

static void tm_ask(struct pano_server *server, int tray, double x, double y) {
	char req[64];
	TM.open = false;
	TM.pending = true;
	TM.tray = tray;
	TM.n = 0;
	TM.x = x; TM.y = y;
	snprintf(req, sizeof(req), "menu %d %d %d", tray, (int)x, (int)y);
	helper_send(N.bus, req);
}

bool notify_menu_open(void) { return TM.open; }

void notify_menu_close(void) { TM.open = TM.pending = false; }

static const char *title_of(int tray) {
	int i = find_tray(tray);
	return i < 0 ? "" : N.tray[i].title[0] ? N.tray[i].title : N.tray[i].icon;
}

void notify_menu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!TM.open) return;
	/* on the screen */
	struct wlr_box sb, f = tm_frame(server);
	if (screen_box(server, &sb)) {
		if (TM.x + f.width > sb.x + sb.width) TM.x = sb.x + sb.width - f.width;
		if (TM.y + f.height > sb.y + sb.height) TM.y = sb.y + sb.height - f.height;
		if (TM.x < sb.x) TM.x = sb.x;
		if (TM.y < sb.y) TM.y = sb.y;
		f = tm_frame(server);
	}
	struct canvas_wlr cw;
	struct canvas *c = canvas_wlr(&cw, pass, ox, oy, tm_unit(server));
	widget_panel(c, "menu", (struct cbox){ f.x, f.y, f.width, f.height });
	widget_title(c, "menu", (struct cbox){ f.x, f.y, f.width, f.height }, title_of(TM.tray));
	double cx = server->cursor->x, cy = server->cursor->y;
	for (int i = 0; i < TM.n; i++) {
		struct wlr_box b = tm_item(server, i);
		char label[200];
		const char *fl = TM.it[i].flags;
		bool sep = strchr(fl, 's'), on = strchr(fl, 'e') && !sep && !strchr(fl, 'u');
		snprintf(label, sizeof(label), "%*s%s%s%s", TM.it[i].depth * 3, "",
			strchr(fl, 't') ? (strchr(fl, 'c') ? "[x] " : "[ ] ") : "", sep ? "" : TM.it[i].label, strchr(fl, 'u') ? "  >" : "");
		bool hover = cx >= b.x && cx < b.x + b.width && cy >= b.y && cy < b.y + b.height;
		if (sep) {
			widget_separator(c, "menu", (struct cbox){ b.x, b.y, b.width, b.height });
			continue;
		}
		widget_item(c, "menu", (struct cbox){ b.x, b.y, b.width, b.height }, label,
			!on ? W_DISABLED : hover ? W_HOVER : W_NORMAL, false);
	}
	server_schedule_frame(server);   /* hover follows the pointer */
}

bool notify_click(struct pano_server *server, double x, double y, bool secondary) {
	if (TM.open) {
		for (int i = 0; i < TM.n; i++) {
			struct wlr_box b = tm_item(server, i);
			const char *fl = TM.it[i].flags;
			if (!in(b, x, y)) continue;
			if (!strchr(fl, 'e') || strchr(fl, 's') || strchr(fl, 'u')) return true;   /* not clickable */
			char req[64];
			snprintf(req, sizeof(req), "menuclick %d %d", TM.tray, TM.it[i].id);
			helper_send(N.bus, req);
			break;
		}
		TM.open = false;   /* a click elsewhere only closes it */
		server_schedule_frame(server);
		return true;
	}
	char req[128];
	if (in_tile(&server->shell->tiles[TILE_NOTIFY], x, y)) {
		for (int i = 0; i < N.nnotes; i++) {
			struct note *n = &N.notes[i];
			if (in(n->close, x, y) || (in(n->box, x, y) && secondary)) {
				snprintf(req, sizeof(req), "dismiss %u", n->id);
			} else if (in(n->box, x, y)) {
				if (n->def[0]) snprintf(req, sizeof(req), "invoke %u %s", n->id, n->def);
				else snprintf(req, sizeof(req), "dismiss %u", n->id);
			} else {
				continue;
			}
			helper_send(N.bus, req);
			remove_note(i);
			break;
		}
		server_schedule_frame(server);
		return true;
	}
	if (in_tile(&server->shell->tiles[TILE_TRAY], x, y)) {
		for (int i = 0; i < N.ntray; i++) {
			if (!in(N.tray[i].box, x, y)) continue;
			if (secondary) tm_ask(server, N.tray[i].id, x, y);   /* its menu, or SecondaryActivate */
			else {
				snprintf(req, sizeof(req), "activate %d %d %d", N.tray[i].id, (int)x, (int)y);
				helper_send(N.bus, req);
			}
		}
		return true;
	}
	return false;
}

static void age(uint64_t ms, char *buf, size_t n) {
	uint64_t s = ms / 1000;
	if (s < 60) snprintf(buf, n, "now");
	else if (s < 3600) snprintf(buf, n, "%llu min", (unsigned long long)(s / 60));
	else snprintf(buf, n, "%llu h", (unsigned long long)(s / 3600));
}

static int frame(struct pano_tile *t, struct wlr_render_pass *pass, double ox, double oy, const char *title,
		const char *sub, int *x, int *y, int *px, struct wlr_box *b, double *pad) {
	struct pano_rect r = t->rect;
	*b = (struct wlr_box){ (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) };
	ui_widget(pass, *b, ox, oy, r.h / 1080.0, "notify", WK_PANEL, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ b->x, b->y, b->width, (int)fmax(2, r.h / 180) }, ox, oy, theme_color("notify.panel.accent"));
	*pad = r.h * 0.05;
	*px = (int)fmax(9, r.h / 24);
	*x = (int)lround(r.x + *pad);
	*y = (int)lround(r.y + *pad);
	int w = ui_text(pass, title, (int)lround(*px * 1.5), theme_color("notify.title.fg"), *x, *y, ox, oy, 0, false);
	if (sub) ui_text(pass, sub, (int)lround(*px * 0.8), theme_color("notify.title.fg_dim"), *x + w + *px, *y + (int)(*px * 0.6), ox, oy, 0, false);
	return (int)lround(*y + *px * 2.8);
}

static const char *taken(void) {
	if (!helper_up(N.bus) || !N.known) return "-  (the bus helper is not running)";
	return "another desktop owns this on the session bus (nested): ours is off";
}

void notify_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct pano_tile *t = &server->shell->tiles[TILE_NOTIFY];
	int x, y, px;
	double pad;
	struct wlr_box b;
	if (t->shown) {
		char sub[64];
		snprintf(sub, sizeof(sub), N.nnotes ? "%d  ·  click: open, ×: dismiss" : "none", N.nnotes);
		int top = frame(t, pass, ox, oy, "Notifications", sub, &x, &y, &px, &b, &pad);
		int w = b.width - 2 * (int)pad, bottom = b.y + b.height - (int)pad;
		if (!N.own_notes) ui_text(pass, taken(), px, theme_color("notify.empty.fg"), x, top, ox, oy, w, false);
		/* a card scales from notify.row.text_size; height and icon_size on their own (when themed) */
		double tu = t->rect.h / 1080.0;
		int cpx = wmetric("notify", WK_ROW, WP_TEXT_SIZE, tu, px);
		int cy = top, h = wmetric("notify", WK_ROW, WP_HEIGHT, tu, cpx * 4);
		for (int i = 0; i < N.nnotes; i++) {
			struct note *n = &N.notes[i];
			n->box = n->close = (struct wlr_box){0};
			if (cy + h > bottom) break;
			n->box = (struct wlr_box){ x, cy, w, h };
			ui_widget(pass, n->box, ox, oy, t->rect.h / 1080.0, "notify", WK_ROW, W_NORMAL);
			if (n->urgency == 2) ui_rect(pass, (struct wlr_box){ x, cy, (int)fmax(3, cpx / 4), h }, ox, oy, theme_color("notify.urgent"));
			int is = wmetric("notify", WK_ROW, WP_ICON_SIZE, tu, cpx * 2);
			ui_icon(pass, n->icon[0] ? n->icon : n->app, n->app[0] ? n->app : n->summary,
				(struct wlr_box){ x + cpx / 2, cy + (h - is) / 2, is, is }, ox, oy, 1);
			int tx = x + cpx * 3, tw = w - cpx * 5;
			char a[32], meta[192];
			age(now_ms() - n->t_ms, a, sizeof(a));
			snprintf(meta, sizeof(meta), "%s  ·  %s", n->app[0] ? n->app : "app", a);
			ui_text(pass, n->summary, cpx, theme_color("notify.row.fg"), tx, cy + cpx / 3, ox, oy, tw, false);
			ui_text(pass, n->body, (int)lround(cpx * 0.85), theme_color("notify.row.fg_dim"), tx, cy + cpx * 3 / 2, ox, oy, tw, false);
			ui_text(pass, meta, (int)lround(cpx * 0.7), theme_color("notify.title.fg_dim"), tx, cy + cpx * 11 / 4, ox, oy, tw, false);
			n->close = (struct wlr_box){ x + w - cpx * 2, cy, cpx * 2, cpx * 2 };
			ui_text(pass, "×", cpx, theme_color("notify.frame_button.fg"), n->close.x + cpx / 2, cy + cpx / 3, ox, oy, 0, false);
			cy += h + cpx / 3;
		}
	}
	t = &server->shell->tiles[TILE_TRAY];
	if (t->shown) {
		int top = frame(t, pass, ox, oy, "Tray", N.ntray ? "click: open, right click: menu" : NULL, &x, &y, &px, &b, &pad);
		int w = b.width - 2 * (int)pad, bottom = b.y + b.height - (int)pad;
		if (!N.own_tray) ui_text(pass, taken(), px, theme_color("notify.empty.fg"), x, top, ox, oy, w, false);
		else if (!N.ntray) ui_text(pass, "no apps in the tray", px, theme_color("notify.empty.fg"), x, top, ox, oy, w, false);
		int cy = top, h = px * 2;
		for (int i = 0; i < N.ntray; i++) {
			struct titem *it = &N.tray[i];
			it->box = (struct wlr_box){0};
			if (cy + h > bottom) break;
			it->box = (struct wlr_box){ x, cy, w, h };
			bool attn = !strcmp(it->status, "NeedsAttention");
			ui_widget(pass, it->box, ox, oy, t->rect.h / 1080.0, "notify", WK_ROW, attn ? W_ACTIVE : W_NORMAL);
			int is = (int)lround(px * 1.6);
			ui_icon(pass, it->pixkey[0] ? it->pixkey : it->icon, it->title[0] ? it->title : "?",
				(struct wlr_box){ x + px / 3, cy + (h - is) / 2, is, is }, ox, oy, 1);
			char label[200];
			snprintf(label, sizeof(label), "%s%s", it->title[0] ? it->title : it->icon,
				!strcmp(it->status, "Passive") ? "  (idle)" : attn ? "  (needs you)" : "");
			ui_text(pass, label, px, wcolor("notify", WK_ROW, attn ? W_ACTIVE : W_NORMAL, WP_FG), x + px * 2 + px / 2, cy + px / 3, ox, oy, w - px * 3, false);
			cy += h + px / 4;
		}
	}
}
