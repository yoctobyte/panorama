/* Panorama: the grid layout engine. See layout.h. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"

struct packer {
	int n;
	bool occ[GRID_MAX_N][GRID_MAX_N];
};

static bool fits(const struct packer *p, int r, int c, int k) {
	if (r < 0 || c < 0 || r + k > p->n || c + k > p->n) {
		return false;
	}
	for (int i = 0; i < k; i++) {
		for (int j = 0; j < k; j++) {
			if (p->occ[r + i][c + j]) {
				return false;
			}
		}
	}
	return true;
}

static void occupy(struct packer *p, int r, int c, int k) {
	for (int i = 0; i < k; i++) {
		for (int j = 0; j < k; j++) {
			p->occ[r + i][c + j] = true;
		}
	}
}

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

/* Placement order: dragged first, then pinned, then big before small,
 * then recent before old. */
static const struct grid_item *sort_base;
static int order_cmp(const void *pa, const void *pb) {
	const struct grid_item *a = &sort_base[*(const int *)pa];
	const struct grid_item *b = &sort_base[*(const int *)pb];
	if (a->dragged != b->dragged) return b->dragged - a->dragged;
	if (a->has_pin != b->has_pin) return b->has_pin - a->has_pin;
	if (a->k != b->k) return b->k - a->k;
	return (b->last > a->last) - (b->last < a->last);
}

/* Try to place everything on an n x n grid. With prefs, windows try their
 * pin and last place first; without, everything packs first-fit (only a
 * dragged window keeps its pin). */
static bool pack(struct grid_item *it, const int *order, int cnt, int n,
		int main_idx, bool centre, bool prefs, int out[][2], struct packer *p) {
	memset(p, 0, sizeof(*p));
	p->n = n;
	for (int oi = 0; oi < cnt; oi++) {
		int i = order[oi];
		int k = imin(it[i].k, n);
		/* a group: as close as it gets to the first of it placed */
		int anchor = -1;
		for (int pj = 0; pj < oi && it[i].group; pj++) {
			if (it[order[pj]].group == it[i].group) { anchor = order[pj]; break; }
		}
		if (anchor >= 0 && !(it[i].has_pin && (prefs || it[i].dragged))) {
			int best = -1, bd = 0;
			for (int r = 0; r < n; r++) {
				for (int c = 0; c < n; c++) {
					int d = abs(r - out[anchor][0]) + abs(c - out[anchor][1]);
					if (fits(p, r, c, k) && (best < 0 || d < bd)) { best = r * n + c; bd = d; }
				}
			}
			if (best < 0) return false;
			out[i][0] = best / n; out[i][1] = best % n;
			occupy(p, out[i][0], out[i][1], k);
			continue;
		}
		int cand[3][2], nc = 0;
		if (it[i].has_pin && (prefs || it[i].dragged)) {
			cand[nc][0] = it[i].pin_r; cand[nc][1] = it[i].pin_c; nc++;
		}
		if (i == main_idx && centre && !it[i].has_pin) {
			cand[nc][0] = cand[nc][1] = (n - k) / 2; nc++;
		}
		if (it[i].has_pos && prefs) {
			cand[nc][0] = it[i].r; cand[nc][1] = it[i].c; nc++;
		}
		bool ok = false;
		for (int q = 0; q < nc && !ok; q++) {
			if (fits(p, cand[q][0], cand[q][1], k)) {
				out[i][0] = cand[q][0]; out[i][1] = cand[q][1]; ok = true;
			}
		}
		for (int r = 0; r < n && !ok; r++) {
			for (int c = 0; c < n && !ok; c++) {
				if (fits(p, r, c, k)) {
					out[i][0] = r; out[i][1] = c; ok = true;
				}
			}
		}
		if (!ok) {
			return false;
		}
		occupy(p, out[i][0], out[i][1], k);
	}
	return true;
}

/* The grid is full: the overflow shares cells, four to a cell (68).
 * Free cells first, then the least recent single cells are split (their
 * own app keeps the top-left quarter). The most recent overflow goes
 * first; what still does not fit stays hidden. */
