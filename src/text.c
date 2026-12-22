/* Panorama: text, KISS. See text.h.
 * One font (PANORAMA_FONT, or the first of a few usual paths), freetype
 * only: no fontconfig; harfbuzz shapes text beyond Latin (shape.h). */
#define _DEFAULT_SOURCE   /* d_type */
#include <drm_fourcc.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdlib.h>
#include <dirent.h>
#include <limits.h>
#include <string.h>
#include <unistd.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/util/log.h>
#include "text.h"
#include "fontpath.h"
#include "shape.h"

static FT_Library ft;
static FT_Face face;
static struct wlr_renderer *rend;

#define CACHE 128
static struct entry {
	char *s;
	int px;
	uint32_t argb;
	struct wlr_texture *tex;
	int age;
} cache[CACHE];

void text_set_renderer(struct wlr_renderer *renderer) {
	for (int i = 0; i < CACHE; i++) {
		if (cache[i].tex) wlr_texture_destroy(cache[i].tex);
		cache[i].tex = NULL;
		free(cache[i].s);
		cache[i].s = NULL;
	}
	rend = renderer;
}

static char font_file[PATH_MAX];
static void wcache_clear(void);

/* the theme's font (105): a new face, and nothing cached from the old one */
void text_set_font(const char *want, const char *theme_dir) {
	char path[PATH_MAX];
	bool searched;
	if (!ft || !font_for(want, theme_dir, path, sizeof(path), &searched) || !strcmp(path, font_file)) return;
	FT_Face nf;
	if (FT_New_Face(ft, path, 0, &nf)) {
		wlr_log(WLR_ERROR, "font: %s: cannot be read; keeping %s", path, font_file);
		return;
	}
	if (face) FT_Done_Face(face);
	face = nf;
	snprintf(font_file, sizeof(font_file), "%s", path);
	text_set_renderer(rend);
	wcache_clear();
	wlr_log(WLR_INFO, "font: %s%s", path, searched ? " (found by search)" : "");
}

bool text_init(struct wlr_renderer *renderer) {
	rend = renderer;
	if (FT_Init_FreeType(&ft)) return false;
	char path[PATH_MAX];
	bool searched;
	if (font_path(path, sizeof(path), &searched) && FT_New_Face(ft, path, 0, &face) == 0) {
		snprintf(font_file, sizeof(font_file), "%s", path);
		wlr_log(WLR_INFO, "font: %s%s", path, searched ? " (found by search)" : "");
		return true;
	}
	wlr_log(WLR_ERROR, "no font found (set PANORAMA_FONT)");
	return false;
}

static uint32_t next_cp(const unsigned char **p) {
	const unsigned char *s = *p;
	uint32_t c = *s++;
	int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
	if (extra) c &= 0x3f >> extra;
	while (extra-- && (*s & 0xc0) == 0x80) c = (c << 6) | (*s++ & 0x3f);
	*p = s;
	return c;
}

static void draw_bitmap(FT_Bitmap *bm, int x0, int y0, uint32_t argb, uint32_t *buf, int bw, int bh) {
	uint32_t a = argb >> 24, r = (argb >> 16) & 0xff, g = (argb >> 8) & 0xff, b = argb & 0xff;
	for (unsigned yy = 0; yy < bm->rows; yy++) {
		int y = y0 + (int)yy;
		if (y < 0 || y >= bh) continue;
		for (unsigned xx = 0; xx < bm->width; xx++) {
			int x = x0 + (int)xx;
			if (x < 0 || x >= bw) continue;
			uint32_t cov = bm->buffer[yy * bm->pitch + xx] * a / 255;
			if (!cov) continue;
			uint32_t *d = &buf[y * bw + x];
			uint32_t da = *d >> 24;
			uint32_t na = cov + da * (255 - cov) / 255;
			uint32_t nr = r * cov / 255 + ((*d >> 16) & 0xff) * (255 - cov) / 255;
			uint32_t ng = g * cov / 255 + ((*d >> 8) & 0xff) * (255 - cov) / 255;
			uint32_t nb = b * cov / 255 + (*d & 0xff) * (255 - cov) / 255;
			*d = na << 24 | nr << 16 | ng << 8 | nb;
		}
	}
}

