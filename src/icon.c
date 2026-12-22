/* Panorama: app icons, read from the panorama-icons helper's cache.
 * The compositor never decodes an image file itself: it asks the helper
 * (src/helpers/icons.c) and reads back raw pixels with a fixed, checked
 * header. Until an icon is ready (or if there is none, or the helper is
 * down) the caller draws a letter on a colour. */
#include <drm_fourcc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/util/log.h>
#include "helper.h"
#include "icon.h"
#include "icon_cache.h"
#include "panorama.h"
#include "theme.h"
#include <sys/stat.h>

static struct wlr_renderer *rend;
static struct helper *helper;
static struct pano_server *srv;
static char dir[PATH_MAX_ICON];

enum state { EMPTY, PENDING, READY, NONE };
#define CACHE 128
static struct {
	char name[256];
	int px;
	enum state st;
	struct wlr_texture *tex;
	uint64_t asked_ms;
	bool for_app;           /* one of Panorama's apps asked: tell them when it is there */
} cache[CACHE];
static unsigned app_gen;
static int next_slot;

static struct wlr_texture *read_raw(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	uint32_t hdr[3];
	struct wlr_texture *t = NULL;
	if (fread(hdr, 4, 3, f) == 3 && !memcmp(&hdr[0], "PIC1", 4) &&
			hdr[1] > 0 && hdr[2] > 0 && hdr[1] <= 2048 && hdr[2] <= 2048) {
		size_t n = (size_t)hdr[1] * hdr[2] * 4;
		uint8_t *px = malloc(n);
		if (px && fread(px, 1, n, f) == n) {
			t = wlr_texture_from_pixels(rend, DRM_FORMAT_ARGB8888, hdr[1] * 4, hdr[1], hdr[2], px);
		}
		free(px);
	}
	fclose(f);
	return t;
}

static void on_line(const char *line, void *data) {
	int px = 0, off = 0;
	bool done = sscanf(line, "done %d %n", &px, &off) == 1 && off > 0;
	bool none = !done && sscanf(line, "none %d %n", &px, &off) == 1 && off > 0;
	if (!done && !none) return;
	const char *name = line + off;
	for (int i = 0; i < CACHE; i++) {
		if (cache[i].st != PENDING || cache[i].px != px || strcmp(cache[i].name, name)) continue;
		cache[i].st = done ? EMPTY : NONE;   /* EMPTY: read the file at the next frame */
		if (done) {
			char path[PATH_MAX_ICON];
			icon_cache_path(dir, name, px, path, sizeof(path));
			cache[i].tex = read_raw(path);
			cache[i].st = cache[i].tex ? READY : NONE;
		}
		if (cache[i].for_app) { cache[i].for_app = false; app_gen++; state_changed(srv); }
	}
	server_schedule_frame(srv);
}

static void on_state(bool up, void *data) {
	if (!up) return;
	/* (re)started: ask again for what was pending */
	for (int i = 0; i < CACHE; i++) if (cache[i].st == PENDING) cache[i].st = EMPTY;
	server_schedule_frame(srv);
}

void icon_set_renderer(struct wlr_renderer *renderer) {
	for (int i = 0; i < CACHE; i++) {
		if (cache[i].tex) wlr_texture_destroy(cache[i].tex);
		cache[i].tex = NULL;
		if (cache[i].st == READY) cache[i].st = EMPTY;
	}
	rend = renderer;
}

void icon_init(struct pano_server *server) {
	srv = server;
	rend = server->renderer;
	icon_cache_dir(dir, sizeof(dir));
	helper = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-icons", on_line, on_state, NULL);
}

/* a theme image's cached pixels are older than the file: decode again */
static bool stale(const char *name, const char *raw) {
	struct stat a, b;
	return name[0] == '/' && (stat(name, &a) || stat(raw, &b) || a.st_mtime >= b.st_mtime);
}

static struct wlr_texture *lookup(const char *name, int px, bool keyed, bool for_app);

struct wlr_texture *icon_get(const char *name, int px) { return lookup(name, px, false, false); }

unsigned icon_app_generation(void) { return app_gen; }

void icon_fetch(const char *key, int px) {
	if (lookup(key, px, true, true)) { app_gen++; state_changed(srv); }   /* there already (the app looked too early) */
}

static struct wlr_texture *lookup(const char *name, int px, bool keyed, bool for_app) {
	if (!rend || !name || !*name || px <= 0 || strlen(name) > 250 || strchr(name, '\n')) return NULL;
	/* a new theme (or the same, edited): its images and icon theme anew */
	static unsigned gen;
	static char ith[64];
	if (gen != theme_generation()) {
		gen = theme_generation();
		snprintf(ith, sizeof(ith), "%s", theme_str("apps.icon_theme"));
		for (int i = 0; i < CACHE; i++)
			if (cache[i].name[0] == '/' && cache[i].st != PENDING) {
				if (cache[i].tex) wlr_texture_destroy(cache[i].tex);
				cache[i].tex = NULL;
				cache[i].st = EMPTY;
			}
	}
	char keybuf[330];
	if (!keyed) name = icon_key(name, ith, keybuf, sizeof(keybuf));
	if (strlen(name) > 250) return NULL;
	/* sizes in steps, so a sliding bar does not ask for every pixel size */
	int want = px <= 48 ? 48 : px <= 96 ? 96 : px <= 192 ? 192 : 256;
	if (name[0] == '/' && px > 256) want = px <= 512 ? 512 : 1024;   /* theme images (105) */
	int i;
	for (i = 0; i < CACHE; i++) {
		if (cache[i].st != EMPTY && cache[i].px == want && strcmp(cache[i].name, name) == 0) break;
		if (cache[i].st == EMPTY && cache[i].px == want && strcmp(cache[i].name, name) == 0) break;
	}
	if (i == CACHE) {
		i = next_slot;
		next_slot = (next_slot + 1) % CACHE;
		if (cache[i].tex) wlr_texture_destroy(cache[i].tex);
		cache[i].tex = NULL;
		snprintf(cache[i].name, sizeof(cache[i].name), "%s", name);
		cache[i].px = want;
		cache[i].st = EMPTY;
		cache[i].for_app = false;
	}
	if (for_app && cache[i].st == PENDING) cache[i].for_app = true;
	if (cache[i].st == EMPTY) {
		/* already in the cache dir (an earlier run)? */
		char path[PATH_MAX_ICON];
		icon_cache_path(dir, name, want, path, sizeof(path));
		cache[i].tex = stale(name, path) ? NULL : read_raw(path);
		if (cache[i].tex) {
			cache[i].st = READY;
		} else if (helper_up(helper)) {
			char req[300];
			snprintf(req, sizeof(req), "icon %d %s", want, name);
			helper_send(helper, req);
			cache[i].st = PENDING;
			cache[i].for_app |= for_app;
			cache[i].asked_ms = now_ms();
		}
	} else if (cache[i].st == PENDING && now_ms() - cache[i].asked_ms > 5000) {
		cache[i].st = EMPTY;   /* lost (the helper restarted?): ask again */
	}
	return cache[i].st == READY ? cache[i].tex : NULL;
}
