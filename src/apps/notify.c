/* panorama-notify: the notifications as an app of their own (IDEAS 98, as
 * 86 for the clock and help). Panorama keeps the list (its D-Bus helper
 * receives them) and shows it through the state API ("watch self notes");
 * this app draws it and sends back dismiss / invoke / clear.
 * As a tile: the count and the newest. In front: all of them, each with
 * open and dismiss, and "clear all". Started with --auto (a notification
 * came in), it leaves again once the list is empty. */
#define _GNU_SOURCE
#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "client.h"

#define FG theme_color("notify.title.fg")
#define DIM theme_color("notify.body.fg")
#define FAINT theme_color("notify.meta.fg")
#define ACCENT theme_color("notify.panel.accent")
#define RED theme_color("notify.urgent")

#define MAXN 64
struct note {
	unsigned id;
	int urgency;
	long t;
	bool def;
	char app[128], summary[256], body[1024], icon[256];
	int x, y, w, h, cx, cy, cs;   /* card and its × (in front) */
};
static struct note notes[MAXN];
static int nn;
static bool autom, seen_any;
static struct { int x, y, w, h; } clear_btn;

static int find(unsigned id) {
	for (int i = 0; i < nn; i++) if (notes[i].id == id) return i;
	return -1;
}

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

static void on_line(struct app *a, const char *line) {
	char v[64];
	if (!strncmp(line, "note ", 5)) {
		field(line, "id", v, sizeof(v));
		unsigned id = (unsigned)strtoul(v, NULL, 10);
		int i = find(id);
		if (i < 0) {
			if (nn == MAXN) return;
			i = nn++;
		}
		struct note *n = &notes[i];
		memset(n, 0, sizeof(*n));
		n->id = id;
		field(line, "urgency", v, sizeof(v)); n->urgency = atoi(v);
		field(line, "time", v, sizeof(v)); n->t = atol(v);
		field(line, "default", v, sizeof(v)); n->def = atoi(v);
		field(line, "app", n->app, sizeof(n->app));
		if (!strcmp(n->app, "-")) n->app[0] = 0;
		field(line, "icon", n->icon, sizeof(n->icon));
		if (!strcmp(n->icon, "-")) n->icon[0] = 0;
		const char *s = strchr(line, '\t');
		if (s) {
			s++;
			const char *e = strchr(s, '\t');
			snprintf(n->summary, sizeof(n->summary), "%.*s", (int)(e ? e - s : (long)strlen(s)), s);
			if (e) snprintf(n->body, sizeof(n->body), "%s", e + 1);
		}
		seen_any = true;
	} else if (!strncmp(line, "gone note=", 10)) {
		int i = find((unsigned)strtoul(line + 10, NULL, 10));
		if (i >= 0) { memmove(&notes[i], &notes[i + 1], sizeof(notes[0]) * (size_t)(nn - i - 1)); nn--; }
	} else if (!strcmp(line, "done")) {
		/* newest first */
		for (int i = 1; i < nn; i++)
			for (int j = i; j > 0 && notes[j].t > notes[j - 1].t; j--) {
				struct note t = notes[j]; notes[j] = notes[j - 1]; notes[j - 1] = t;
			}
		if (autom && seen_any && nn == 0) app_quit();   /* came for them, they are gone */
	}
}

static void age(long t, char *buf, size_t n) {
	long s = (long)time(NULL) - t;
	if (s < 60) snprintf(buf, n, "now");
	else if (s < 3600) snprintf(buf, n, "%ld min", s / 60);
	else if (s < 86400) snprintf(buf, n, "%ld h", s / 3600);
	else snprintf(buf, n, "%ld d", s / 86400);
}

static void small_view(struct app *a) {
	double fs = a->h / 12.0;
	int x = (int)(fs * 0.9), y = (int)(fs * 0.8);
	char t[64];
	snprintf(t, sizeof(t), "%d", nn);
	int w = app_text(a, x, y, (int)(fs * 2.6), nn ? FG : FAINT, t, 0);
	app_text(a, x + w + (int)(fs * 0.4), y + (int)(fs * 1.2), (int)(fs * 1.0), DIM,
		nn == 1 ? "notification" : "notifications", 0);
	y += (int)(fs * 3.6);
	for (int i = 0; i < nn && y + fs * 2.2 < a->h; i++) {
		struct note *n = &notes[i];
		if (n->urgency == 2) app_fill(a, x - (int)(fs * 0.4), y, (int)(fs * 0.15), (int)(fs * 1.9), RED);
		app_text(a, x, y, (int)(fs * 0.95), FG, n->summary, a->w - 2 * x);
		app_text(a, x, y + (int)(fs * 1.05), (int)(fs * 0.7), FAINT, n->app[0] ? n->app : n->body, a->w - 2 * x);
		y += (int)(fs * 2.3);
	}
	if (!nn) app_text(a, x, y, (int)(fs * 0.8), FAINT, "nothing new", 0);
}

