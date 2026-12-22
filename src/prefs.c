/* Panorama: an app's size and place, remembered (IDEAS 17, 21). In the
 * free layout an app reopens where it last was, as big as it last was:
 * learnt when it closes and after it is moved or resized. "Keep this size
 * and place" (window menu) pins it: then learning leaves it alone. Kept
 * as fractions of the screen, so it fits any screen; per app id. The grid
 * keeps its own rule: a new app takes the front (34).
 * File: next to the settings, $XDG_CONFIG_HOME/panorama/apps
 * (~/.config/panorama/apps): pins are preferences, and tests keep their
 * own config folder. Lines: app_id<TAB>pinned<TAB>x y w h (fractions). */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <wlr/util/log.h>
#include "panorama.h"
#include "prefs.h"

#define MAXP 256
static struct pref { char id[128]; bool pinned; double x, y, w, h; } P[MAXP];
static int np;
static bool loaded;

static void file(char *out, size_t n, bool dir) {
	const char *st = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	char base[4096];
	if (st && *st) snprintf(base, sizeof(base), "%s/panorama", st);
	else snprintf(base, sizeof(base), "%s/.config/panorama", home ? home : "");
	if (dir) snprintf(out, n, "%s", base);
	else snprintf(out, n, "%s/apps", base);
}

static void load(void) {
	loaded = true;
	char p[4200];
	file(p, sizeof(p), false);
	FILE *f = fopen(p, "r");
	if (!f) return;
	char line[512];
	while (np < MAXP && fgets(line, sizeof(line), f)) {
		struct pref *e = &P[np];
		char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
		if (!t2 || t1 - line >= (long)sizeof(e->id)) continue;
		snprintf(e->id, sizeof(e->id), "%.*s", (int)(t1 - line), line);
		e->pinned = t1[1] == '1';
		if (sscanf(t2 + 1, "%lf %lf %lf %lf", &e->x, &e->y, &e->w, &e->h) != 4) continue;
		if (e->w < 0.05 || e->h < 0.05 || e->w > 1 || e->h > 1) continue;
		np++;
	}
	fclose(f);
}

static void save(void) {
	char d[4200], p[4200], tmp[4300];
	file(d, sizeof(d), true);
	file(p, sizeof(p), false);
	/* make the folder when missing */
	for (char *s = d + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(d, 0755); *s = '/'; }
	mkdir(d, 0755);
	snprintf(tmp, sizeof(tmp), "%s.tmp", p);
	FILE *f = fopen(tmp, "w");
	if (!f) { wlr_log(WLR_ERROR, "app sizes: %s: %s", tmp, strerror(errno)); return; }
	for (int i = 0; i < np; i++)
		fprintf(f, "%s\t%d\t%.4f %.4f %.4f %.4f\n", P[i].id, P[i].pinned, P[i].x, P[i].y, P[i].w, P[i].h);
	if (fclose(f) == 0) rename(tmp, p);
}

static struct pref *find(const char *id, bool make) {
	if (!loaded) load();
	if (!id || !*id || strlen(id) >= sizeof(P[0].id) || strchr(id, '\t') || strchr(id, '\n')) return NULL;
	for (int i = 0; i < np; i++) if (!strcmp(P[i].id, id)) return &P[i];
	if (!make) return NULL;
	if (np == MAXP) {   /* full: the oldest learnt (unpinned) one goes */
		int i = 0;
		while (i < np && P[i].pinned) i++;
		if (i == np) return NULL;
		memmove(&P[i], &P[i + 1], sizeof(P[0]) * (size_t)(np - i - 1));
		np--;
	}
	struct pref *e = &P[np++];
	memset(e, 0, sizeof(*e));
	snprintf(e->id, sizeof(e->id), "%s", id);
	return e;
}

static bool to_frac(struct pano_rect r, struct wlr_box sb, double f[4]) {
	if (sb.width <= 0 || sb.height <= 0 || r.w <= 0 || r.h <= 0) return false;
	f[0] = (r.x - sb.x) / sb.width; f[1] = (r.y - sb.y) / sb.height;
	f[2] = r.w / sb.width; f[3] = r.h / sb.height;
	return f[2] >= 0.05 && f[3] >= 0.05;
}

void prefs_learn(const char *app_id, struct pano_rect r, struct wlr_box sb) {
	double f[4];
	if (!to_frac(r, sb, f)) return;
	struct pref *e = find(app_id, true);
	if (!e || e->pinned) return;
	if (e->x == f[0] && e->y == f[1] && e->w == f[2] && e->h == f[3]) return;
	e->x = f[0]; e->y = f[1]; e->w = f[2]; e->h = f[3];
	save();
}

void prefs_pin(const char *app_id, bool on, struct pano_rect r, struct wlr_box sb) {
	double f[4];
	struct pref *e = find(app_id, on);
	if (!e) return;
	if (on && to_frac(r, sb, f)) { e->x = f[0]; e->y = f[1]; e->w = f[2]; e->h = f[3]; }
	e->pinned = on;
	save();
}

bool prefs_pinned(const char *app_id) {
	struct pref *e = find(app_id, false);
	return e && e->pinned;
}

bool prefs_get(const char *app_id, struct wlr_box sb, struct pano_rect *out) {
	struct pref *e = find(app_id, false);
	if (!e) return false;
	double w = e->w > 1 ? 1 : e->w, h = e->h > 1 ? 1 : e->h;
	/* on the screen whatever its size: kept inside */
	double x = e->x < 0 ? 0 : e->x + w > 1 ? 1 - w : e->x;
	double y = e->y < 0 ? 0 : e->y + h > 1 ? 1 - h : e->y;
	*out = (struct pano_rect){ sb.x + x * sb.width, sb.y + y * sb.height, w * sb.width, h * sb.height };
	return true;
}

void prefs_learn_window(struct pano_window *w) {
	struct wlr_box sb;
	if (!w || !w->sh || !w->sh->free_mode || !w->has_free || !shell_box(w->sh, &sb)) return;
	prefs_learn(win_app_id(w), w->free, sb);
}
