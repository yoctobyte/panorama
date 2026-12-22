/* panorama-icons: Panorama's icon helper (a separate process: decoding
 * PNG and SVG files from anywhere is exactly what should not run in the
 * compositor).
 *
 * Request on stdin:  icon <px> <name, icon theme/name, or /path>
 * Answer on stdout:  done <px> <name>   (the pixels are in the cache)
 *                    none <px> <name>   (no such icon)
 * Cache: <dir>/<key>.raw: "PIC1", width, height (uint32 each), then
 * premultiplied ARGB8888; written to a temp name, then renamed. Dir and
 * key: icon_cache_path() below, shared with src/icon.c.
 * Lookup: hicolor (PNG at or above the size, else scalable SVG), then
 * pixmaps; "-symbolic" names from Adwaita/Yaru, recoloured light. */
#define _DEFAULT_SOURCE
#include <math.h>
#include <png.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define IMAGE_LOAD_IMPL
#include "../image_load.h"
#include "../icon_cache.h"

/* icon themes (the freedesktop icon theme spec, the parts that matter):
 * index.theme lists its folders with a size and a type; a theme inherits
 * others; hicolor comes last. A theme is read once. */
struct tdir { char *sub; int size, min, max, thr; char type; };   /* F(ixed) S(calable) T(hreshold) */
struct itheme { char name[64]; char base[400]; struct tdir *d; int nd; char inherits[256]; bool ok; };
static struct itheme themes[8];
static int nthemes;

static bool theme_base(const char *name, char *out, size_t n) {
	const char *home = getenv("HOME");
	const char *xdd = getenv("XDG_DATA_DIRS");
	char roots[8][300];
	int nr = 0;
	if (home) {
		snprintf(roots[nr++], sizeof(roots[0]), "%s/.local/share/icons", home);
		snprintf(roots[nr++], sizeof(roots[0]), "%s/.icons", home);
	}
	char dd[1024];
	snprintf(dd, sizeof(dd), "%s", xdd && *xdd ? xdd : "/usr/local/share:/usr/share");
	for (char *s = strtok(dd, ":"); s && nr < 8; s = strtok(NULL, ":")) snprintf(roots[nr++], sizeof(roots[0]), "%s/icons", s);
	for (int i = 0; i < nr; i++) {
		char p[700];
		snprintf(p, sizeof(p), "%s/%s/index.theme", roots[i], name);
		if (access(p, R_OK) == 0) { snprintf(out, n, "%s/%s", roots[i], name); return true; }
	}
	return false;
}

static struct itheme *theme_get(const char *name) {
	for (int i = 0; i < nthemes; i++) if (!strcmp(themes[i].name, name)) return &themes[i];
	if (nthemes == (int)(sizeof(themes) / sizeof(themes[0])) || strlen(name) >= sizeof(themes[0].name)) return NULL;
	struct itheme *t = &themes[nthemes++];
	memset(t, 0, sizeof(*t));
	snprintf(t->name, sizeof(t->name), "%s", name);
	if (!theme_base(name, t->base, sizeof(t->base))) return t;
	char p[500];
	snprintf(p, sizeof(p), "%s/index.theme", t->base);
	FILE *f = fopen(p, "r");
	if (!f) return t;
	static char line[65536];
	struct tdir *cur = NULL;
	bool in_main = false;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[') {
			char *e = strchr(line, ']');
			if (!e) continue;
			*e = 0;
			in_main = !strcmp(line + 1, "Icon Theme");
			cur = NULL;
			for (int i = 0; i < t->nd; i++) if (!strcmp(t->d[i].sub, line + 1)) { cur = &t->d[i]; break; }
			continue;
		}
		char *eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		const char *k = line, *v = eq + 1;
		if (in_main && !strcmp(k, "Inherits")) snprintf(t->inherits, sizeof(t->inherits), "%s", v);
		else if (in_main && !strcmp(k, "Directories") && !t->d) {
			int n = 1;
			for (const char *c = v; *c; c++) n += *c == ',';
			t->d = calloc((size_t)n, sizeof(*t->d));
			char *dup = strdup(v);
			for (char *s = strtok(dup, ","); s && t->d; s = strtok(NULL, ",")) {
				if (!*s) continue;
				t->d[t->nd++] = (struct tdir){ strdup(s), 0, 0, 0, 2, 'T' };
			}
			free(dup);
		} else if (cur) {
			if (!strcmp(k, "Size")) cur->size = atoi(v);
			else if (!strcmp(k, "MinSize")) cur->min = atoi(v);
			else if (!strcmp(k, "MaxSize")) cur->max = atoi(v);
			else if (!strcmp(k, "Threshold")) cur->thr = atoi(v);
			else if (!strcmp(k, "Scale") && atoi(v) > 1) cur->size = 0;   /* @2x folders: not ours */
			else if (!strcmp(k, "Type")) cur->type = v[0];
		}
	}
	fclose(f);
	for (int i = 0; i < t->nd; i++) {
		if (!t->d[i].min) t->d[i].min = t->d[i].size;
		if (!t->d[i].max) t->d[i].max = t->d[i].size;
	}
	t->ok = t->nd > 0;
	return t;
}

