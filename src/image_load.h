/* Panorama: PNG and SVG files to straight RGBA pixels (libpng, nanosvg).
 * Only for separate processes: the icons helper and Panorama's own apps,
 * never the compositor (a bad file must not take the desktop down).
 * One file includes it with IMAGE_LOAD_IMPL defined (nanosvg's code). */
#ifndef PANO_IMAGE_LOAD_H
#define PANO_IMAGE_LOAD_H
#include <math.h>
#include <png.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef IMAGE_LOAD_IMPL
#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#endif
#include <nanosvg.h>
#include <nanosvgrast.h>

struct img { uint32_t w, h; uint8_t *px; };   /* RGBA, straight */

static inline bool load_png(const char *path, struct img *out) {
	png_image img = { .version = PNG_IMAGE_VERSION };
	if (!png_image_begin_read_from_file(&img, path)) return false;
	img.format = PNG_FORMAT_RGBA;
	if (img.width > 4096 || img.height > 4096) { png_image_free(&img); return false; }
	out->px = malloc(PNG_IMAGE_SIZE(img));
	if (!out->px || !png_image_finish_read(&img, NULL, out->px, 0, NULL)) {
		png_image_free(&img);
		free(out->px);
		return false;
	}
	out->w = img.width;
	out->h = img.height;
	return true;
}

static inline bool load_svg(const char *path, int px, struct img *out) {
	NSVGimage *img = nsvgParseFromFile(path, "px", 96);
	if (!img) return false;
	bool ok = false;
	if (strstr(path, "-symbolic")) {
		/* one dark colour: make it ours, light */
		for (NSVGshape *sh = img->shapes; sh; sh = sh->next) {
			if (sh->fill.type == NSVG_PAINT_COLOR) sh->fill.color = (sh->fill.color & 0xff000000) | 0x00f2e6df;
			if (sh->stroke.type == NSVG_PAINT_COLOR) sh->stroke.color = (sh->stroke.color & 0xff000000) | 0x00f2e6df;
		}
	}
	if (img->width > 0 && img->height > 0) {
		double s = px / fmax(img->width, img->height);
		int w = (int)ceil(img->width * s), h = (int)ceil(img->height * s);
		out->px = calloc((size_t)w * h, 4);
		NSVGrasterizer *r = nsvgCreateRasterizer();
		if (out->px && r) {
			nsvgRasterize(r, img, 0, 0, (float)s, out->px, w, h, w * 4);
			out->w = w;
			out->h = h;
			ok = true;
		}
		nsvgDeleteRasterizer(r);
	}
	nsvgDelete(img);
	return ok;
}

static inline bool ends(const char *s, const char *e) {
	size_t a = strlen(s), b = strlen(e);
	return a >= b && strcmp(s + a - b, e) == 0;
}

static inline bool load_path(const char *path, int px, struct img *out) {
	if (access(path, R_OK) != 0) return false;
	if (ends(path, ".svg")) return load_svg(path, px, out);
	if (ends(path, ".png")) return load_png(path, out);
	return false;
}

#endif
