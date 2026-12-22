/* Panorama: a canvas (IDEAS 105, THEMING.md layer 2). One drawing
 * interface with two backends: a wlroots render pass (the compositor,
 * canvas_wlr.c) and a pixel buffer (Panorama's own apps; see
 * src/apps/canvas_app.c). A backend gives four primitives; the
 * rest (gradients, bevels, rounded corners, shadows) is built on them in
 * canvas.c, so both backends draw a theme the same way.
 *
 * Coordinates are the backend's pixels (layout coordinates in the
 * compositor, offset by ox/oy); u = pixels per unit at 1080 lines, so
 * theme sizes scale with the screen. No wlroots types here. */
#ifndef PANO_CANVAS_H
#define PANO_CANVAS_H

#include <stdbool.h>
#include <stdint.h>

struct cbox { int x, y, w, h; };
enum calign { ALIGN_LEFT, ALIGN_CENTRE, ALIGN_RIGHT };

struct canvas;
struct canvas_ops {
	void (*rect)(struct canvas *c, struct cbox b, uint32_t argb);
	/* text with its top at y; returns the drawn width; max_w > 0 clips */
	int (*text)(struct canvas *c, const char *s, int px, uint32_t argb, int x, int y, int max_w);
	int (*text_width)(struct canvas *c, const char *s, int px);
	/* an icon by name, a theme image by path, or a letter on a colour */
	void (*image)(struct canvas *c, const char *name, const char *label, struct cbox b, float alpha);
	/* a theme image file (a path): its pixel size (false: not available,
	 * or not yet: the compositor loads through a helper), and a part of
	 * it (src, image pixels) drawn scaled into dst. NULL: no images. */
	bool (*image_size)(struct canvas *c, const char *path, int *w, int *h);
	void (*image_part)(struct canvas *c, const char *path, struct cbox src, struct cbox dst, float alpha);
};

struct canvas {
	const struct canvas_ops *ops;
	void *impl;
	double u;
};

/* primitives */
void cv_rect(struct canvas *c, struct cbox b, uint32_t argb);
int cv_text(struct canvas *c, const char *s, int px, uint32_t argb, int x, int y, int max_w, enum calign a);
int cv_text_width(struct canvas *c, const char *s, int px);
void cv_image(struct canvas *c, const char *name, const char *label, struct cbox b, float alpha);

/* built on them */
void cv_gradient(struct canvas *c, struct cbox b, uint32_t from, uint32_t to, bool vertical);
void cv_gradient_rounded(struct canvas *c, struct cbox b, uint32_t from, uint32_t to, bool vertical, int r);
/* a box with rounded corners (r in pixels; 0: a rect). Rows of rects:
 * fine for panels and buttons, a texture cache later if it shows */
void cv_rounded(struct canvas *c, struct cbox b, int r, uint32_t argb);
/* Windows 95 edges: raised = light top-left, dark bottom-right */
void cv_bevel(struct canvas *c, struct cbox b, bool raised, int w, uint32_t light, uint32_t dark);
void cv_border(struct canvas *c, struct cbox b, int w, uint32_t argb);
/* hard: an offset block; soft: a few growing, fading layers (a stand-in
 * for a blur) */
void cv_shadow(struct canvas *c, struct cbox b, bool soft, int offset, int r, uint32_t argb);
/* a 9-slice image (a widget's image, IDEAS 105): corners a third of the
 * image's shorter side, at their own size times u; edges stretch along,
 * the middle both ways. False: no such image (yet): draw the style. */
bool cv_nine(struct canvas *c, const char *path, struct cbox b);
/* a theme image file stretched over b; false: not available (yet) */
bool cv_picture(struct canvas *c, const char *path, struct cbox b, float alpha);
/* a theme paint key (desktop.background, frame.title_bg ...) in a box */
void cv_paint(struct canvas *c, struct cbox b, const char *key);

/* pixels for theme sizes (px at 1080 lines) */
int cv_px(struct canvas *c, double size);

#endif
