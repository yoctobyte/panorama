/* Panorama: the shell. Scenes, sizes, focus, promote; the layout glue.
 * Idea numbers refer to docs/IDEAS.md. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/util/log.h>
#include "frame.h"
#include "dock.h"
#include <wlr/xwayland.h>
#include "panorama.h"
#include "prefs.h"
#include "menu.h"
#include "update.h"
#include "config.h"
#include "lock.h"
#include "theme.h"

const char *scene_name(enum pano_scene scene) {
	switch (scene) {
	case SCENE_FULLSCREEN: return "Fullscreen";
	case SCENE_FOCUS: return "Focus";
	case SCENE_FOCUS_CHILDREN: return "Focus with children";
	case SCENE_SELECTED: return "Selected";
	case SCENE_OVERVIEW: return "Overview";
	default: return "custom";
	}
}

static void screen_init(struct pano_shell *sh, struct pano_server *server, struct pano_output *output) {
	*sh = (struct pano_shell){ .server = server, .output = output };
	sh->grid.auto_n = true;
	sh->grid.fixed_n = 4;
	sh->n = 2;
	sh->scene = SCENE_CUSTOM;
	sh->grid.subdivide = true;   /* more apps than cells: share cells (68) */
	/* the preferred layout (settings; empty before they are read) */
	const char *l = config_get(SET_LAYOUT), *lv = config_get(SET_AUTO_LEVEL);
	/* a theme may start in its own layout (105: behaviour.layout) */
	const char *tl = theme_behaviour("layout");
	if (*tl && !server->safe) l = tl;
	sh->auto_mode = !strcmp(l, "auto");
	sh->free_mode = !strcmp(l, "free");
	sh->auto_level = !strcmp(lv, "everything") ? AUTO_EVERYTHING : !strcmp(lv, "compact") ? AUTO_COMPACT : AUTO_OPTIMAL;
}

void shell_init(struct pano_server *server) {
	screen_init(&server->shell0, server, NULL);
	server->shell = &server->shell0;
	server->default_render = RENDER_FULL;
}

#define for_each_mapped(w, server) \
	wl_list_for_each(w, &(server)->windows, link) if ((w)->mapped)
/* the mapped windows of one screen */
/* window sets (feature-workspaces): with workspaces = on, a screen's
 * layout, scenes and focus see only the set it shows; the others keep
 * their sizes and places, out of sight */
bool shell_sets_on(void) { return !strcmp(config_get(SET_WORKSPACES), "on"); }
bool shell_in_set(struct pano_window *w) { return !w->sh || w->ws == w->sh->ws || !shell_sets_on(); }
#define for_each_on(w, sh) \
	wl_list_for_each(w, &(sh)->server->windows, link) if ((w)->mapped && (w)->sh == (sh) && shell_in_set(w) && !(w)->nnt)

bool shell_box(struct pano_shell *sh, struct wlr_box *box) {
	if (!sh || !sh->output) return false;
	wlr_output_layout_get_box(sh->server->output_layout, sh->output->wlr_output, box);
	return !wlr_box_empty(box);
}

bool screen_box(struct pano_server *server, struct wlr_box *box) {
	return shell_box(server->shell, box);
}

static void save_state(struct pano_window *w, struct pano_saved *s) {
	*s = (struct pano_saved){ w->k, w->has_pos, w->has_pin, w->r, w->c, w->pin_r, w->pin_c };
}

static void load_state(struct pano_window *w, const struct pano_saved *s) {
	w->k = s->k; w->has_pos = s->has_pos; w->has_pin = s->has_pin;
	w->r = s->r; w->c = s->c; w->pin_r = s->pin_r; w->pin_c = s->pin_c;
}

static struct pano_window *main_window(struct pano_shell *sh, struct pano_window *except) {
	struct pano_window *w, *m = NULL;
	for_each_on(w, sh) {
		if (w == except || w->k <= 0) continue;
		if (!m || w->k > m->k || (w->k == m->k && w->last > m->last)) m = w;
	}
	return m;
}

struct pano_window *shell_main_window(struct pano_server *server, struct pano_window *except) {
	return main_window(except && except->sh ? except->sh : server->shell, except);
}

static struct pano_window *most_recent(struct pano_shell *sh, struct pano_window *except) {
	struct pano_window *w, *m = NULL;
	for_each_on(w, sh) {
		if (w != except && w->k > 0 && (!m || w->last > m->last)) m = w;
	}
	return m;
}

/* ---- layout ---- */

const char *auto_level_name(int level) {
	return level <= AUTO_EVERYTHING ? "everything" : level >= AUTO_COMPACT ? "compact" : "optimal";
}

/* Auto (81): the front app gets the big block, every other one a cell;
 * the grid size and the block follow from how many there are. Only in
 * the plain grid (no scene, no overview). */
static void auto_sizes(struct pano_shell *sh, struct grid_opts *opts) {
	if (!sh->auto_mode || sh->scene != SCENE_CUSTOM || sh->in_overview) return;
	struct pano_window *front = main_window(sh, NULL), *w;
	if (!front) return;
	int apps = 0, tiles = 0;
	for_each_on(w, sh) if (w != front && w->k > 0) apps++;
	for (int t = 0; t < TILE_COUNT; t++) tiles += sh->tiles[t].on;
	int n, k;
	if (!grid_auto_pick(apps, tiles, sh->auto_level, &n, &k)) return;   /* the plain grid copes */
	if (n != sh->auto_n || k != sh->auto_k) {
		/* a new shape: old places mean nothing in it */
		for_each_on(w, sh) w->has_pos = w->has_pin = false;
		for (int t = 0; t < TILE_COUNT; t++) sh->tiles[t].has_pos = false;
		sh->auto_n = n; sh->auto_k = k;
	}
	for_each_on(w, sh) if (w->k > 0) w->k = w == front ? k : 1;
	opts->auto_n = false;
	opts->fixed_n = n;
	opts->min_n = 0;
}

