/* panorama-help: the key help as an app of its own (IDEAS 69, 86, 87). As a
 * tile: the key list, as Panorama drew it. In front (click it): the keys,
 * the mouse, and a place for more help (tutorials, how-to search, a local
 * AI helper: later). Keys come from the compositor's own table (keys.h). */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "client.h"
#include "../keys.h"

#define FG theme_color("help.title.fg")
#define DIM theme_color("help.row.fg_dim")
#define ACCENT theme_color("help.panel.accent")

static int fit(struct app *a, int n, char k[][48], const char *const d[], int avail_w, int avail_h, int *kw_out) {
	int px = avail_h / (int)(n * 1.5 + 3);
	for (; px > 6; px--) {
		int kw = 0, dw = 0;
		for (int i = 0; i < n; i++) {
			int w1 = app_text_width(k[i], px), w2 = app_text_width(d[i], px);
			if (w1 > kw) kw = w1;
			if (w2 > dw) dw = w2;
		}
		if (kw + px * 1.5 + dw <= avail_w) { *kw_out = kw; return px; }
	}
	*kw_out = 0;
	return px;
}

static void list(struct app *a, int x, int y, int px, int kw, int n, char k[][48], const char *const d[], int right) {
	for (int i = 0; i < n; i++, y += (int)(px * 1.5)) {
		app_text(a, x, y, px, ACCENT, k[i], 0);
		app_text(a, x + kw + (int)(px * 1.5), y, px, DIM, d[i], right - (x + kw + (int)(px * 1.5)));
	}
}

static void draw(struct app *a) {
	app_widget(a, "help", WK_PANEL, W_NORMAL, 0, 0, a->w, a->h);
	app_fill(a, 0, 0, a->w, a->h / 180 > 2 ? a->h / 180 : 2, ACCENT);
	char k[PANO_NKEYS][48];
	const char *d[PANO_NKEYS];
	for (int i = 0; i < PANO_NKEYS; i++) {
		snprintf(k[i], sizeof(k[i]), "%s+%s", a->modkey, pano_keys[i][0]);
		d[i] = pano_keys[i][1];
	}
	if (!app_front(a)) {
		int pad = (int)(a->h * 0.05), kw;
		int px = fit(a, PANO_NKEYS, k, d, a->w - 2 * pad, a->h - 2 * pad, &kw);
		app_text(a, pad, pad, (int)(px * 1.6), FG, "Panorama keys", 0);
		list(a, pad, pad + px * 3, px, kw, PANO_NKEYS, k, d, a->w - pad);
		return;
	}
	double u = a->h / 1080.0;
	int m = (int)(60 * u), mid = a->w * 56 / 100;
	app_text(a, m, m, (int)(54 * u), FG, "Panorama help", 0);
	app_text(a, m, m + (int)(76 * u), (int)(24 * u), theme_color("help.title.fg_dim"),
		"Every key goes with the modifier; small tiles take no app input: click one to bring it in.", a->w - 2 * m);
	int top = m + (int)(140 * u), kw;
	int px = fit(a, PANO_NKEYS, k, d, mid - m - (int)(40 * u), a->h - top - m, &kw);
	if (px > (int)(30 * u)) px = (int)(30 * u);
	kw = 0;
	for (int i = 0; i < PANO_NKEYS; i++) { int w = app_text_width(k[i], px); if (w > kw) kw = w; }
	list(a, m, top, px, kw, PANO_NKEYS, k, d, mid - (int)(30 * u));
	/* the mouse, and more help */
	int x = mid + (int)(20 * u), y = top;
	char mk[PANO_NMOUSE][48];
	const char *md[PANO_NMOUSE];
	for (int i = 0; i < PANO_NMOUSE; i++) { snprintf(mk[i], sizeof(mk[i]), "%s", pano_mouse[i][0]); md[i] = pano_mouse[i][1]; }
	app_text(a, x, y - (int)(10 * u), (int)(30 * u), FG, "Mouse and always-keys", 0);
	y += (int)(56 * u);
	int mkw = 0;
	for (int i = 0; i < PANO_NMOUSE; i++) { int w = app_text_width(mk[i], px * 9 / 10); if (w > mkw) mkw = w; }
	for (int i = 0; i < PANO_NMOUSE; i++, y += (int)(px * 2.6)) {
		app_text(a, x, y, px * 9 / 10, ACCENT, mk[i], 0);
		app_text(a, x, y + (int)(px * 1.15), px * 8 / 10, DIM, md[i], a->w - m - x);
	}
	y += (int)(30 * u);
	app_text(a, x, y, (int)(30 * u), FG, "More help", 0);
	y += (int)(50 * u);
	static const char *const more[] = { "Video tutorials", "How do I ... ? (search)", "A local AI helper", "Project and source" };
	for (int i = 0; i < 4; i++, y += (int)(64 * u)) {
		app_widget(a, "help", WK_BUTTON, W_DISABLED, x, y, a->w - m - x, (int)(52 * u));
		app_text(a, x + (int)(20 * u), y + (int)(12 * u), (int)(24 * u), theme_color("help.button.disabled.fg"), more[i], a->w - m - x - (int)(140 * u));
		app_text(a, a->w - m - (int)(110 * u), y + (int)(15 * u), (int)(20 * u), theme_color("help.button.disabled.fg"), "coming", 0);
	}
}

int main(void) {
	static const struct app_ops ops = { .draw = draw };
	return app_run("panorama-help", "Panorama help", &ops, NULL);
}