static void share_cells(struct grid_item *it, int count, struct packer *p) {
	int nover = 0;
	for (int i = 0; i < count; i++) nover += it[i].overflow;
	if (!nover) return;
	int qr[GRID_MAX_N * GRID_MAX_N * 4], qc[GRID_MAX_N * GRID_MAX_N * 4], qs[GRID_MAX_N * GRID_MAX_N * 4];
	int nq = 0;
	for (int r = 0; r < p->n; r++) {
		for (int c = 0; c < p->n; c++) {
			if (p->occ[r][c]) continue;
			p->occ[r][c] = true;
			for (int s = 1; s <= 4; s++) { qr[nq] = r; qc[nq] = c; qs[nq++] = s; }
		}
	}
	while (nq < nover) {
		int h = -1;
		for (int i = 0; i < count; i++) {
			if (!it[i].placed || it[i].k != 1 || it[i].sub || it[i].focus || it[i].no_sub || it[i].dragged) continue;
			if (h < 0 || it[i].last < it[h].last) h = i;
		}
		if (h < 0) break;
		it[h].sub = 1;
		for (int s = 2; s <= 4; s++) { qr[nq] = it[h].r; qc[nq] = it[h].c; qs[nq++] = s; }
	}
	/* hand out the quarters, most recent overflow first */
	for (int q = 0; q < nq; q++) {
		int m = -1;
		for (int i = 0; i < count; i++) {
			if (it[i].overflow && (m < 0 || it[i].last > it[m].last)) m = i;
		}
		if (m < 0) break;
		it[m].overflow = false;
		it[m].k = 1;
		it[m].placed = true;
		it[m].r = qr[q]; it[m].c = qc[q]; it[m].sub = qs[q];
	}
	for (int i = 0; i < count; i++) it[i].overflow = false;   /* the rest stay hidden */
}

void grid_layout(struct grid_item *it, int count,
		const struct grid_opts *o, struct grid_result *res) {
	int *order = calloc(count ? count : 1, sizeof(int));
	int (*out)[2] = calloc(count ? count : 1, sizeof(*out));
	for (int i = 0; i < count; i++) {
		it[i].placed = false;
		it[i].sub = 0;
		it[i].overflow = false;
		if (it[i].k > GRID_MAX_K) it[i].k = GRID_MAX_K;
	}
	for (int guard = 0; guard < 4 * count + 8; guard++) {
		int cnt = 0, need = 0, maxk = 0, main_idx = -1;
		for (int i = 0; i < count; i++) {
			if (it[i].k <= 0) continue;
			if (!o->auto_n && it[i].k > o->fixed_n) it[i].k = o->fixed_n;
			order[cnt++] = i;
			need += it[i].k * it[i].k;
			maxk = imax(maxk, it[i].k);
			if (main_idx < 0 || it[i].k > it[main_idx].k ||
					(it[i].k == it[main_idx].k && it[i].last > it[main_idx].last)) {
				main_idx = i;
			}
		}
		sort_base = it;
		qsort(order, cnt, sizeof(int), order_cmp);

		int lo = o->auto_n ? imax(imax(2, o->min_n), imax(maxk, (int)ceil(sqrt(need)))) : o->fixed_n;
		int hi = o->auto_n ? GRID_MAX_N : o->fixed_n;
		struct packer p;
		for (int n = lo; n <= hi; n++) {
			/* remembered places first; if they would need a bigger grid, pack compactly */
			if (!pack(it, order, cnt, n, main_idx, o->centre, true, out, &p) &&
					!pack(it, order, cnt, n, main_idx, o->centre, false, out, &p)) {
				continue;
			}
			for (int oi = 0; oi < cnt; oi++) {
				int i = order[oi];
				it[i].placed = true; it[i].has_pos = true;
				it[i].r = out[i][0]; it[i].c = out[i][1];
				if (it[i].k > n) it[i].k = n;
			}
			share_cells(it, count, &p);
			res->n = n; res->has_free = false;
			for (int r = 0; r < n && !res->has_free; r++) {
				for (int c = 0; c < n && !res->has_free; c++) {
					if (!p.occ[r][c]) {
						res->has_free = true; res->free_r = r; res->free_c = c;
					}
				}
			}
			free(order); free(out);
			return;
		}
		/* Doesn't fit: the least recently used shrink first, then hide (20). */
		int v = -1;
		for (int pass = 0; pass < 2 && v < 0; pass++) {
			for (int oi = 0; oi < cnt; oi++) {
				int i = order[oi];
				if (it[i].focus || it[i].has_pin || it[i].dragged) continue;
				if (pass == 0 && it[i].k < 2) continue;
				if (v < 0 || it[i].last < it[v].last) v = i;
			}
		}
		if (v < 0) {   /* only the focus or pinned ones left: shrink the biggest */
			for (int oi = 0; oi < cnt; oi++) {
				int i = order[oi];
				if (!it[i].dragged && (v < 0 || it[i].k > it[v].k)) v = i;
			}
		}
		if (v < 0) break;
		it[v].k--;
		if (it[v].k == 0) {
			it[v].has_pos = false;
			/* not hidden yet: it may share a cell once the rest is placed */
			it[v].overflow = o->subdivide && !it[v].no_sub;
		}
	}
	res->n = o->auto_n ? 2 : o->fixed_n; res->has_free = false;
	free(order); free(out);
}