static void arrange_grid(struct pano_shell *sh, struct wlr_box sb) {
	struct pano_server *server = sh->server;
	struct grid_opts opts = sh->grid;
	auto_sizes(sh, &opts);

	int count = 0;
	struct pano_window *w;
	for_each_on(w, sh) count++;
	/* the shell tiles are more items, after the windows (69) */
	struct grid_item *items = calloc(count + TILE_COUNT, sizeof(*items));
	struct pano_window **wins = calloc(count + TILE_COUNT, sizeof(*wins));
	int i = 0;
	bool dragging = server->cursor_mode == CURSOR_DRAG;
	for_each_on(w, sh) {
		wins[i] = w;
		items[i] = (struct grid_item){
			.k = w->k, .has_pos = w->has_pos, .r = w->r, .c = w->c,
			.has_pin = w->has_pin, .pin_r = w->pin_r, .pin_c = w->pin_c,
			.last = w->last, .focus = w == sh->focus,
			.dragged = dragging && server->drag.win == w,
			.group = w->group,
		};
		i++;
	}
	int tidx[TILE_COUNT], nt = 0;
	for (int t = 0; t < TILE_COUNT; t++) {
		struct pano_tile *tl = &sh->tiles[t];
		tidx[t] = -1;
		if (!tl->on) continue;
		/* least recent of all: when the grid is full they give way first */
		tidx[t] = count + nt;
		items[count + nt++] = (struct grid_item){ .k = 1, .has_pos = tl->has_pos, .r = tl->r, .c = tl->c,
			.last = (uint64_t)t, .no_sub = true };
	}
	struct grid_result res;
	grid_layout(items, count + nt, &opts, &res);
	sh->n = res.n;

	double gap = round(sb.height * 20.0 / 2160.0);
	for (i = 0; i < count; i++) {
		w = wins[i];
		w->k = items[i].k;
		w->has_pos = items[i].has_pos; w->r = items[i].r; w->c = items[i].c;
		w->sub = items[i].sub;
		if (sh->fullscreen == w) {
			w->target = (struct pano_rect){ sb.x, sb.y, sb.width, sb.height };
			w->visible = true;
		} else if (items[i].placed && w->k > 0) {
			double x, y, bw, bh;
			grid_box(res.n, w->r, w->c, w->k, sb.width, sb.height, gap, &x, &y, &bw, &bh);
			grid_sub_box(w->sub, gap, &x, &y, &bw, &bh);
			w->target = (struct pano_rect){ sb.x + x, sb.y + y, bw, bh };
			w->visible = sh->fullscreen == NULL;
		} else {
			w->visible = false;
		}
		if (!w->placed_once && w->visible) {
			/* grow in from the middle of its tile */
			struct pano_rect t = w->target;
			w->cur = (struct pano_rect){ t.x + t.w * 0.4, t.y + t.h * 0.4, t.w * 0.2, t.h * 0.2 };
			w->placed_once = true;
		}
	}
	for (int t = 0; t < TILE_COUNT; t++) {
		struct pano_tile *tl = &sh->tiles[t];
		tl->shown = false;
		int hi = tidx[t];
		if (hi < 0) continue;
		tl->has_pos = items[hi].has_pos; tl->r = items[hi].r; tl->c = items[hi].c;
		if (items[hi].placed && items[hi].k > 0 && !sh->fullscreen) {
			double x, y, bw, bh;
			grid_box(res.n, items[hi].r, items[hi].c, 1, sb.width, sb.height, gap, &x, &y, &bw, &bh);
			tl->rect = (struct pano_rect){ sb.x + x, sb.y + y, bw, bh };
			tl->shown = true;
		}
	}
	sh->has_status = res.has_free && !sh->fullscreen;
	if (res.has_free) {
		double x, y, bw, bh;
		grid_box(res.n, res.free_r, res.free_c, 1, sb.width, sb.height, gap, &x, &y, &bw, &bh);
		sh->status = (struct pano_rect){ sb.x + x, sb.y + y, bw, bh };
	}
	free(items);
	free(wins);
}

/* Free mode: windows where the user put them, overlapping, like any
 * desktop today (48); only the placement differs (50). */
static void arrange_free(struct pano_shell *sh, struct wlr_box sb) {
	struct pano_window *w;
	int i = 0;
	sh->has_status = false;
	/* free mode: the shell tiles stack up from the bottom-right corner */
	double ty = sb.y + sb.height * 0.66;
	for (int t = 0; t < TILE_COUNT; t++) {
		struct pano_tile *tl = &sh->tiles[t];
		tl->shown = tl->on && !sh->fullscreen;
		if (!tl->shown) continue;
		tl->rect = (struct pano_rect){ sb.x + sb.width * 0.68, ty, sb.width * 0.3, sb.height * 0.3 };
		ty -= sb.height * 0.32;
	}
	/* new windows cascade from the ones already there (each new window
	 * usually comes in its own arrange: counting only this pass put them
	 * all on one spot, the top one hiding the rest) */
	for_each_on(w, sh) if (w->has_free && w->visible) i++;
	for_each_on(w, sh) {
		if (!w->has_free) {
			if (w->placed_once && w->visible) {
				w->free = w->target;
			} else {
				int c = i % 8;
				w->free = (struct pano_rect){ sb.x + sb.width * 0.08 + sb.width * 0.03 * c,
					sb.y + sb.height * 0.08 + sb.height * 0.04 * c, sb.width * 0.5, sb.height * 0.5 };
				i++;
			}
			w->has_free = true;
		}
		if (sh->fullscreen == w) {
			w->target = (struct pano_rect){ sb.x, sb.y, sb.width, sb.height };
			w->visible = true;
		} else {
			w->target = w->free;
			w->visible = w->k > 0 && !sh->fullscreen;
		}
		if (!w->placed_once && w->visible) {
			struct pano_rect t = w->target;
			w->cur = (struct pano_rect){ t.x + t.w * 0.4, t.y + t.h * 0.4, t.w * 0.2, t.h * 0.2 };
			w->placed_once = true;
		}
	}
}

enum render_mode window_render(struct pano_window *win) {
	if (win->render != RENDER_DEFAULT) return win->render;
	return win->budget_tile ? RENDER_TILE : win->server->default_render;
}

const char *render_name(enum render_mode mode) {
	switch (mode) {
	case RENDER_FULL: return "full";
	case RENDER_TILE: return "tile";
	case RENDER_SLOW: return "slow";
	case RENDER_SNAPSHOT: return "snapshot";
	default: return "default";
	}
}

/* "In front": fullscreen, the keyboard focus, or a big block. Such a
 * window is live in every render mode; the others follow their mode. */
bool window_big(struct pano_window *win) {
	struct wlr_box sb;
	struct pano_shell *sh = win->sh;
	if (!win->visible || !shell_box(sh, &sb)) return false;
	return win == sh->fullscreen || win == sh->focus || win->target.w >= sb.width * 0.6;
}

/* The canvas every app draws on (90): the screen's shape, at most 1080p
 * (4K and 1440p give 1920x1080; smaller screens their own size), buffer
 * scale 1. Panorama scales it into tiles and up to the screen. KISS for
 * now (user 2026-11-28: "everything 1080p (or less) a safe choice"). */
/* the big block: on this screen and bigger than the rest (NULL: none, or
 * all the same size) */
struct pano_window *shell_front(struct pano_shell *sh) {
	struct pano_window *front = NULL, *w;
	wl_list_for_each(w, &sh->server->windows, link) {
		if (w->mapped && w->sh == sh && w->k > 0 && w->visible &&
				(!front || w->k > front->k || (w->k == front->k && w->last > front->last))) front = w;
	}
	wl_list_for_each(w, &sh->server->windows, link) {
		if (front && w->mapped && w->sh == sh && w != front && w->visible && w->k >= front->k) return NULL;
	}
	return front;
}

/* The canvas (90; feature-canvas-choices, the setting "canvas"): the size
 * apps are told when full, the screen's shape at most this tall: 1080p (the
 * default), 900p or 720p (everything larger), screen (the screen's own
 * pixels: small on 4K). "front" is 1080p, and the window in front is told
 * its block's size instead: 1:1 there, it reflows when the block changes. */
