/* Panorama: shared types. */
#ifndef PANORAMA_H
#define PANORAMA_H

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/box.h>
struct wlr_xdg_toplevel_icon_v1;
#include "layout.h"

struct wlr_xwayland;
struct wlr_xwayland_surface;

enum pano_scene {
	SCENE_CUSTOM = 0,
	SCENE_FULLSCREEN = 1,      /* the numbers are the keys: Super+1..5 (61, 63) */
	SCENE_FOCUS = 2,
	SCENE_FOCUS_CHILDREN = 3,
	SCENE_SELECTED = 4,
	SCENE_OVERVIEW = 5,
};

/* How an app draws while it is small (51-58); global default and per window. */
enum pano_tile_kind { TILE_HELP, TILE_MONITOR, TILE_SETTINGS, TILE_NOTIFY, TILE_TRAY, TILE_COUNT };

enum render_mode {
	RENDER_DEFAULT = 0,        /* per window: follow the global default */
	RENDER_FULL,               /* full size, scaled; live */
	RENDER_TILE,               /* told its real tile size: reflows, less memory */
	RENDER_SLOW,               /* full size; a few frames a second while small */
	RENDER_SNAPSHOT,           /* full size; asleep while small, its last big frame shown */
};

enum cursor_mode {
	CURSOR_PASSTHROUGH,
	CURSOR_PRESS,              /* MOD+button down on a window, not moved yet */
	CURSOR_DRAG,               /* dragging a window (25, 27) */
	CURSOR_SCALE,              /* the app's edge dragged: resize (102) */
};

struct pano_rect { double x, y, w, h; };

/* a window's grid state, saved for "overview and back" and during a drag */
struct pano_saved { int k; bool has_pos, has_pin; int r, c, pin_r, pin_c; };

struct pano_window {
	struct wl_list link;               /* server.windows */
	struct pano_server *server;
	struct pano_shell *sh;             /* its screen */
	struct wlr_xdg_toplevel *xdg_toplevel;   /* a Wayland app, or... */
	struct wlr_xwayland_surface *xsurface;   /* ...an X11 app (Xwayland) */
	bool mapped;                       /* shown as a window of its own */
	/* A dialog is merged into its main window: no tile of its own, drawn
	 * centred on it at its scale, and it takes the keyboard. */
	bool dialog;                       /* shown as a dialog (then mapped is false) */
	struct pano_window *owner;         /* its main window, while a dialog */
	struct wl_list dialogs;            /* a main window's dialogs, oldest first */
	struct wl_list dialog_link;

	/* layout state */
	int k;                             /* grid size, 0 = hidden */
	bool has_pos; int r, c;
	bool has_pin; int pin_r, pin_c;
	uint64_t last;                     /* recency */
	bool selected, child;              /* for scenes 4 and 3 */
	struct pano_window *child_of;      /* children=per_window: whose child (decide-children-memory) */
	int ws;                            /* its window set, 0..3 (feature-workspaces) */
	char home[32];                     /* the screen it had to leave (unplugged, lid): back when it returns */
	int home_k;                        /* its size there */
	int sub;                           /* a quarter of a shared cell (68), 0 = whole */
	int group;                         /* unpacking: keep these together (82) */
	bool has_free; struct pano_rect free;   /* its place in free mode (48, 49) */
	/* a Win32 window from NNT (feature-nnt-windows): out of the grid, where
	 * it asked to be, 1:1, above the tiles in its own stacking order */
	bool nnt; uint64_t nz;
	int nnt_hx, nnt_hy;                /* its place before its screen went (back when it returns) */
	bool minimized; struct pano_rect unmin; /* free mode: its place before minimize */
	enum render_mode render;
	uint64_t last_done_ms;             /* last frame callback sent */
	bool frozen; uint64_t frozen_since_ms;
	bool told_suspended;               /* the honest state last sent (89) */
	struct wlr_xdg_toplevel_icon_v1 *icon;   /* its own icon (72), or NULL */
	struct wlr_texture *icon_tex; struct wlr_buffer *icon_tex_buf;
#define MIP_LEVELS 4
	struct wlr_buffer *mip_buf[MIP_LEVELS];      /* halvings for small tiles (54) */
	struct wlr_texture *mip_tex[MIP_LEVELS];
	int mip_w[MIP_LEVELS], mip_h[MIP_LEVELS], mip_have;
	bool mip_dirty;
	uint64_t mip_fail_ms;              /* last failed allocation: retry later */
	uint64_t used_ms;          /* last focused (or mapped): the budget's order */
	bool budget_tile;          /* told its tile size to save GPU memory (71) */
	uint64_t mapped_ms;                /* when it appeared (activation) */
	bool attention; uint64_t attention_ms;   /* asked to come forward: pulses (35) */
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wl_list tiles;          /* panorama-tile-v1 objects following it (state_mirror.c) */
	char *mirrored;                /* the state line last sent to them / its X11 property */
	/* the theme would frame it (105, protocols.c frame_wanted); drawn: not yet */
	bool frame, frame_decided;
	int pid;                           /* its process (76) */
	unsigned id;                       /* for the state API (89); 0 until sent */
	double cpu, rss_mb;                /* its process tree: percent, MB */
	bool unresponsive, ping_failed;    /* missed a ping */
	void *pinger;
	struct pano_saved ov, dsave;

