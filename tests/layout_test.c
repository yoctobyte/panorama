/* Tests for the grid layout engine: make test */
#include <stdio.h>
#include <string.h>
#include "../src/layout.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct grid_opts AUTO = { .auto_n = true };

static void test_start_scene(void) {
	/* a video on 3x3 of a 4x4, five others around it (4, 7) */
	struct grid_item it[6] = {0};
	it[0].k = 3; it[0].last = 10; it[0].focus = true;
	for (int i = 1; i < 6; i++) { it[i].k = 1; it[i].last = i; }
	struct grid_result res;
	grid_layout(it, 6, &AUTO, &res);
	CHECK(res.n == 4, "n=%d", res.n);
	CHECK(it[0].r == 0 && it[0].c == 0 && it[0].k == 3, "main at %d,%d k%d", it[0].r, it[0].c, it[0].k);
	for (int i = 0; i < 6; i++) CHECK(it[i].placed, "item %d not placed", i);
	CHECK(res.has_free, "a free cell for the status tile");
}

static void test_auto_pick(void) {
	int n, k;
	CHECK(grid_auto_pick(0, 0, AUTO_OPTIMAL, &n, &k) && n == 1 && k == 1, "one app alone: %d %d", n, k);
	/* optimal: a 3x3 front on 4x4 up to 7 others, then on 5x5 */
	CHECK(grid_auto_pick(1, 0, AUTO_OPTIMAL, &n, &k) && n == 4 && k == 3, "2 apps: %d %d", n, k);
	CHECK(grid_auto_pick(6, 1, AUTO_OPTIMAL, &n, &k) && n == 4 && k == 3, "7 apps + clock: %d %d", n, k);
	CHECK(grid_auto_pick(8, 0, AUTO_OPTIMAL, &n, &k) && n == 5 && k == 3, "9 apps: %d %d", n, k);
	CHECK(grid_auto_pick(20, 0, AUTO_OPTIMAL, &n, &k) && n == 5 && k == 3, "21 apps share: %d %d", n, k);
	/* everything: a 2x2 front, the grid grows to keep whole cells */
	CHECK(grid_auto_pick(3, 0, AUTO_EVERYTHING, &n, &k) && n == 3 && k == 2, "everything 4: %d %d", n, k);
	CHECK(grid_auto_pick(10, 0, AUTO_EVERYTHING, &n, &k) && n == 4 && k == 2, "everything 11: %d %d", n, k);
	CHECK(grid_auto_pick(20, 0, AUTO_EVERYTHING, &n, &k) && n == 5 && k == 2, "everything 21: %d %d", n, k);
	/* compact: always a 4x4 front */
	CHECK(grid_auto_pick(1, 0, AUTO_COMPACT, &n, &k) && n == 5 && k == 4, "compact 2: %d %d", n, k);
	CHECK(grid_auto_pick(30, 0, AUTO_COMPACT, &n, &k) && n == 5 && k == 4, "compact 31: %d %d", n, k);
	/* the front never grows as apps come, at any level */
	for (int lv = AUTO_EVERYTHING; lv <= AUTO_COMPACT; lv += 2) {
		double prev = 1;
		for (int a = 1; a <= 30; a++) {
			if (!grid_auto_pick(a, 0, lv, &n, &k)) break;
			double f = (double)(k * k) / (n * n);
			CHECK(f <= prev + 1e-9, "level %d: front grew at %d apps", lv, a + 1);
			prev = f;
		}
	}
	CHECK(grid_auto_pick(84, 0, AUTO_EVERYTHING, &n, &k), "84 fit");
	CHECK(!grid_auto_pick(100, 0, AUTO_OPTIMAL, &n, &k), "100 don't");
}

static void test_empty(void) {
	struct grid_result res;
	grid_layout(NULL, 0, &AUTO, &res);
	CHECK(res.n == 2 && res.has_free && res.free_r == 0 && res.free_c == 0,
		"nothing running: status on a quarter (3): n=%d", res.n);
}

static void test_two_3x3_shrinks_lru(void) {
	/* two 3x3 can't share a 5x5 (both cover the centre): the older shrinks */
	struct grid_item it[2] = {0};
	it[0].k = 3; it[0].last = 1;
	it[1].k = 3; it[1].last = 2; it[1].focus = true;
	struct grid_result res;
	grid_layout(it, 2, &AUTO, &res);
	CHECK(it[1].k == 3 && it[0].k == 2, "k: %d %d", it[0].k, it[1].k);
	CHECK(it[0].placed && it[1].placed, "placed");
}