static int canvas_cap(void) {
	const char *m = config_get(SET_CANVAS);
	return !strcmp(m, "720p") ? 720 : !strcmp(m, "900p") ? 900 : !strcmp(m, "screen") ? 1 << 20 : 1080;
}

void shell_canvas(struct pano_shell *sh, int *w, int *h) {
	struct wlr_box sb = { .width = 1280, .height = 720 };
	if (sh) shell_box(sh, &sb);
	double cap = canvas_cap();
	double s = fmin(1.0, fmin(cap * 16 / 9 / sb.width, cap / sb.height));
	*w = (int)lround(sb.width * s);
	*h = (int)lround(sb.height * s);
}

/* The size the app is told: the canvas (90), or its tile in tile mode. */
static void configure_size(struct pano_window *w) {
	if (w->nnt) return;   /* it chose its size */
	struct wlr_box sb;
	if (!win_ready(w) || !shell_box(w->sh, &sb)) return;
	int cw, ch;
	shell_canvas(w->sh, &cw, &ch);
	int dw, dh;
	frame_room(w, sb.height, &dw, &dh);   /* Panorama's frame takes its room (105) */
	struct wlr_box wb;
	if (!(w->sh->bare == w && w->sh->fullscreen == w) && dock_work_box(w->sh, sb, &wb)) {
		/* full size is the work area: the screen less the docks */
		cw = (int)lround((double)cw * wb.width / sb.width);
		ch = (int)lround((double)ch * wb.height / sb.height);
	}
	/* its tile's size: in tile render mode, and the front block with
	 * canvas "front"; in app pixels, which are the screen's over its scale */
	double ts = w->told_scale > 0 ? w->told_scale : 1;
	bool block = window_render(w) == RENDER_TILE ||
		(!strcmp(config_get(SET_CANVAS), "front") && !w->sh->free_mode && shell_front(w->sh) == w);
	if (block && w->visible && w->sh->fullscreen != w) {
		cw = (int)lround((w->target.w - dw) / ts);
		ch = (int)lround((w->target.h - dh) / ts);
	} else if (dw || dh) {
		cw -= (int)lround((double)dw * cw / sb.width);
		ch -= (int)lround((double)dh * ch / sb.height);
	}
	if (cw > 0 && ch > 0 && (cw != w->cfg_w || ch != w->cfg_h)) {
		w->cfg_w = cw;
		w->cfg_h = ch;
		win_configure(w, cw, ch);
	}
}

void shell_arrange(struct pano_server *server) {
	{
		struct pano_window *w;
		for_each_mapped(w, server) if (!shell_in_set(w)) w->visible = false;
	}
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		struct wlr_box sb;
		struct pano_shell *sh = &o->shell;
		if (!shell_box(sh, &sb)) continue;
		dock_work_box(sh, sb, &sb);   /* a theme's dock takes its room (105) */
		if (sh->free_mode) arrange_free(sh, sb);
		else arrange_grid(sh, sb);
	}
	nnt_arrange(server);
	xwayland_workarea(server);   /* the docks may have changed */
	struct pano_window *w;
	for_each_mapped(w, server) {
		window_scale(w);   /* its screen's pixels per canvas pixel */
		configure_size(w);
		/* only a truly full screen window is told so (64) */
		bool full = w->sh && w->sh->bare == w && w->sh->fullscreen == w;
		if (full != w->told_full && win_ready(w)) {
			w->told_full = full;
			win_set_fullscreen(w, full);
		}
	}
	state_changed(server);
	server->animating = true;
	server_schedule_frame(server);
}

void shell_screen_changed(struct pano_server *server) {
	shell_arrange(server);   /* full size follows the screen (51) */
}

/* Drawing order: the grid keeps the list order; free mode stacks by recency. */
/* NNT's windows (feature-nnt-windows): where they asked to be, in layout
 * coordinates, 1:1; their screen is the one under their middle */
void nnt_arrange(struct pano_server *server) {
	struct pano_window *w;
	for_each_mapped(w, server) {
		if (!w->nnt || !w->xsurface) continue;
		struct wlr_xwayland_surface *xs = w->xsurface;
		w->target = (struct pano_rect){ xs->x, xs->y, xs->width, xs->height };
		w->cur = w->target;   /* no animation: Win32 expects it there now */
		w->placed_once = true;
		struct pano_shell *on = shell_at(server, xs->x + xs->width / 2.0, xs->y + xs->height / 2.0);
		if (on) w->sh = on;
		if (w->k == 0) w->k = 1;
		w->visible = !w->minimized && shell_in_set(w) && !(w->sh && w->sh->fullscreen && w->sh->fullscreen != w) &&
			!(w->sh && w->sh->in_overview);   /* the overview is the grid's */
	}
}

/* is a drawn over b? NNT over the rest; among NNT, topmost first, then the stacking */
static bool nnt_above(struct pano_window *a, struct pano_window *b) {
	if (a->nnt != b->nnt) return a->nnt;
	if (!a->nnt) return false;
	bool ta = a->xsurface && a->xsurface->above, tb = b->xsurface && b->xsurface->above;
	if (ta != tb) return ta;
	return a->nz > b->nz;
}

int windows_in_order(struct pano_server *server, struct pano_window **out, int max) {
	int n = 0;
	struct pano_window *w;
	for_each_mapped(w, server) {
		if (n < max) out[n++] = w;
	}
	if (server->shell->free_mode) {
		for (int i = 1; i < n; i++) {
			struct pano_window *x = out[i];
			int j = i - 1;
			while (j >= 0 && out[j]->last > x->last) { out[j + 1] = out[j]; j--; }
			out[j + 1] = x;
		}
	}
	/* NNT's windows last (on top), in their stacking order */
	for (int i = 1; i < n; i++) {
		struct pano_window *x = out[i];
		int j = i - 1;
		while (j >= 0 && nnt_above(out[j], x)) { out[j + 1] = out[j]; j--; }
		out[j + 1] = x;
	}
	return n;
}

/* ---- focus ---- */

void shell_touch(struct pano_window *win) {
	struct pano_shell *sh = win->sh;
	if (sh->focus != win) {
		sh->prev_focus = sh->focus;
		sh->focus = win;
		win->used_ms = now_ms();
	}
	win->last = ++win->server->clock;
	win->server->shell = sh;   /* the focus's screen is the current one */
}

/* Keyboard focus only; it says nothing about size (33). */
void shell_focus(struct pano_window *win) {
	struct pano_server *server = win->server;
	if (win->sh && !shell_in_set(win)) { shell_show_set(win->sh, win->ws); if (!shell_in_set(win)) return; }
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *prev = seat->keyboard_state.focused_surface;
	/* a window with a dialog: the dialog takes the keyboard */
	struct pano_window *kw = win_top_dialog(win) ? win_top_dialog(win) : win;
	struct wlr_surface *surface = win_surface(kw);
	shell_touch(win);
	state_changed(server);
	win->attention = false;
	if (prev == surface) return;
	if (prev) {
		struct pano_window *pw = win_from_surface(server, prev);
		if (pw && pw != kw) win_set_activated(pw, false);
	}
	win_set_activated(kw, true);
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(seat);
	if (lock_active()) return;   /* locked: the keys stay with the locker */
	/* focus even with no keyboard yet (one may come later: a virtual one) */
	wlr_seat_keyboard_notify_enter(seat, surface, kb ? kb->keycodes : NULL,
		kb ? kb->num_keycodes : 0, kb ? &kb->modifiers : NULL);
	server_schedule_frame(server);
}

