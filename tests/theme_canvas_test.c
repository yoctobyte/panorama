/* Theme drawing contracts, independent of wlroots and the GPU. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/widget.h"

#define SIDE 100
static uint32_t pixels[SIDE * SIDE];
static void rect(struct canvas *c, struct cbox b, uint32_t col) {
	(void)c;
	assert(b.x >= 0 && b.y >= 0 && b.x + b.w <= SIDE && b.y + b.h <= SIDE);
	for (int y = b.y; y < b.y + b.h; y++)
		for (int x = b.x; x < b.x + b.w; x++) pixels[y * SIDE + x] = col;
}
static const struct canvas_ops ops = { .rect = rect };
static struct canvas canvas = { &ops, NULL, 1 };

static void gradients(void) {
	uint32_t square[SIDE * SIDE];
	struct cbox b = { 5, 5, 89, 79 };
	for (int vertical = 0; vertical <= 1; vertical++) {
		memset(pixels, 0, sizeof(pixels));
		cv_gradient(&canvas, b, 0xff102030, 0xffa0b0c0, vertical);
		memcpy(square, pixels, sizeof(square));
		memset(pixels, 0, sizeof(pixels));
		cv_gradient_rounded(&canvas, b, 0xff102030, 0xffa0b0c0, vertical, 0);
		assert(!memcmp(square, pixels, sizeof(square)));
		memset(pixels, 0, sizeof(pixels));
		cv_gradient_rounded(&canvas, b, 0xff102030, 0xffa0b0c0, vertical, 12);
		assert(pixels[5 * SIDE + 5] == 0);
		assert(pixels[5 * SIDE + 50] != 0);
		assert(pixels[83 * SIDE + 93] == 0);
		/* Clipping cannot change the gradient inside the rounded box. */
		for (int i = 0; i < SIDE * SIDE; i++)
			if (pixels[i]) assert(pixels[i] == square[i]);
	}
	puts("ok   rounded gradients: clipped corners, unchanged interior and zero-radius pixels");
}

static void scrollbars(void) {
	assert(theme_load("builtin"));
	for (int vertical = 0; vertical <= 1; vertical++) {
		struct cbox b = { 10, 10, vertical ? 10 : 80, vertical ? 80 : 10 };
		memset(pixels, 0, sizeof(pixels));
		widget_scrollbar(&canvas, NULL, b, 1, .7, W_NORMAL);
		int drawn = 0;
		for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
			if (!pixels[y * SIDE + x]) continue;
			assert(x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h);
			drawn++;
		}
		assert(drawn > 0);
	}
	memset(pixels, 0, sizeof(pixels));
	widget_scrollbar(&canvas, NULL, (struct cbox){ 10, 10, 4, 2 }, 8, 4, W_NORMAL);
	assert(pixels[10 * SIDE + 14] == 0); /* minimum thumb also fits a tiny track */
	puts("ok   scrollbar: thumb stays inside vertical, horizontal and tiny tracks");
}

/* a 30x30 image: corners stay 10 units, edges and middle stretch */
static struct cbox parts_src[16], parts_dst[16];
static int nparts;
static bool isize(struct canvas *c, const char *path, int *w, int *h) { *w = 30; *h = 30; return true; }
static void ipart(struct canvas *c, const char *path, struct cbox s, struct cbox d, float a) {
	assert(nparts < 16);
	parts_src[nparts] = s; parts_dst[nparts++] = d;
}

static void nine_slice(void) {
	static const struct canvas_ops iops = { .rect = rect, .image_size = isize, .image_part = ipart };
	struct canvas ic = { &iops, NULL, 1.5 };
	assert(cv_nine(&ic, "/x.png", (struct cbox){ 0, 0, 100, 60 }));
	assert(nparts == 9);
	/* corners: 10 image pixels at 15 screen pixels; the middle gets the rest */
	assert(parts_src[0].w == 10 && parts_dst[0].w == 15 && parts_dst[0].h == 15);
	assert(parts_dst[4].x == 15 && parts_dst[4].w == 70 && parts_dst[4].h == 30);
	assert(parts_dst[8].x + parts_dst[8].w == 100 && parts_dst[8].y + parts_dst[8].h == 60);
	/* a box smaller than two corners: corners shrink, nothing empty is drawn */
	nparts = 0;
	assert(cv_nine(&ic, "/x.png", (struct cbox){ 0, 0, 20, 20 }));
	for (int i = 0; i < nparts; i++) assert(parts_dst[i].w > 0 && parts_dst[i].h > 0 && parts_dst[i].x + parts_dst[i].w <= 20);
	/* no images in this backend: the caller draws the style */
	assert(!cv_nine(&canvas, "/x.png", (struct cbox){ 0, 0, 100, 60 }));
	puts("ok   9-slice: fixed corners scaled by u, stretched edges, small boxes, no images");
}

int main(void) {
	gradients();
	scrollbars();
	nine_slice();
	return 0;
}