static void test_too_many_hides_lru(void) {
	struct grid_item it[27] = {0};
	for (int i = 0; i < 27; i++) { it[i].k = 1; it[i].last = i + 1; }
	it[26].focus = true;
	struct grid_result res;
	grid_layout(it, 27, &AUTO, &res);
	int hidden = 0;
	for (int i = 0; i < 27; i++) if (it[i].k == 0) hidden++;
	CHECK(res.n == 5 && hidden == 2 && it[0].k == 0 && it[1].k == 0, "n=%d hidden=%d", res.n, hidden);
}

static void test_full_grid_shares_cells(void) {
	/* 27 apps on a 5x5: the 2 least recent and 1 more share a cell (68) */
	struct grid_opts o = { .auto_n = true, .subdivide = true };
	struct grid_item it[27] = {0};
	for (int i = 0; i < 27; i++) { it[i].k = 1; it[i].last = i + 1; }
	it[26].focus = true;
	struct grid_result res;
	grid_layout(it, 27, &o, &res);
	int placed = 0, subs = 0;
	bool used[5][5][5] = {0}, clash = false;
	for (int i = 0; i < 27; i++) {
		placed += it[i].placed && it[i].k == 1;
		subs += it[i].sub > 0;
		if (it[i].placed) {
			if (it[i].sub) { clash |= used[it[i].r][it[i].c][it[i].sub]; used[it[i].r][it[i].c][it[i].sub] = true; }
			else { clash |= used[it[i].r][it[i].c][0]; used[it[i].r][it[i].c][0] = true; }
		}
	}
	CHECK(res.n == 5 && placed == 27 && subs == 3 && !clash && it[26].sub == 0 && !res.has_free,
		"n=%d placed=%d subs=%d clash=%d", res.n, placed, subs, clash);
	/* 110 apps: 100 quarters at most, the 10 least recent stay hidden */
	struct grid_item many[110] = {0};
	for (int i = 0; i < 110; i++) { many[i].k = 1; many[i].last = i + 1; }
	grid_layout(many, 110, &o, &res);
	int shown = 0;
	for (int i = 0; i < 110; i++) shown += many[i].placed && many[i].k == 1;
	CHECK(shown == 100 && many[0].k == 0 && many[109].placed, "shown=%d", shown);
}

static void test_pos_is_kept(void) {
	struct grid_item it[3] = {0};
	it[0].k = 2; it[0].last = 3;
	it[1].k = 1; it[1].last = 2; it[1].has_pos = true; it[1].r = 2; it[1].c = 2;
	it[2].k = 1; it[2].last = 1;
	struct grid_result res;
	grid_layout(it, 3, &AUTO, &res);
	CHECK(res.n == 3 && it[1].r == 2 && it[1].c == 2, "n=%d pos %d,%d", res.n, it[1].r, it[1].c);
}

static void test_pin_dragged_wins(void) {
	struct grid_item it[2] = {0};
	it[0].k = 3; it[0].last = 2; it[0].has_pos = true;
	it[1].k = 1; it[1].last = 1; it[1].dragged = true; it[1].has_pin = true; it[1].pin_r = 0; it[1].pin_c = 0;
	struct grid_result res;
	grid_layout(it, 2, &AUTO, &res);
	CHECK(it[1].r == 0 && it[1].c == 0, "dragged at its pin");
	CHECK(!(it[0].r == 0 && it[0].c == 0), "main moved out of the way");
}

static void test_box_shape(void) {
	for (int n = 1; n <= 5; n++) {
		double x, y, w, h;
		grid_box(n, 0, 0, 1, 3840, 2160, 20, &x, &y, &w, &h);
		CHECK(w / h > 16.0 / 9 - 1e-9 && w / h < 16.0 / 9 + 1e-9, "n=%d cell not 16:9: %f", n, w / h);
	}
}

int main(void) {
	test_start_scene();
	test_empty();
	test_auto_pick();
	test_two_3x3_shrinks_lru();
	test_too_many_hides_lru();
	test_full_grid_shares_cells();
	test_pos_is_kept();
	test_pin_dragged_wins();
	test_box_shape();
	printf(fails ? "layout: %d FAILED\n" : "layout: all passed\n", fails);
	return fails != 0;
}