static void focus_recent(struct pano_shell *sh, struct pano_window *except) {
	struct pano_window *m = most_recent(sh, except);
	if (m) {
		shell_focus(m);
	} else {
		sh->focus = NULL;
		wlr_seat_keyboard_notify_clear_focus(sh->server->seat);
	}
}

/* ---- windows come and go ---- */

/* the next window of this app comes in quietly: a tile, no focus (98) */
static struct { char id[64]; uint64_t ms; } quiet;

void shell_expect_quiet(const char *app_id) {
	snprintf(quiet.id, sizeof(quiet.id), "%s", app_id);
	quiet.ms = now_ms();
}

void shell_window_mapped(struct pano_window *win) {
	struct pano_server *server = win->server;
	/* new apps open on the current screen */
	if (!win->sh || !win->sh->output) win->sh = server->shell;
	struct pano_shell *sh = win->sh;
	win->ws = sh->ws;   /* the set shown */
	if (win->nnt) {   /* out of the grid: the grid stays as it is */
		win->k = 1;
		shell_focus(win);
		shell_arrange(server);
		return;
	}
	if (update_place(win)) return;   /* back after an update, in its old place (100) */
	const char *id = win_app_id(win);
	if (quiet.id[0] && id && !strcmp(id, quiet.id) && now_ms() - quiet.ms < 5000) {
		quiet.id[0] = 0;
		win->k = 1;
		sh->scene = SCENE_CUSTOM;
		if (!sh->focus) shell_focus(win);
		shell_arrange(server);
		return;
	}
	/* A new app becomes the focus; the old focus steps down (34). */
	struct pano_window *main = main_window(sh, win);
	if (main && !sh->in_overview) {
		win->k = main->k;
		win->has_pos = main->has_pos; win->r = main->r; win->c = main->c;
		main->k = 1; main->has_pos = false; main->has_pin = false;
	} else {
		win->k = 1;
	}
	if (sh->fullscreen) sh->fullscreen = win;
	/* free layout: where this app last was, unless it is open already (17, 21) */
	struct wlr_box sb;
	struct pano_rect pr;
	bool twin = false;
	struct pano_window *o;
	for_each_on(o, sh) if (o != win && o->mapped && id && win_app_id(o) && !strcmp(win_app_id(o), id)) twin = true;
	if (sh->free_mode && !twin && shell_box(sh, &sb) && prefs_get(id, sb, &pr)) {
		win->has_free = true;
		win->free = pr;
	}
	sh->scene = SCENE_CUSTOM;
	shell_focus(win);
	shell_arrange(server);
}

static void walk_forget(struct pano_window *win);   /* the MOD+P walk (below) */

void shell_window_unmapped(struct pano_window *win) {
	struct pano_server *server = win->server;
	struct pano_shell *sh = win->sh;
	if (sh->fullscreen == win) sh->fullscreen = NULL;
	if (sh->bare == win) sh->bare = NULL;
	if (sh->prev_focus == win) sh->prev_focus = NULL;
	walk_forget(win);
	{   /* children marked for it are nobody's now */
		struct pano_window *w;
		wl_list_for_each(w, &server->windows, link) if (w->child_of == win) w->child_of = NULL;
	}
	menu_window_gone(win->server, win);
	prefs_learn_window(win);
	win->placed_once = false;
	if (sh->focus == win) {
		sh->focus = NULL;
		focus_recent(sh, win);
	}
	shell_arrange(server);
}

/* ---- actions ---- */

/* The picked one becomes the main window; the old main steps down into
 * its cell: they trade places and sizes (30). */
void shell_promote(struct pano_window *win) {
	if (win && win->sh && !shell_in_set(win)) shell_show_set(win->sh, win->ws);   /* from search, a taskbar, the overview */
	if (!win) return;
	if (win->nnt) {   /* to the front as on Windows; the grid stays */
		if (win->minimized) nnt_set_minimized(win, false);
		shell_focus(win);
		nnt_raise(win);
		shell_arrange(win->server);
		return;
	}
	struct pano_server *server = win->server;
	struct pano_shell *sh = win->sh;
	if (win->k == 0) win->k = 1;
	if (sh->fullscreen && sh->fullscreen != win) {
		sh->fullscreen = win;
	} else if (sh->free_mode) {
		/* free mode: it simply comes to the front */
	} else {
		struct pano_window *main = main_window(sh, win);
		if (main && main->k > win->k) {
			int k = main->k; main->k = win->k; win->k = k;
			bool hp = main->has_pos; int r = main->r, c = main->c;
			main->has_pos = win->has_pos; main->r = win->r; main->c = win->c;
			win->has_pos = hp; win->r = r; win->c = c;
			main->has_pin = win->has_pin = false;
		}
	}
	shell_focus(win);
	shell_arrange(server);
}

/* The size ladder: hidden < 1 < 2x2 < 3x3 < 4x4 < fullscreen (16, 19). */
/* big_blocks = marked (decide-several-big-blocks, IDEAS 12): in the
 * plain grid a marked window (MOD+S) that grows or shrinks takes the
 * other marked ones along, so there are several big blocks at once.
 * Auto layout keeps its one front block. */
static void marked_follow(struct pano_window *win) {
	struct pano_shell *sh = win->sh;
	if (!win->selected || sh->auto_mode || sh->free_mode || strcmp(config_get(SET_BIG_BLOCKS), "marked")) return;
	struct pano_window *w;
	for_each_on(w, sh) if (w != win && w->selected && w->k > 0) { w->k = win->k; w->has_pin = false; }
}

void shell_grow(struct pano_window *win) {
	if (!win) return;
	struct pano_shell *sh = win->sh;
	if (sh->fullscreen == win) return;
	int max = sh->grid.auto_n ? GRID_MAX_K : sh->grid.fixed_n;
	struct wlr_box sb = {0};
	shell_box(sh, &sb);
	if (sh->auto_mode && !sh->free_mode && win->k > 0) {
		if (win != main_window(sh, NULL)) { shell_promote(win); return; }
		if (sh->auto_level >= AUTO_COMPACT) sh->fullscreen = win;
		else sh->auto_level += 2;   /* everything, optimal, compact */
	}
	else if (win->k == 0) win->k = 1;
	else if (sh->free_mode && win->has_free) {
		if (win->free.w >= sb.width * 0.98) sh->fullscreen = win;
		else shell_scale_free(win, 1.25, win->free.x + win->free.w / 2, win->free.y + win->free.h / 2);
	}
	else if (win->k >= max) sh->fullscreen = win;
	else { win->k++; marked_follow(win); }
	win->has_pin = false;
	sh->scene = SCENE_CUSTOM;
	shell_focus(win);
	shell_arrange(win->server);
}