	/* on screen */
	bool visible;
	struct pano_rect target, cur;      /* tile rect, layout coords; cur animates */
	bool placed_once;
	int cfg_w, cfg_h;                  /* size we told the app */
	double told_scale;               /* the scale it was told (shell_client_scale) */
	bool told_full;                    /* told it is full screen (64) */

	struct wl_listener map, unmap, commit, destroy;
	struct wl_listener request_move, request_resize, request_maximize, request_fullscreen, request_minimize;
};

struct pano_popup {
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit, destroy;
};


struct pano_keyboard {
	struct wl_list link;
	struct pano_server *server;
	struct wlr_keyboard *wlr_keyboard;
	struct wl_listener modifiers, key, destroy;
};

/* One per screen (multi-monitor: each has its own grid, scene, layout
 * style and tiles); server->shell is the current one. */
struct pano_shell {
	struct pano_server *server;
	int ws;                            /* the window set shown (feature-workspaces) */
	struct pano_output *output;        /* NULL: the stand-in before any screen */
	struct grid_opts grid;
	int n;                             /* current grid size */
	bool has_status; struct pano_rect status;
	/* shell tiles: grid cells like a window, drawn by Panorama (69, 77) */
	struct pano_tile {
		bool on, shown, has_pos;
		int r, c;
		struct pano_rect rect;
	} tiles[TILE_COUNT];
	enum pano_scene scene;
	bool free_mode;                    /* grid or free placement (48) */
	bool auto_mode;                    /* grid that follows the apps (81) */
	int auto_level;                    /* AUTO_EVERYTHING .. AUTO_COMPACT */
	int auto_n, auto_k;                /* what it picked last */
	struct pano_window *focus, *prev_focus;   /* this screen's */
	struct pano_window *fullscreen;    /* fills the screen: maximized, bars reachable (39) */
	struct pano_window *bare;          /* ... and truly full screen: no bars (64); == fullscreen */

	/* overview and back (31) */
	bool in_overview;
	struct {
		enum pano_scene scene;
		struct pano_window *fullscreen, *focus;
		int min_n;
		bool free_mode;
	} saved;
};

struct pano_output {
	struct wl_list link;
	struct pano_server *server;
	struct wlr_output *wlr_output;
	uint64_t last_frame_ns;
	struct wl_listener frame, request_state, destroy;
	struct pano_shell shell;           /* its own layout */
};

struct pano_drag {
	struct pano_window *win;
	double off_x, off_y;               /* pointer - window origin */
	double press_x, press_y;
	bool tile_click;                   /* a plain press on a tile: its click on release (68) */
	struct pano_window *swap;          /* hovering the main window: swap on drop */
	struct pano_rect swap_rect;
	bool has_ghost; struct pano_rect ghost;
};