static void big_view(struct app *a) {
	double u = a->h / 1080.0;
	int m = (int)(60 * u);
	app_text(a, m, m, (int)(54 * u), FG, "Notifications", 0);
	app_text(a, m, m + (int)(76 * u), (int)(24 * u), FAINT,
		nn ? "Click one to open it (its app's default action); × dismisses it." : "Nothing new.", a->w - 2 * m);
	clear_btn.w = 0;
	if (nn) {
		int bw = (int)(200 * u), bh = (int)(56 * u);
		clear_btn.x = a->w - m - bw; clear_btn.y = m; clear_btn.w = bw; clear_btn.h = bh;
		app_widget(a, "notify", WK_BUTTON, W_NORMAL, clear_btn.x, clear_btn.y, bw, bh);
		int tw = app_text_width("Clear all", (int)(26 * u));
		app_text(a, clear_btn.x + (bw - tw) / 2, clear_btn.y + (int)(13 * u), (int)(26 * u), theme_color("notify.button.fg"), "Clear all", 0);
	}
	int y = m + (int)(140 * u), w = a->w - 2 * m, h = (int)(130 * u);
	for (int i = 0; i < nn; i++) {
		struct note *n = &notes[i];
		n->w = 0;
		if (y + h > a->h - m) {
			char more[48];
			snprintf(more, sizeof(more), "and %d more", nn - i);
			app_text(a, m, y, (int)(24 * u), FAINT, more, 0);
			break;
		}
		n->x = m; n->y = y; n->w = w; n->h = h;
		app_widget(a, "notify", WK_ROW, W_NORMAL, m, y, w, h);
		if (n->urgency == 2) app_fill(a, m, y, (int)(6 * u), h, RED);
		int tx = m + (int)(30 * u), tw = w - (int)(140 * u);
		if (n->icon[0]) {
			/* its picture or icon (the bus helper and the icons helper put them in the cache) */
			struct canvas c;
			int is = h - (int)(40 * u);
			cv_image(app_canvas(a, &c), n->icon, n->app[0] ? n->app : n->summary, (struct cbox){ tx, y + (h - is) / 2, is, is }, 1);
			tx += is + (int)(24 * u); tw -= is + (int)(24 * u);
		}
		app_text(a, tx, y + (int)(16 * u), (int)(30 * u), FG, n->summary, tw);
		app_text(a, tx, y + (int)(58 * u), (int)(24 * u), DIM, n->body, tw);
		char meta[200], ag[32];
		age(n->t, ag, sizeof(ag));
		snprintf(meta, sizeof(meta), "%s  ·  %s%s", n->app[0] ? n->app : "app", ag, n->def ? "  ·  click to open" : "");
		app_text(a, tx, y + (int)(94 * u), (int)(20 * u), FAINT, meta, tw);
		n->cs = (int)(64 * u);
		n->cx = m + w - n->cs - (int)(16 * u);
		n->cy = y + (h - n->cs) / 2;
		app_widget(a, "notify", WK_FRAME_BUTTON, W_NORMAL, n->cx, n->cy, n->cs, n->cs);
		int xw = app_text_width("×", (int)(40 * u));
		app_text(a, n->cx + (n->cs - xw) / 2, n->cy + (int)(8 * u), (int)(40 * u), theme_color("notify.dismiss.fg"), "×", 0);
		y += h + (int)(16 * u);
	}
}

static void draw(struct app *a) {
	app_widget(a, "notify", WK_PANEL, W_NORMAL, 0, 0, a->w, a->h);
	app_fill(a, 0, 0, a->w, a->h / 180 > 2 ? a->h / 180 : 2, ACCENT);
	if (app_front(a)) big_view(a);
	else small_view(a);
}

static bool in(int x, int y, int bx, int by, int bw, int bh) {
	return bw > 0 && x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static void click(struct app *a, int x, int y, int button) {
	if (button != BTN_LEFT || !app_front(a)) return;
	char req[64];
	if (in(x, y, clear_btn.x, clear_btn.y, clear_btn.w, clear_btn.h)) { app_send("clear"); return; }
	for (int i = 0; i < nn; i++) {
		struct note *n = &notes[i];
		if (in(x, y, n->cx, n->cy, n->cs, n->cs)) {
			snprintf(req, sizeof(req), "dismiss %u", n->id);
			app_send(req);
			return;
		}
		if (in(x, y, n->x, n->y, n->w, n->h)) {
			snprintf(req, sizeof(req), "%s %u", n->def ? "invoke" : "dismiss", n->id);
			app_send(req);
			return;
		}
	}
}

int main(int argc, char **argv) {
	autom = argc > 1 && !strcmp(argv[1], "--auto");
	static const struct app_ops ops = { .draw = draw, .click = click, .tick_ms = 30000,
		.watch = "watch self notes", .line = on_line };
	return app_run("panorama-notify", "Notifications", &ops, NULL);
}