void shell_shrink(struct pano_window *win) {
	if (!win) return;
	struct pano_server *server = win->server;
	struct pano_shell *sh = win->sh;
	struct wlr_box sb = {0};
	shell_box(sh, &sb);
	if (sh->fullscreen == win) sh->fullscreen = NULL;
	else if (sh->auto_mode && !sh->free_mode && win->k > 0 && win == main_window(sh, NULL)) {
		if (sh->auto_level > AUTO_EVERYTHING) sh->auto_level -= 2;
	}
	else if (sh->free_mode && win->has_free && win->k > 0) {
		if (win->free.w <= sb.width * 0.13) win->k = 0;
		else shell_scale_free(win, 0.8, win->free.x + win->free.w / 2, win->free.y + win->free.h / 2);
	}
	else if (win->k > 0) { win->k--; if (win->k > 0) marked_follow(win); }
	win->has_pin = false;
	sh->scene = SCENE_CUSTOM;
	if (win->k == 0 && sh->focus == win) focus_recent(sh, win);
	shell_arrange(server);
}

/* Full screen is full screen (user 2026-11-29, 64): the window alone, no
 * edge bars (MOD+B and the keys still work). An app's own F11, a video
 * player, MOD+F. Maximized (shell_maximize, scene 1, growing past the
 * biggest block) also fills the screen but keeps the bars reachable (39). */
void shell_toggle_fullscreen(struct pano_window *win) {
	if (win && win->nnt) return;   /* Win32 makes its own full screen windows */
	if (!win) return;
	struct pano_shell *sh = win->sh;
	bool on = !(sh->fullscreen == win && sh->bare == win);
	sh->fullscreen = on ? win : NULL;
	sh->bare = on ? win : NULL;
	if (win->k == 0) win->k = 1;
	shell_focus(win);
	shell_arrange(win->server);
}

/* Scenes, coarse to fine (18, 22, 61). */
void shell_set_scene(struct pano_server *server, enum pano_scene scene) {
	struct pano_shell *sh = server->shell;
	sh->in_overview = false;
	struct pano_window *f = sh->focus ? sh->focus : main_window(sh, NULL);
	if (!f) return;
	sh->free_mode = false;     /* scenes are grid states */
	sh->fullscreen = NULL;
	sh->grid.min_n = 0;
	struct pano_window *w;
	for_each_on(w, sh) w->has_pin = false;

	switch (scene) {
	case SCENE_OVERVIEW:
		for_each_on(w, sh) w->k = 1;
		break;
	case SCENE_SELECTED: {
		bool any = false;
		for_each_on(w, sh) any |= w->selected;
		for_each_on(w, sh) {
			bool sel = any ? w->selected : (w == f || w == sh->prev_focus);
			w->k = sel ? 2 : 1;
		}
		break;
	}
	case SCENE_FOCUS_CHILDREN: {
		bool any = false;
		/* children: the marked ones, else all others; as many as the
		 * grid holds, the least recent hide first (23). children =
		 * per_window: only the ones marked for this window; per_window_app:
		 * its own other windows (same app) as well (decide-children-memory) */
		const char *cm = config_get(SET_CHILDREN);
		bool per = strncmp(cm, "per_window", 10) == 0, app = !strcmp(cm, "per_window_app");
		const char *fid = win_app_id(f);
		for_each_on(w, sh) {
			w->k = 0;
			if (w == f) continue;
			bool c = w->child && (!per || w->child_of == f);
			if (app && fid && *fid && win_app_id(w) && !strcmp(win_app_id(w), fid)) c = true;
			if (c) { w->k = 1; any = true; }
		}
		if (!any) for_each_on(w, sh) if (w != f) w->k = 1;
		f->k = 3;
		break;
	}
	case SCENE_FOCUS:
		/* one big; the others fill the cells around it */
		for_each_on(w, sh) w->k = 1;
		f->k = 4;
		sh->grid.min_n = 5;
		break;
	case SCENE_FULLSCREEN:
		if (f->k == 0) f->k = 1;
		sh->fullscreen = f;
		break;
	default:
		break;
	}
	sh->scene = scene;
	wlr_log(WLR_INFO, "scene %d: %s", scene, scene_name(scene));
	shell_focus(f);
	shell_arrange(server);
}

/* One key shows all; picking one returns to the scene before, with it in front (31). */
void shell_toggle_overview(struct pano_server *server, struct pano_window *pick) {
	struct pano_shell *sh = server->shell;
	struct pano_window *w;
	if (sh->in_overview) {
		sh->in_overview = false;
		sh->scene = sh->saved.scene;
		sh->fullscreen = sh->saved.fullscreen;
		sh->grid.min_n = sh->saved.min_n;
		sh->free_mode = sh->saved.free_mode;
		for_each_on(w, sh) load_state(w, &w->ov);
		struct pano_window *f = pick ? pick : sh->focus;
		if (f && f != sh->saved.focus) {
			shell_promote(f);
		} else if (f) {
			shell_focus(f);
		}
		shell_arrange(server);
		return;
	}
	sh->in_overview = true;
	sh->saved.scene = sh->scene;
	sh->saved.fullscreen = sh->fullscreen;
	sh->saved.focus = sh->focus;
	sh->saved.min_n = sh->grid.min_n;
	sh->saved.free_mode = sh->free_mode;
	sh->free_mode = false;     /* the overview is a grid, also from free mode (50) */
	for_each_on(w, sh) {
		save_state(w, &w->ov);
		w->k = 1;
		w->has_pin = false;
	}
	sh->fullscreen = NULL;
	sh->grid.min_n = 0;
	sh->scene = SCENE_OVERVIEW;
	shell_arrange(server);
}

/* Swap with the previous focus (32). */
void shell_swap_previous(struct pano_server *server) {
	struct pano_window *p = server->shell->prev_focus;
	if (p && p->mapped) shell_promote(p);
}

/* MOD+P held (32, feature-recent-walk): each press while MOD is down
 * takes the next app in the recent-use order (as it was when the walk
 * began) into the big block; MOD+Shift+P goes back. Letting MOD go
 * settles it: the chosen app is the most recent, the one in front
 * before is the previous, the ones passed over keep their old order. */
#define WALK_MAX 64
static struct {
	bool on;
	struct pano_shell *sh;
	struct pano_window *w[WALK_MAX];
	uint64_t last[WALK_MAX];
	int n, i;
} walk;

/* a window that goes during the walk is taken out of it (its slot NULL)
 * by shell_window_unmapped, so no pointer outlives its window */
static bool alive(struct pano_server *server, struct pano_window *win) {
	(void)server;
	return win && win->mapped;
}

static void walk_forget(struct pano_window *win) {
	for (int j = 0; j < walk.n; j++) if (walk.w[j] == win) walk.w[j] = NULL;
}

static void walk_screen_gone(struct pano_shell *sh) {
	if (walk.sh == sh) walk.on = false;
}