void grid_box(int n, int r, int c, int k, double sw, double sh, double gy,
		double *x, double *y, double *w, double *h) {
	double gx = gy * sw / sh;
	double cw = (sw - gx * (n + 1)) / n, ch = (sh - gy * (n + 1)) / n;
	*x = gx + c * (cw + gx);
	*y = gy + r * (ch + gy);
	*w = k * cw + (k - 1) * gx;
	*h = k * ch + (k - 1) * gy;
}

void grid_sub_box(int sub, double gy, double *x, double *y, double *w, double *h) {
	if (sub < 1 || sub > 4) return;
	double g = gy / 2, gx = g * *w / *h;
	double qw = (*w - gx) / 2, qh = (*h - g) / 2;
	*x += (sub == 2 || sub == 4) ? qw + gx : 0;
	*y += sub >= 3 ? qh + g : 0;
	*w = qw;
	*h = qh;
}

void grid_cell_at(int n, int k, double px, double py, double sw, double sh,
		double gy, int *r, int *c) {
	double gx = gy * sw / sh;
	double cw = (sw - gx * (n + 1)) / n, ch = (sh - gy * (n + 1)) / n;
	int cc = (int)lround((px - gx) / (cw + gx));
	int rr = (int)lround((py - gy) / (ch + gy));
	*c = imax(0, imin(n - k, cc));
	*r = imax(0, imin(n - k, rr));
}

/* Auto (81): each level is a ladder of (n, k), tried in order; the first
 * that holds everyone (apps may share cells only on the last rung) wins.
 * The front never grows as apps come within a level: predictable. */
static const int ladders[3][4][2] = {
	{ {3, 2}, {4, 2}, {5, 2}, {0, 0} },   /* everything: a 2x2 front, whole cells */
	{ {4, 3}, {5, 3}, {0, 0} },           /* optimal: a 3x3 front */
	{ {5, 4}, {0, 0} },                   /* compact: a 4x4 front, the rest a strip */
};

bool grid_auto_pick(int apps, int tiles, int level, int *n, int *k) {
	if (apps + tiles == 0) { *n = *k = 1; return true; }   /* alone: the whole screen */
	const int (*l)[2] = ladders[level <= AUTO_EVERYTHING ? 0 : level >= AUTO_COMPACT ? 2 : 1];
	int last = 0;
	while (l[last + 1][0]) last++;
	for (int i = 0; i <= last; i++) {
		int cells = l[i][0] * l[i][0] - l[i][1] * l[i][1] - tiles;
		/* whole cells; on the last rung four apps may share one */
		if (cells >= 0 && (apps <= cells || (i == last && apps <= 4 * cells))) {
			*n = l[i][0]; *k = l[i][1];
			return true;
		}
	}
	return false;
}