struct pano_server {
	struct wl_display *wl_display;
	struct wlr_backend *backend;
	struct wlr_session *session;       /* own console (DRM): VT switching; else NULL */
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wl_listener renderer_lost;        /* a GPU reset (91) */
	struct wl_event_source *renderer_redo;   /* the new renderer, made when idle */
	bool cpu_render;   /* no GPU: wlroots' pixman renderer (70) */
	bool safe;         /* safe mode (91): CPU drawing, plain grid, no helpers, no Xwayland */
	bool gpu_full;     /* on the CPU because the GPU had no memory left */
	int outputs_failed;   /* screens left off: no buffer for them */
	struct wlr_compositor *compositor;
	struct wlr_output_layout *output_layout;
	struct wl_list outputs;
	struct wl_list parked;             /* screens turned off by the lid (feature-hotplug-lid) */
	bool lid_closed;
	struct wlr_xdg_shell *xdg_shell;
	struct wl_list windows;
	struct wlr_xwayland *xwayland;     /* X11 apps; NULL if it could not start */
	struct wl_list xpopups;            /* X11 menus and tooltips (override redirect) */
	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wlr_seat *seat;
	struct wl_list keyboards;
	uint32_t mod;                      /* WLR_MODIFIER_LOGO, or ALT when nested */
	const char *term;
	char notice[160];      /* a short message over everything (91) */
	uint64_t notice_ms;    /* when it goes; 0: none */

	enum cursor_mode cursor_mode;
	struct pano_drag drag;
	struct pano_shell *shell;          /* the current screen's (pointer, focus) */
	struct pano_shell shell0;          /* stand-in while there is no screen */
	enum render_mode default_render;
	uint64_t clock;                    /* recency of windows, all screens */
	bool animating;
	struct wl_event_source *tick;      /* once a second: the clock */
	struct wl_event_source *slow_timer; /* wakes slow windows (58) */
	bool swallow_release;              /* a click the shell took */
	int launching;                     /* apps started, no window yet: busy pointer */
	uint64_t launch_ms;
	struct wl_listener new_output, new_xdg_toplevel, new_xdg_popup, new_surface;
	struct wl_listener cursor_motion, cursor_motion_absolute, cursor_button, cursor_axis, cursor_frame;
	struct wl_listener touch_down, touch_up, touch_motion, touch_cancel, touch_frame;   /* feature-touch */
	struct wl_listener swipe_begin, swipe_update, swipe_end, pinch_begin, pinch_update, pinch_end, hold_begin, hold_end;
	bool has_touch;
	struct wl_listener new_input, request_cursor, pointer_focus_change, request_set_selection;
	bool update_exec;                  /* ending to exec the new build (100) */
	/* resizing by the app's own edge (102): free layout scales, the grid steps */
	struct { struct pano_window *win; double x0, y0; struct pano_rect r0; uint32_t edges; bool own; } scale;
};

/* main.c */
void server_schedule_frame(struct pano_server *server);
/* a window's life, whatever its kind (main.c, xwayland.c) */
void window_mapped(struct pano_window *win);
void window_unmapped(struct pano_window *win);
void window_free(struct pano_window *win);

/* window.c: what Panorama asks of a window, Wayland or X11 */
struct pano_window *win_from_surface(struct pano_server *server, struct wlr_surface *surface);
struct pano_window *win_parent(struct pano_window *w);
void win_dialog_offset(struct pano_window *d, int *dx, int *dy);
struct pano_window *win_top_dialog(struct pano_window *w);
struct wlr_surface *win_surface(struct pano_window *w);
bool win_ready(struct pano_window *w);
struct wlr_box win_geometry(struct pano_window *w);
const char *win_app_id(struct pano_window *w);
const char *win_title(struct pano_window *w);
void win_configure(struct pano_window *w, int width, int height);
void win_set_activated(struct pano_window *w, bool on);
void win_set_fullscreen(struct pano_window *w, bool on);
void win_update_state(struct pano_window *w);
void win_close(struct pano_window *w);
void win_for_each_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data);
void win_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data);
struct wlr_surface *win_surface_at(struct pano_window *w, double rx, double ry,
	double *sx, double *sy, bool *popup);