void shell_walk_recent(struct pano_server *server, int dir) {
	struct pano_shell *sh = server->shell;
	if (!walk.on || walk.sh != sh) {
		walk.n = 0;
		struct pano_window *w;
		wl_list_for_each(w, &server->windows, link) {
			if (!w->mapped || w->sh != sh || w->k <= 0 || !shell_in_set(w) || walk.n >= WALK_MAX) continue;
			int j = walk.n++;   /* insert by recency, most recent first */
			while (j > 0 && walk.w[j - 1]->last < w->last) { walk.w[j] = walk.w[j - 1]; j--; }
			walk.w[j] = w;
		}
		if (walk.n < 2) return;
		for (int j = 0; j < walk.n; j++) walk.last[j] = walk.w[j]->last;
		walk.on = true;
		walk.sh = sh;
		walk.i = 0;
	}
	for (int tries = 0; tries < walk.n; tries++) {
		walk.i = (walk.i + dir + walk.n) % walk.n;
		if (alive(server, walk.w[walk.i])) break;
	}
	struct pano_window *t = walk.w[walk.i];
	if (alive(server, t)) shell_promote(t);
}

void shell_walk_end(struct pano_server *server) {
	if (!walk.on) return;
	walk.on = false;
	struct pano_window *front = walk.w[0], *chosen = walk.w[walk.i];
	for (int j = 0; j < walk.n; j++) if (alive(server, walk.w[j])) walk.w[j]->last = walk.last[j];
	if (chosen == front || !alive(server, chosen)) return;
	if (alive(server, front)) front->last = ++server->clock;
	chosen->last = ++server->clock;
	walk.sh->prev_focus = alive(server, front) ? front : walk.sh->prev_focus;
	walk.sh->focus = chosen;
	shell_arrange(server);
}

/* MOD+K: mark or unmark the window in front as a child. You bring the
 * child forward to mark it, so whose child it is: the window in front
 * before it (children = per_window, decide-children-memory). */
void shell_mark_child(struct pano_window *win) {
	if (!win) return;
	win->child = !win->child;
	struct pano_window *p = win->sh->prev_focus;
	win->child_of = win->child && p && p != win ? p : NULL;
}

/* Window sets (feature-workspaces, IDEAS 45; workspaces = on): four per
 * screen, MOD+F1..F4 shows one, MOD+Shift+F1..F4 sends the window in
 * front there. A screen shows one set; new windows join it; a window of
 * another set brought forward (search, a taskbar, the overview) shows
 * its set. Windows keep their sizes and places in their set. */
#define SETS 4
void shell_show_set(struct pano_shell *sh, int set) {
	if (!sh || set < 0 || set >= SETS || !shell_sets_on()) return;
	if (sh->ws == set) return;
	sh->ws = set;
	sh->in_overview = false;
	sh->fullscreen = NULL;
	if (sh->focus && sh->focus->ws != set) sh->focus = NULL;
	if (sh->prev_focus && sh->prev_focus->ws != set) sh->prev_focus = NULL;
	walk.on = false;
	struct pano_window *f = sh->focus ? sh->focus : most_recent(sh, NULL);
	if (f) shell_focus(f);
	else if (sh->server->shell == sh) wlr_seat_keyboard_notify_clear_focus(sh->server->seat);
	notice(sh->server, "Set %d", set + 1);
	wlr_log(WLR_INFO, "window set %d shown", set + 1);
	state_changed(sh->server);
	shell_arrange(sh->server);
}

void shell_send_to_set(struct pano_window *win, int set) {
	if (!win || !win->sh || set < 0 || set >= SETS || !shell_sets_on() || win->ws == set) return;
	struct pano_shell *sh = win->sh;
	win->ws = set;
	win->has_pos = win->has_pin = false;
	if (sh->fullscreen == win) sh->fullscreen = NULL;
	if (sh->prev_focus == win) sh->prev_focus = NULL;
	if (sh->focus == win) focus_recent(sh, win);
	notice(win->server, "To set %d", set + 1);
	state_changed(win->server);
	shell_arrange(win->server);
}

/* Move one cell (28). */
void shell_move_cell(struct pano_window *win, int dr, int dc) {
	if (!win || win->k == 0) return;
	struct pano_shell *sh = win->sh;
	if (sh->free_mode && win->has_free) {
		struct wlr_box sb;
		if (!shell_box(sh, &sb)) return;
		win->free.x += dc * sb.width / 16.0;
		win->free.y += dr * sb.height / 16.0;
		shell_arrange(win->server);
		return;
	}
	if (!win->has_pos) return;
	int k = win->k < sh->n ? win->k : sh->n;
	int r = win->r + dr, c = win->c + dc;
	if (r < 0) r = 0;
	if (c < 0) c = 0;
	if (r > sh->n - k) r = sh->n - k;
	if (c > sh->n - k) c = sh->n - k;
	win->has_pin = true; win->pin_r = r; win->pin_c = c;
	shell_arrange(win->server);
}

void shell_close(struct pano_window *win) {
	if (win) win_close(win);
}

void shell_toggle_tile(struct pano_server *server, enum pano_tile_kind kind) {
	server->shell->tiles[kind].on = !server->shell->tiles[kind].on;
	shell_arrange(server);
}

/* The app's own minimize button: down to a miniature (65). */
void shell_minimize(struct pano_window *win) {
	if (!win) return;
	if (win->nnt) { nnt_set_minimized(win, true); return; }
	struct pano_server *server = win->server;
	struct pano_shell *sh = win->sh;
	if (sh->fullscreen == win) sh->fullscreen = NULL;
	if (sh->free_mode && win->has_free) {
		struct wlr_box sb;
		if (!win->minimized) { win->minimized = true; win->unmin = win->free; }
		if (shell_box(sh, &sb)) {
			shell_scale_free(win, sb.width * 0.2 / win->free.w,
				win->free.x + win->free.w / 2, win->free.y + win->free.h / 2);
		}
	} else if (win->k > 1) {
		win->k = 1;
		win->has_pin = false;
	}
	sh->scene = SCENE_CUSTOM;
	if (sh->focus == win) focus_recent(sh, win);
	shell_arrange(server);
}

/* back from a minimize: its place before (free mode) */
void shell_restore(struct pano_window *win) {
	if (!win || !win->minimized) return;
	if (win->nnt) { nnt_set_minimized(win, false); return; }
	win->minimized = false;
	if (win->sh->free_mode) win->free = win->unmin;
}

/* The app's own maximize button: into the big picture, or fullscreen if
 * it already is the big picture (or there is none) (66). */
bool shell_bare(struct pano_server *server) {
	struct pano_shell *sh = server->shell;
	return sh->bare && sh->fullscreen == sh->bare;
}

void shell_maximize(struct pano_window *win) {
	if (!win || win->nnt) return;   /* NNT maximizes its windows itself (the work area) */
	struct pano_shell *sh = win->sh;
	if (sh->fullscreen == win) {
		sh->fullscreen = sh->bare = NULL;
		shell_arrange(win->server);
		return;
	}
	if (!sh->free_mode) {
		struct pano_window *main = main_window(sh, win);
		if (main && main->k > win->k) {
			shell_promote(win);
			return;
		}
	}
	/* maximized: the screen, the bars still reachable */
	sh->fullscreen = win;
	sh->bare = NULL;
	if (win->k == 0) win->k = 1;
	shell_focus(win);
	shell_arrange(win->server);
}