/* how far a folder is from the size wanted (the spec's distance); a
 * larger icon scales down better than a smaller one up */
static int dir_distance(const struct tdir *d, int px) {
	switch (d->type) {
	case 'F': return abs(d->size - px);
	case 'S': return px < d->min ? d->min - px : px > d->max ? px - d->max : 0;
	default:
		if (px < d->size - d->thr) return d->size - d->thr - px;
		if (px > d->size + d->thr) return px - d->size - d->thr;
		return 0;
	}
}

static const int *sort_px;
static const struct tdir *sort_dirs;
static int by_distance(const void *a, const void *b) {
	const struct tdir *x = &sort_dirs[*(const int *)a], *y = &sort_dirs[*(const int *)b];
	int dx = dir_distance(x, *sort_px), dy = dir_distance(y, *sort_px);
	if (dx != dy) return dx - dy;
	return y->size - x->size;
}

static bool in_theme(const char *theme, const char *name, int px, struct img *out, int depth) {
	struct itheme *t = depth < 6 ? theme_get(theme) : NULL;
	if (!t || !t->ok) return false;
	int *order = malloc(sizeof(int) * (size_t)t->nd), n = 0;
	if (!order) return false;
	for (int i = 0; i < t->nd; i++) if (t->d[i].size > 0) order[n++] = i;
	sort_px = &px; sort_dirs = t->d;
	qsort(order, (size_t)n, sizeof(int), by_distance);
	char path[900];
	bool ok = false;
	for (int i = 0; i < n && !ok; i++) {
		const struct tdir *d = &t->d[order[i]];
		snprintf(path, sizeof(path), "%s/%s/%s.png", t->base, d->sub, name);
		ok = load_path(path, px, out);
		if (!ok) {
			snprintf(path, sizeof(path), "%s/%s/%s.svg", t->base, d->sub, name);
			ok = load_path(path, px, out);
		}
	}
	free(order);
	if (ok) return true;
	/* then what it inherits (hicolor is searched by the caller, last) */
	char inh[256];
	snprintf(inh, sizeof(inh), "%s", t->inherits);
	char *save = NULL;
	for (char *s = strtok_r(inh, ",", &save); s; s = strtok_r(NULL, ",", &save))
		if (strcmp(s, "hicolor") && in_theme(s, name, px, out, depth + 1)) return true;
	return false;
}

static bool find_symbolic(const char *name, int px, struct img *out) {
	static const char *dirs[] = { "/usr/share/icons/Adwaita/symbolic", "/usr/share/icons/Yaru/scalable" };
	static const char *cats[] = { "status", "devices", "actions", "apps", "places", "legacy" };
	char path[600];
	for (size_t d = 0; d < sizeof(dirs) / sizeof(dirs[0]); d++) {
		for (size_t c = 0; c < sizeof(cats) / sizeof(cats[0]); c++) {
			snprintf(path, sizeof(path), "%s/%s/%s.svg", dirs[d], cats[c], name);
			if (load_path(path, px, out)) return true;
		}
	}
	return false;
}