pid_t win_pid(struct pano_window *w);
bool win_ping_idle(struct pano_window *w);
void win_ping(struct pano_window *w);
struct wl_signal *win_ping_timeout_signal(struct pano_window *w);

/* xwayland.c: X11 apps as windows */
void xwayland_init(struct pano_server *server);
void xwayland_cursor_refresh(struct pano_server *server);
bool xwayland_can_ping(struct wlr_xwayland_surface *xs);
void xwayland_recentre_dialogs(struct pano_window *main);
void xwayland_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data);
struct wlr_surface *xwayland_popup_surface_at(struct pano_window *w, double rx, double ry,
	double *sx, double *sy);
/* the current screen's box (layout coordinates) */
bool screen_box(struct pano_server *server, struct wlr_box *box);
bool shell_box(struct pano_shell *sh, struct wlr_box *box);
void spawn(const char *cmd);
/* an app: in its own systemd user scope when there is a user manager,
 * so panorama-prio can weigh it (prio.c) */
double shell_client_scale(struct pano_shell *sh);
struct pano_window *shell_front(struct pano_shell *sh);
void shell_walk_recent(struct pano_server *server, int dir);
void shell_walk_end(struct pano_server *server);
void shell_mark_child(struct pano_window *win);
void shell_show_set(struct pano_shell *sh, int set);
void shell_send_to_set(struct pano_window *win, int set);
bool shell_sets_on(void);
bool shell_in_set(struct pano_window *win);
void surface_scale(struct pano_server *server, struct wlr_surface *surface, double scale);
void window_scale(struct pano_window *w);
void spawn_app(const char *cmd);
void prio_init(struct pano_server *server);
void prio_tick(struct pano_server *server);
/* start an app: spawn, and the pointer shows it is coming (input.c) */
void launch(struct pano_server *server, const char *cmd);
/* some terminal, always (91): the chosen one, else the next installed */
void launch_terminal(struct pano_server *server);
/* the command for a terminal: a bare "foot" gets a larger font unless
 * configured (99); anything else comes back as it is (out unused) */
const char *terminal_cmd(const char *term, char *out, size_t n);
/* Panorama's own apps (panorama-clock, panorama-help: 86): next to the
 * panorama binary, else in PATH */
bool own_app_path(const char *name, char *out, size_t n);
void own_apps_start(struct pano_server *server);
/* MOD+H and the like: bring the app to the front; again (in front): close
 * it; not running: start it. false: not installed */