/* Grid <-> free; each keeps its own places (48, 49). */
void shell_toggle_free(struct pano_server *server) {
	struct pano_shell *sh = server->shell;
	if (sh->in_overview) shell_toggle_overview(server, NULL);
	sh->free_mode = !sh->free_mode;
	if (sh->free_mode) {
		struct pano_window *w;
		for_each_on(w, sh) {
			if (!w->has_free && w->visible && w->placed_once) {
				w->free = w->target;
				w->has_free = true;
			}
			if (w->k == 0 && w->has_free) w->k = 1;
		}
	}
	sh->scene = SCENE_CUSTOM;
	wlr_log(WLR_INFO, "layout: %s", sh->free_mode ? "free" : "grid");
	shell_arrange(server);
}

/* A click on a shared cell (82): its apps come out into whole cells,
 * side by side, the others move around them. Room comes from a bigger
 * grid ("grow"), or the least recent apps share a cell instead
 * ("repack"); "smart" grows while the grid can, else repacks. */
void shell_unpack(struct pano_window *win) {
	struct pano_shell *sh = win->sh;
	struct pano_server *server = win->server;
	struct pano_window *w, *members[4];
	int nm = 0;
	for_each_on(w, sh) {
		if (w->sub && w->k > 0 && w->r == win->r && w->c == win->c && w != win && nm < 3) members[nm++] = w;
	}
	members[nm++] = win;   /* the clicked one last: the most recent */
	const char *how = config_get(SET_UNPACK);
	bool grow = false;
	if (strcmp(how, "repack") != 0) {
		if (sh->auto_mode && sh->scene == SCENE_CUSTOM) {
			/* toward "everything" until all have whole cells */
			struct pano_window *front = main_window(sh, NULL);
			int apps = 0, tiles = 0, n, k;
			for_each_on(w, sh) if (w != front && w->k > 0) apps++;
			for (int t = 0; t < TILE_COUNT; t++) tiles += sh->tiles[t].on;
			for (int l = sh->auto_level - 2; l >= AUTO_EVERYTHING && !grow; l -= 2) {
				if (grid_auto_pick(apps, tiles, l, &n, &k) && apps + tiles <= n * n - k * k) {
					sh->auto_level = l;
					grow = true;
				}
			}
		} else if (!sh->grid.auto_n && sh->grid.fixed_n < GRID_MAX_N) {
			sh->grid.fixed_n++;
			grow = true;
		}
		if (!grow && !strcmp(how, "grow")) wlr_log(WLR_INFO, "unpack: the grid cannot grow; repacking");
	}
	int r = win->r, c = win->c;
	for (int i = 0; i < nm; i++) {
		members[i]->group = 1;
		members[i]->last = ++server->clock;   /* recent: the others give way */
		members[i]->has_pos = members[i]->has_pin = false;
	}
	win->has_pos = true; win->r = r; win->c = c;   /* the group starts where it was */
	wlr_log(WLR_INFO, "unpack %d apps (%s)", nm, grow ? "grid grows" : "the least recent share a cell");
	shell_arrange(server);
	for (int i = 0; i < nm; i++) members[i]->group = 0;
}

/* The east bar's layout buttons: 0 grid, 1 auto, 2 free. */
void shell_set_layout(struct pano_server *server, int mode) {
	struct pano_shell *sh = server->shell;
	if (sh->free_mode != (mode == 2)) shell_toggle_free(server);
	if (sh->auto_mode != (mode == 1)) {
		sh->auto_mode = mode == 1;
		sh->auto_n = sh->auto_k = 0;
	}
	sh->scene = SCENE_CUSTOM;
	shell_arrange(server);
}

void shell_set_auto_level(struct pano_server *server, int level) {
	server->shell->auto_level = level;
	shell_arrange(server);
}

/* Grid <-> auto (81); free mode stays as it is. */
void shell_toggle_auto(struct pano_server *server) {
	struct pano_shell *sh = server->shell;
	if (sh->in_overview) shell_toggle_overview(server, NULL);
	sh->auto_mode = !sh->auto_mode;
	sh->free_mode = false;
	sh->auto_n = sh->auto_k = 0;
	sh->scene = SCENE_CUSTOM;
	wlr_log(WLR_INFO, "layout: %s", sh->auto_mode ? "auto" : "grid");
	shell_arrange(server);
}

void shell_scale_free(struct pano_window *win, double f, double ax, double ay) {
	struct wlr_box sb;
	if (!win->has_free || !shell_box(win->sh, &sb)) return;
	struct pano_rect r = win->free;
	double nw = fmax(sb.width * 0.12, fmin(sb.width, r.w * f)), s = nw / r.w;
	win->free = (struct pano_rect){ ax - (ax - r.x) * s, ay - (ay - r.y) * s, nw, r.h * s };
}

/* Render modes: a window cycles default, full, tile, slow, snapshot;
 * the global default cycles full, tile, slow, snapshot (53). */
void shell_cycle_render(struct pano_server *server, struct pano_window *win) {
	if (win) {
		win->render = (enum render_mode)((win->render + 1) % 5);
		wlr_log(WLR_INFO, "render %s: %s", win_app_id(win) ? win_app_id(win) : "?",
			render_name(win->render));
	} else {
		server->default_render = server->default_render >= RENDER_SNAPSHOT ? RENDER_FULL : server->default_render + 1;
		wlr_log(WLR_INFO, "default render: %s", render_name(server->default_render));
	}
	shell_arrange(server);
}

/* ---- screens (multi-monitor) ---- */

void shell_set_current(struct pano_server *server, struct pano_shell *sh) {
	if (!sh || sh == server->shell) return;
	server->shell = sh;
	/* the keyboard goes along to that screen's focus, if it has one */
	if (sh->focus && sh->focus->mapped) shell_focus(sh->focus);
	server_schedule_frame(server);
}

struct pano_shell *shell_at(struct pano_server *server, double x, double y) {
	struct wlr_output *wo = wlr_output_layout_output_at(server->output_layout, x, y);
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		if (o->wlr_output == wo) return &o->shell;
	}
	return NULL;
}

void shell_move_to_screen(struct pano_window *win, struct pano_shell *to) {
	struct pano_shell *from = win->sh;
	if (!to || to == from) return;
	if (from) {
		if (from->fullscreen == win) from->fullscreen = NULL;
		if (from->bare == win) from->bare = NULL;
		if (from->prev_focus == win) from->prev_focus = NULL;
		if (from->focus == win) from->focus = most_recent(from, win);
	}
	win->sh = to;
	win->ws = to->ws;
	win->home[0] = 0;   /* moved by the user: here it stays */
	/* a fresh place there: one cell, the grid finds it; free mode, a default spot */
	win->k = 1;
	win->has_pos = win->has_pin = false;
	win->has_free = false;
	win->placed_once = false;
	if (win->mapped) {
		shell_focus(win);
		shell_arrange(win->server);
	}
}

