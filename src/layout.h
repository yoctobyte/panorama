/* Panorama: the grid layout engine (IDEAS 6, 9, 20).
 *
 * The screen is an N x N grid (N 1..5) whose cells have the screen's
 * shape. Each window covers a square k x k block. Pure logic: no wlroots,
 * so it can be tested on its own (tests/layout_test.c). */
#ifndef PANO_LAYOUT_H
#define PANO_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

#define GRID_MAX_N 5
#define GRID_MAX_K 4            /* the size ladder: 1..4, then fullscreen (19) */

struct grid_item {
	int k;                      /* in: size, 0 = hidden; out: may shrink (20) */
	bool has_pos; int r, c;     /* in: last place (kept if it fits); out: new place */
	bool has_pin; int pin_r, pin_c; /* placed by the user (drag, arrows) */
	uint64_t last;              /* recency; higher = more recent */
	bool focus;                 /* the keyboard focus never shrinks first */
	bool dragged;               /* being dragged: its pin always wins */
	bool no_sub;                /* never shares a cell (the help tile) */
	bool placed;                /* out */
	int sub;                    /* out: 0 the whole block; 1..4 a quarter of
	                             * cell r,c (TL TR BL BR) when the grid is
	                             * full and cells are shared (68) */
	int group;                  /* in: >0 keep together: next to the first
	                             * one placed (a shared cell unpacked) */
	bool overflow;              /* internal */
};

struct grid_opts {
	bool auto_n;                /* pick the smallest N that fits */
	int fixed_n;                /* N when !auto_n */
	int min_n;                  /* a scene may ask for at least this N */
	bool centre;                /* main block centred instead of top-left (11) */
	bool subdivide;             /* full grid: share cells instead of hiding (68) */
};

struct grid_result {
	int n;
	bool has_free; int free_r, free_c;   /* first free cell: the status tile (24) */
};

void grid_layout(struct grid_item *items, int count,
		const struct grid_opts *opts, struct grid_result *res);

/* A quarter (sub 1..4) of a cell's box, with a small gap; keeps the shape. */
void grid_sub_box(int sub, double gap_y, double *x, double *y, double *w, double *h);

/* A block's box in pixels; gaps scale so every cell keeps the screen's shape. */
void grid_box(int n, int r, int c, int k, double sw, double sh, double gap_y,
		double *x, double *y, double *w, double *h);

/* The cell under a point, clamped so a k-block starting there fits. */
void grid_cell_at(int n, int k, double px, double py, double sw, double sh,
		double gap_y, int *r, int *c);

/* Auto mode (81): the grid follows the apps. One big front block (k x k)
 * on an n x n grid, every other item in a cell or a quarter of one.
 * apps: apps besides the front one (they may share cells); tiles: shell
 * tiles (whole cells). Three levels, each a fixed front size:
 * AUTO_EVERYTHING a 2x2 front, every app a whole cell as long as it can;
 * AUTO_OPTIMAL a 3x3 front; AUTO_COMPACT a 4x4 front on 5x5, the rest
 * shares the strip. Returns false when nothing fits. */
enum { AUTO_EVERYTHING = -2, AUTO_OPTIMAL = 0, AUTO_COMPACT = 2 };
bool grid_auto_pick(int bg_apps, int tiles, int level, int *n, int *k);

#endif