bool own_app_toggle(struct pano_server *server, const char *app_id);
struct pano_window *shell_find_app(struct pano_shell *sh, const char *app_id);
/* the next window of this app (within 5 s) comes in as a tile, without the focus */
void shell_expect_quiet(const char *app_id);
/* a short message top centre for a few seconds, even in full screen (91) */
void server_sleep(struct pano_server *server, bool going);
void server_new_switch(struct pano_server *server, struct wlr_input_device *device);   /* logind PrepareForSleep (feature-hotplug-lid) */
void notice(struct pano_server *server, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void launch_tick(struct pano_server *server);
void launch_arrived(struct pano_server *server);
const char *cursor_idle_name(struct pano_server *server);
void cursor_refresh(struct pano_server *server);

/* shell.c */
void shell_init(struct pano_server *server);
/* screens come and go (multi-monitor) */
void shell_output_added(struct pano_output *output);
void shell_output_removed(struct pano_output *output);
/* the screen under a point, NULL if none; making a screen current */
struct pano_shell *shell_at(struct pano_server *server, double x, double y);
void shell_set_current(struct pano_server *server, struct pano_shell *sh);
/* a window to another screen: the next one (dir 1/-1), or a given one */
void shell_move_to_screen(struct pano_window *win, struct pano_shell *to);
void shell_next_screen(struct pano_window *win, int dir);
void shell_window_mapped(struct pano_window *win);
void shell_window_unmapped(struct pano_window *win);
void shell_arrange(struct pano_server *server);
void shell_screen_changed(struct pano_server *server);
void shell_focus(struct pano_window *win);
void shell_touch(struct pano_window *win);
void shell_promote(struct pano_window *win);
void shell_grow(struct pano_window *win);
void shell_shrink(struct pano_window *win);
/* the app asked to be resized by its edge (102) */
void scale_begin(struct pano_server *server, struct pano_window *win, uint32_t edges);
void shell_toggle_fullscreen(struct pano_window *win);   /* full screen: no bars (64) */
bool shell_bare(struct pano_server *server);   /* the current screen is truly full screen */
void shell_set_scene(struct pano_server *server, enum pano_scene scene);
void shell_toggle_overview(struct pano_server *server, struct pano_window *pick);
void shell_swap_previous(struct pano_server *server);
void shell_move_cell(struct pano_window *win, int dr, int dc);
void shell_close(struct pano_window *win);
void protocols_init(struct pano_server *server);
struct wlr_texture *win_icon(struct pano_window *w, int px);
void win_icon_free(struct pano_window *w);
void win_icon_drop_texture(struct pano_window *w);
void decoration_apply(struct pano_window *win);
/* the theme's frame policy for this window (105) */
bool frame_wanted(struct pano_window *win);
uint64_t now_ms(void);
void shell_minimize(struct pano_window *win);
void nnt_arrange(struct pano_server *server);
void nnt_raise(struct pano_window *w);
void nnt_set_minimized(struct pano_window *w, bool on);
bool xwayland_is_nnt(struct wlr_xwayland_surface *xs);
void xwayland_workarea(struct pano_server *server);
void input_test_pointer(struct pano_server *server, const char *line);
void input_warp(struct pano_server *server, const char *line);
void shell_restore(struct pano_window *win);
void shell_toggle_tile(struct pano_server *server, enum pano_tile_kind kind);
void shell_maximize(struct pano_window *win);
void shell_toggle_free(struct pano_server *server);
void shell_toggle_auto(struct pano_server *server);
void shell_set_layout(struct pano_server *server, int mode);   /* 0 grid, 1 auto, 2 free */
void shell_set_auto_level(struct pano_server *server, int level);
void shell_unpack(struct pano_window *win);
void shell_canvas(struct pano_shell *sh, int *w, int *h);   /* the size apps draw at (90) */

/* the grid state for apps (89): src/state.c */
bool safe_mode(void);   /* PANORAMA_SAFE=1: the smallest Panorama (91) */
void state_env(void);
void state_init(struct pano_server *server);
void state_changed(struct pano_server *server);
const char *auto_level_name(int level);
void shell_scale_free(struct pano_window *win, double f, double ax, double ay);
void shell_cycle_render(struct pano_server *server, struct pano_window *win);
enum render_mode window_render(struct pano_window *win);
bool window_big(struct pano_window *win);
const char *render_name(enum render_mode mode);
int windows_in_order(struct pano_server *server, struct pano_window **out, int max);
struct pano_window *shell_main_window(struct pano_server *server, struct pano_window *except);
const char *scene_name(enum pano_scene scene);

/* render.c */
void output_frame(struct wl_listener *listener, void *data);
void window_transform(struct pano_window *win, double *x0, double *y0, double *s);

/* input.c */
void input_init(struct pano_server *server);
void cursor_update_focus(struct pano_server *server, uint32_t time);
struct pano_window *window_at(struct pano_server *server, double lx, double ly,
		struct wlr_surface **surface, double *sx, double *sy);
void drag_begin(struct pano_server *server, struct pano_window *win);

#endif