void shell_next_screen(struct pano_window *win, int dir) {
	if (!win || !win->sh || !win->sh->output) return;
	/* out of the overview first: it would keep the window's place empty */
	if (win->sh->in_overview && win->sh == win->server->shell) shell_toggle_overview(win->server, NULL);
	struct wl_list *head = &win->server->outputs, *l = &win->sh->output->link;
	l = dir > 0 ? l->next : l->prev;
	if (l == head) l = dir > 0 ? l->next : l->prev;
	struct pano_output *o = wl_container_of(l, o, link);
	shell_move_to_screen(win, &o->shell);
}

/* Screens by name (feature-hotplug-lid, IDEAS 112): a screen that goes
 * (unplugged, lid closed, a dock) keeps its layout settings here, and
 * the windows that had to leave it remember it (win->home); when a screen
 * of that name comes again both come back. */
#define SCREEN_MEM 8
static struct screen_mem {
	char name[32];
	struct grid_opts grid;
	bool auto_mode, free_mode, tiles[TILE_COUNT];
	int auto_level, ws;
	uint64_t when;
} smem[SCREEN_MEM];

static void screen_remember(struct pano_shell *sh) {
	const char *name = sh->output->wlr_output->name;
	struct screen_mem *m = NULL;
	for (int i = 0; i < SCREEN_MEM && !m; i++) if (!strcmp(smem[i].name, name)) m = &smem[i];
	for (int i = 0; i < SCREEN_MEM && !m; i++) if (!smem[i].name[0]) m = &smem[i];
	if (!m) {   /* full: the oldest goes */
		m = &smem[0];
		for (int i = 1; i < SCREEN_MEM; i++) if (smem[i].when < m->when) m = &smem[i];
	}
	snprintf(m->name, sizeof(m->name), "%s", name);
	m->grid = sh->grid;
	m->auto_mode = sh->auto_mode;
	m->free_mode = sh->free_mode;
	m->auto_level = sh->auto_level;
	m->ws = sh->ws;
	for (int t = 0; t < TILE_COUNT; t++) m->tiles[t] = sh->tiles[t].on;
	m->when = now_ms();
}

static void screen_recall(struct pano_shell *sh) {
	const char *name = sh->output->wlr_output->name;
	for (int i = 0; i < SCREEN_MEM; i++) {
		struct screen_mem *m = &smem[i];
		if (strcmp(m->name, name)) continue;
		sh->grid = m->grid;
		sh->auto_mode = m->auto_mode;
		sh->free_mode = m->free_mode;
		sh->auto_level = m->auto_level;
		sh->ws = m->ws;
		for (int t = 0; t < TILE_COUNT; t++) if (m->tiles[t]) sh->tiles[t].on = true;
		m->name[0] = 0;
		wlr_log(WLR_INFO, "screen %s: back, its layout as before", name);
		return;
	}
}

void shell_output_added(struct pano_output *output) {
	struct pano_server *server = output->server;
	struct pano_shell *sh = &output->shell;
	bool first = server->shell == &server->shell0;
	screen_init(sh, server, output);
	if (first) {
		/* the first screen takes over the stand-in: tiles, windows, focus */
		struct pano_shell *s0 = &server->shell0;
		for (int t = 0; t < TILE_COUNT; t++) sh->tiles[t].on = s0->tiles[t].on;
		sh->focus = s0->focus;
		sh->prev_focus = s0->prev_focus;
		s0->focus = s0->prev_focus = NULL;
		server->shell = sh;
	}
	if (!first) screen_recall(sh);
	struct pano_window *w;
	int back = 0;
	wl_list_for_each(w, &server->windows, link) {
		if (!w->sh || !w->sh->output) w->sh = server->shell;
		/* the windows that had to leave this screen come back to it */
		if (w->home[0] && !strcmp(w->home, output->wlr_output->name)) {
			struct pano_shell *from = w->sh;
			if (from != sh) {
				if (from->fullscreen == w) from->fullscreen = NULL;
				if (from->bare == w) from->bare = NULL;
				if (from->prev_focus == w) from->prev_focus = NULL;
				if (from->focus == w) from->focus = most_recent(from, w);
				w->sh = sh;
				w->ws = sh->ws;
			}
			if (w->k > 0) w->k = w->home_k > 0 ? w->home_k : 1;   /* its size there (a hidden one stays hidden) */
			if (w->nnt && w->xsurface)   /* NNT: where it was */
				wlr_xwayland_surface_configure(w->xsurface, (int16_t)w->nnt_hx, (int16_t)w->nnt_hy,
					w->xsurface->width, w->xsurface->height);
			w->has_pos = w->has_pin = w->has_free = false;
			w->placed_once = false;
			back++;
			w->home[0] = 0;
		}
	}
	if (back) wlr_log(WLR_INFO, "screen %s: %d window(s) back on it", output->wlr_output->name, back);
	if (first) screen_recall(sh);
	shell_arrange(server);
}

/* An NNT window whose screen went: onto the screen that takes it, at the
 * same offset if that screen's place is still known, inside it either way
 * (as Windows does with a monitor unplugged); its place is kept for the
 * screen's return. */
static void nnt_off_screen(struct pano_window *w, struct pano_shell *gone, struct pano_shell *to) {
	struct wlr_xwayland_surface *xs = w->xsurface;
	struct wlr_box gb, tb;
	w->nnt_hx = xs->x;
	w->nnt_hy = xs->y;
	if (!shell_box(to, &tb)) return;   /* no screen left: it waits where it is */
	int x, y;
	if (shell_box(gone, &gb)) { x = tb.x + (xs->x - gb.x); y = tb.y + (xs->y - gb.y); }
	else { x = tb.x + (tb.width - xs->width) / 2; y = tb.y + (tb.height - xs->height) / 2; }
	if (x + xs->width > tb.x + tb.width) x = tb.x + tb.width - xs->width;
	if (y + xs->height > tb.y + tb.height) y = tb.y + tb.height - xs->height;
	if (x < tb.x) x = tb.x;
	if (y < tb.y) y = tb.y;
	wlr_xwayland_surface_configure(xs, (int16_t)x, (int16_t)y, xs->width, xs->height);
}

void shell_output_removed(struct pano_output *output) {
	struct pano_server *server = output->server;
	struct pano_shell *gone = &output->shell;
	walk_screen_gone(gone);
	/* its windows go to another screen, or wait for one */
	struct pano_shell *to = &server->shell0;
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		if (o != output) { to = &o->shell; break; }
	}
	if (server->shell == gone) server->shell = to;
	screen_remember(gone);
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (w->sh != gone) continue;
		if (!w->home[0]) {   /* back there when it comes again (not if it was moved on before) */
			snprintf(w->home, sizeof(w->home), "%s", output->wlr_output->name);
			w->home_k = w->k;
		}
		w->sh = NULL;
		w->k = w->k > 0 ? 1 : 0;
		w->has_pos = w->has_pin = w->has_free = false;
		w->placed_once = false;
		w->sh = to;
		if (w->nnt && w->xsurface) nnt_off_screen(w, gone, to);
	}
	if (to == &server->shell0) {
		/* nothing left to show on: keep the tiles for the next screen */
		for (int t = 0; t < TILE_COUNT; t++) to->tiles[t].on = gone->tiles[t].on;
	}
	if (!to->focus) to->focus = gone->focus && gone->focus->sh == to ? gone->focus : NULL;
}