static bool find(const char *name, int px, struct img *out) {
	if (name[0] == '/') return load_path(name, px, out);
	/* <icon theme>/<name>: that theme (and what it inherits) first */
	const char *slash = strchr(name, '/');
	if (slash) {
		char theme[64];
		snprintf(theme, sizeof(theme), "%.*s", (int)(slash - name), name);
		if (!strchr(slash + 1, '/') && (in_theme(theme, slash + 1, px, out, 0) || find(slash + 1, px, out))) return true;
		return false;
	}
	if (ends(name, "-symbolic")) return find_symbolic(name, px, out);
	static const int sizes[] = { 16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256, 512 };
	const char *home = getenv("HOME");
	char roots[3][256];
	int nr = 0;
	if (home) snprintf(roots[nr++], sizeof(roots[0]), "%s/.local/share/icons/hicolor", home);
	snprintf(roots[nr++], sizeof(roots[0]), "/usr/share/icons/hicolor");
	snprintf(roots[nr++], sizeof(roots[0]), "/var/lib/flatpak/exports/share/icons/hicolor");
	char path[600];
	int n = sizeof(sizes) / sizeof(sizes[0]);
	for (int r = 0; r < nr; r++) {
		for (int i = 0; i < n; i++) {
			if (sizes[i] < px && sizes[i] != sizes[n - 1]) continue;
			snprintf(path, sizeof(path), "%s/%dx%d/apps/%s.png", roots[r], sizes[i], sizes[i], name);
			if (load_path(path, px, out)) return true;
		}
		snprintf(path, sizeof(path), "%s/scalable/apps/%s.svg", roots[r], name);
		if (load_path(path, px, out)) return true;
		for (int i = n - 1; i >= 0; i--) {
			snprintf(path, sizeof(path), "%s/%dx%d/apps/%s.png", roots[r], sizes[i], sizes[i], name);
			if (load_path(path, px, out)) return true;
		}
	}
	const char *ext[] = { "svg", "png" };
	for (int e = 0; e < 2; e++) {
		snprintf(path, sizeof(path), "/usr/share/pixmaps/%s.%s", name, ext[e]);
		if (load_path(path, px, out)) return true;
	}
	return false;
}

static bool save(const char *path, struct img *im) {
	char tmp[PATH_MAX_ICON + 16];
	snprintf(tmp, sizeof(tmp), "%s.%d", path, (int)getpid());
	FILE *f = fopen(tmp, "wb");
	if (!f) return false;
	uint32_t hdr[3];
	memcpy(&hdr[0], "PIC1", 4);
	hdr[1] = im->w;
	hdr[2] = im->h;
	fwrite(hdr, 4, 3, f);
	/* RGBA straight -> premultiplied ARGB8888 (little endian: B G R A) */
	for (size_t i = 0; i < (size_t)im->w * im->h; i++) {
		uint8_t *p = im->px + i * 4;
		uint32_t a = p[3];
		uint32_t v = a << 24 | (p[0] * a / 255) << 16 | (p[1] * a / 255) << 8 | (p[2] * a / 255);
		fwrite(&v, 4, 1, f);
	}
	bool ok = fclose(f) == 0;
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

int main(void) {
	signal(SIGPIPE, SIG_DFL);
	char dir[PATH_MAX_ICON];
	icon_cache_dir(dir, sizeof(dir));
	char line[2048];
	while (fgets(line, sizeof(line), stdin)) {
		line[strcspn(line, "\n")] = 0;
		int px = 0, off = 0;
		if (sscanf(line, "icon %d %n", &px, &off) != 1 || off <= 0 || px <= 0 || px > 1024) continue;
		const char *name = line + off;
		char path[PATH_MAX_ICON];
		icon_cache_path(dir, name, px, path, sizeof(path));
		struct img im = {0};
		bool ok = find(name, px, &im) && save(path, &im);
		free(im.px);
		printf("%s %d %s\n", ok ? "done" : "none", px, name);
		fflush(stdout);
	}
	return 0;
}