/* Lay the text out; if buf, draw it there (premultiplied ARGB). */
static int layout(const char *utf8, int px, uint32_t argb, uint32_t *buf, int bw, int bh) {
	FT_Set_Pixel_Sizes(face, 0, px);
	int ascent = (int)(face->size->metrics.ascender >> 6);
	struct shaped *sg;
	int ns = shape_needed(utf8) ? shape(face, px, utf8, &sg) : -1;
	if (ns >= 0) {   /* beyond Latin: fallback fonts, harfbuzz (shape.h); 26.6 */
		int p26 = 0;
		for (int i = 0; i < ns; i++) {
			if (buf && !FT_Load_Glyph(sg[i].face, sg[i].gi, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT)) {
				FT_GlyphSlot gs = sg[i].face->glyph;
				draw_bitmap(&gs->bitmap, ((p26 + sg[i].dx + 32) >> 6) + gs->bitmap_left,
					ascent - ((sg[i].dy + 32) >> 6) - gs->bitmap_top, argb, buf, bw, bh);
			}
			p26 += sg[i].adv;
		}
		free(sg);
		return (p26 + 63) >> 6;
	}
	int pen = 0, prev = 0;
	bool kern = FT_HAS_KERNING(face);
	const unsigned char *p = (const unsigned char *)utf8;
	while (*p) {
		uint32_t cp = next_cp(&p);
		int gi = FT_Get_Char_Index(face, cp);
		if (kern && prev && gi) {
			FT_Vector d;
			FT_Get_Kerning(face, prev, gi, FT_KERNING_DEFAULT, &d);
			pen += d.x >> 6;
		}
		/* light hinting: the font's own hinting program (TT_RunIns) cost
		 * most of a 4K frame; at these sizes light looks the same */
		if (FT_Load_Glyph(face, gi, (buf ? FT_LOAD_RENDER : 0) | FT_LOAD_TARGET_LIGHT)) continue;
		FT_GlyphSlot gs = face->glyph;
		if (buf) draw_bitmap(&gs->bitmap, pen + gs->bitmap_left, ascent - gs->bitmap_top, argb, buf, bw, bh);
		pen += gs->advance.x >> 6;
		prev = gi;
	}
	return pen;
}

/* Widths are asked for every frame (bars, tiles): remembered, by text
 * and size, in a small direct-mapped table. */
#define WCACHE 1024
static struct wentry { char *s; int px, w; } wcache[WCACHE];

static void wcache_clear(void) {
	for (int i = 0; i < WCACHE; i++) { free(wcache[i].s); wcache[i].s = NULL; }
}

int text_width(const char *utf8, int px) {
	if (!face || px <= 0) return 0;
	uint32_t h = 2166136261u ^ (uint32_t)px;
	for (const unsigned char *p = (const unsigned char *)utf8; *p; p++) h = (h ^ *p) * 16777619u;
	struct wentry *e = &wcache[h % WCACHE];
	if (e->s && e->px == px && strcmp(e->s, utf8) == 0) return e->w;
	int w = layout(utf8, px, 0, NULL, 0, 0);
	free(e->s);
	*e = (struct wentry){ strdup(utf8), px, w };
	return w;
}

struct wlr_texture *text_get(const char *utf8, int px, uint32_t argb) {
	if (!face || !*utf8 || px <= 0) return NULL;
	int free_slot = -1, oldest = 0;
	for (int i = 0; i < CACHE; i++) {
		if (cache[i].s && cache[i].px == px && cache[i].argb == argb && strcmp(cache[i].s, utf8) == 0) {
			cache[i].age = 0;
			return cache[i].tex;
		}
		if (!cache[i].s && free_slot < 0) free_slot = i;
		if (cache[i].age > cache[oldest].age) oldest = i;
	}
	int w = text_width(utf8, px);
	FT_Set_Pixel_Sizes(face, 0, px);
	int h = (int)((face->size->metrics.ascender - face->size->metrics.descender) >> 6);
	if (w <= 0 || h <= 0) return NULL;
	uint32_t *buf = calloc((size_t)w * h, 4);
	layout(utf8, px, argb, buf, w, h);
	struct wlr_texture *tex = wlr_texture_from_pixels(rend, DRM_FORMAT_ARGB8888, w * 4, w, h, buf);
	free(buf);
	if (!tex) return NULL;
	int slot = free_slot >= 0 ? free_slot : oldest;
	if (cache[slot].s) {
		free(cache[slot].s);
		wlr_texture_destroy(cache[slot].tex);
	}
	cache[slot] = (struct entry){ strdup(utf8), px, argb, tex, 0 };
	return tex;
}

void text_frame_end(void) {
	for (int i = 0; i < CACHE; i++) {
		if (!cache[i].s) continue;
		if (++cache[i].age > 600) {   /* ~10 s unused at 60 Hz */
			free(cache[i].s);
			wlr_texture_destroy(cache[i].tex);
			cache[i] = (struct entry){0};
		}
	}
}
