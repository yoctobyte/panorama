/* Panorama: a desktop for 4K screens and multitasking.
 *
 * Setup, outputs, windows and popups. Started from wlroots' tinywl
 * (0.20.2, CC0). Panorama draws the screen itself (render.c): every app
 * draws at full size and is scaled into its tile on the GPU (IDEAS 51). */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <getopt.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/render/pixman.h>
#include <wlr/util/log.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/xwayland.h>
#include <wlr/backend/wayland.h>
#include <wlr/backend/headless.h>
#include <wlr/backend/drm.h>
#include <wlr/backend/multi.h>
#include <wlr/types/wlr_switch.h>
#include "frame.h"
#include "state_mirror.h"
#include "panorama.h"
#include "lock.h"
#include "a11y.h"
#include "update.h"
#include "theme_live.h"
#include "ime.h"
#include "mip.h"
#include "icon.h"
#include "system.h"
#include "tasks.h"
#include "search.h"
#include "config.h"
#include "notify.h"
#include "budget.h"
#include "bars.h"
#include "text.h"

void server_schedule_frame(struct pano_server *server) {
	struct pano_output *output;
	wl_list_for_each(output, &server->outputs, link) {
		wlr_output_schedule_frame(output->wlr_output);
	}
}

/* Apps are not ours to reap: a double fork hands them to init. (SIGCHLD
 * stays default: Xwayland, which wlroots starts, waits for its own children.) */
void spawn(const char *cmd) {
	pid_t pid = fork();
	if (pid == 0) {
		setsid();
		/* apps go before Panorama when memory runs out (91); raising is
		 * allowed without privileges, and every app it starts inherits it */
		int fd = open("/proc/self/oom_score_adj", O_RDWR | O_CLOEXEC);
		if (fd >= 0) {
			char v[16] = "";
			int adj = read(fd, v, sizeof(v) - 1) > 0 ? atoi(v) : 0;
			adj = adj + 200 > 1000 ? 1000 : adj + 200;
			int n = snprintf(v, sizeof(v), "%d", adj);
			if (pwrite(fd, v, (size_t)n, 0) < 0) {}
			close(fd);
		}
		if (fork() == 0) {
			execl("/bin/sh", "/bin/sh", "-c", cmd, (void *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (pid > 0) waitpid(pid, NULL, 0);
}

/* Apps run in their own systemd user scope (panorama.slice), when the
 * user's manager answers: then panorama-prio can give the one in front
 * more CPU. Checked once; without it, apps start as before. */
static int have_scopes = -1;

static bool scopes_work(void) {
	if (have_scopes >= 0) return have_scopes;
	have_scopes = 0;
	const char *env = getenv("PANORAMA_SCOPES");
	if ((env && !strcmp(env, "0")) || safe_mode()) return false;
	pid_t pid = fork();
	if (pid == 0) {
		int null = open("/dev/null", O_WRONLY);
		if (null >= 0) { dup2(null, 1); dup2(null, 2); }
		execlp("systemd-run", "systemd-run", "--user", "--scope", "--quiet", "--collect",
			"--slice=panorama.slice", "true", (char *)NULL);
		_exit(127);
	}
	int st = 0;
	if (pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0) have_scopes = 1;
	wlr_log(WLR_INFO, "apps in systemd scopes: %s", have_scopes ? "yes" : "no (no user manager)");
	return have_scopes;
}

/* Leaving (not for an update): the apps' scopes stop too, so nothing
 * Panorama started outlives it: a startup script still sleeping, a
 * nested Panorama, an app that ignores the lost display. systemd sends
 * TERM, later KILL; --no-block: Panorama does not wait for it.
 * PANORAMA_KEEP_APPS=1 keeps them. */
static void stop_app_scopes(void) {
	if (have_scopes != 1 || getenv("PANORAMA_KEEP_APPS")) return;
	char pat[64];
	snprintf(pat, sizeof(pat), "panorama-app-%d-*.scope", (int)getpid());
	pid_t pid = fork();
	if (pid == 0) {
		int null = open("/dev/null", O_WRONLY);
		if (null >= 0) { dup2(null, 1); dup2(null, 2); }
		execlp("systemctl", "systemctl", "--user", "--no-block", "stop", pat, (char *)NULL);
		_exit(127);
	}
	if (pid > 0) waitpid(pid, NULL, 0);
	wlr_log(WLR_INFO, "apps: their scopes stop (%s)", pat);
}

void spawn_app(const char *cmd) {
	if (!scopes_work()) {
		spawn(cmd);
		return;
	}
	static unsigned n;
	/* sized to the command: a long one (a test script) was cut at 2 KB */
	size_t len = strlen(cmd), k = 0, fn = 4 * len + 256;
	char *q = malloc(4 * len + 1), *full = malloc(fn);
	if (!q || !full) { free(q); free(full); spawn(cmd); return; }
	for (const char *p = cmd; *p; p++) {
		if (*p == '\'') { memcpy(q + k, "'\\''", 4); k += 4; }
		else q[k++] = *p;
	}
	q[k] = 0;
	snprintf(full, fn, "exec systemd-run --user --scope --quiet --collect --slice=panorama.slice "
		"--unit=panorama-app-%d-%llu-%u /bin/sh -c '%s'", (int)getpid(),
		(unsigned long long)now_ms(), ++n, q);   /* the time too: after an update (exec) the pid is the same (100) */
	spawn(full);
	free(q);
	free(full);
}

/* ---- outputs ---- */

static bool output_commit_mode(struct wlr_output *wlr_output, struct wlr_output_mode *mode, int w, int h);

static void output_request_state(struct wl_listener *listener, void *data) {
	/* the nested window was resized, for example */
	struct pano_output *output = wl_container_of(listener, output, request_state);
	const struct wlr_output_event_request_state *event = data;
	struct wlr_output *o = output->wlr_output;
	int ow = o->width, oh = o->height;
	/* bug-nested-output-lost: a mode without a size takes the wl_output
	 * global away (wlroots hides outputs that have no mode), and then no
	 * client can find the screen. Never take such a state from the host. */
	if ((event->state->committed & WLR_OUTPUT_STATE_MODE) &&
			event->state->mode_type == WLR_OUTPUT_STATE_MODE_CUSTOM &&
			(event->state->custom_mode.width <= 0 || event->state->custom_mode.height <= 0)) {
		wlr_log(WLR_ERROR, "output %s: host asks %dx%d: refused, keeping %dx%d", o->name,
			event->state->custom_mode.width, event->state->custom_mode.height, ow, oh);
		return;
	}
	bool ok = wlr_output_commit_state(o, event->state);
	wlr_log(WLR_INFO, "output %s: host asks %dx%d scale %.2f: %s, now %dx%d", o->name,
		event->state->custom_mode.width, event->state->custom_mode.height,
		(event->state->committed & WLR_OUTPUT_STATE_SCALE) ? event->state->scale : 0.0,
		ok ? "done" : "failed", o->width, o->height);
	if (ok && (o->width != ow || o->height != oh)) lock_output_changed(o, false);   /* the locker follows */
	if ((o->width <= 0 || o->height <= 0) && ow > 0 && oh > 0) {
		/* lost its size anyway: back to the last good one */
		wlr_log(WLR_ERROR, "output %s: lost its size, back to %dx%d", o->name, ow, oh);
		output_commit_mode(o, NULL, ow, oh);
	}
	shell_screen_changed(output->server);
}

static void screen_on(struct pano_output *o);   /* the lid (below) */

static void output_destroy(struct wl_listener *listener, void *data) {
	struct pano_output *output = wl_container_of(listener, output, destroy);
	wlr_log(WLR_INFO, "output %s: gone (%dx%d)", output->wlr_output->name,
		output->wlr_output->width, output->wlr_output->height);
	/* nested: the host closed our window, or the host itself is gone.
	 * With no window left Panorama ends; before, it ran on with nothing to
	 * show and no way to reach it (seen: inner Panoramas left by tests) */
	bool nested_last = wlr_output_is_wl(output->wlr_output) && wl_list_length(&output->server->outputs) == 1;
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	struct pano_server *server = output->server;
	lock_output_changed(output->wlr_output, true);
	shell_output_removed(output);
	wl_list_remove(&output->link);
	free(output);
	shell_screen_changed(server);
	if (wl_list_empty(&server->outputs) && !wl_list_empty(&server->parked)) {
		struct pano_output *p = wl_container_of(server->parked.next, p, link);
		wlr_log(WLR_INFO, "lid: the other screen went: %s on again", p->wlr_output->name);
		screen_on(p);
	}
	if (nested_last) {
		wlr_log(WLR_INFO, "nested: the host window is gone: ending");
		wl_display_terminate(server->wl_display);
	}
}

/* Out of GPU memory (seen 2026-11-28: another process held 4.1 of 6 GB)
 * the first commit fails: no buffer for the screen. Then: on the GPU,
 * start again drawing on the CPU (main() does it after the backend
 * started); on the CPU, try smaller modes. A screen that cannot show
 * anything is left off; with none lit Panorama ends at once (status 3),
 * so the console comes back instead of a black screen.
 * Tests, PANORAMA_TEST_NO_VRAM: "screen" fails every commit; "renderer"
 * fails the GPU renderer; "gpu" plays a GPU (drawing on the CPU all the
 * same) whose commits fail, until Panorama started again on the CPU. */
static bool test_no_vram(const char *what) {
	const char *t = getenv("PANORAMA_TEST_NO_VRAM");
	return t && strcmp(t, what) == 0;
}
static bool fake_gpu;

/* A GPU reset (91): the renderer is lost. Make a new one when idle (the
 * signal may come mid-frame), the CPU one if the GPU will not; drop every
 * texture of ours; the apps' textures wlroots drops itself, and the apps
 * draw again on a configure. Nothing works: end, and panorama-session
 * starts us again in safe mode. */
/* A surface's last buffer on the new renderer: the app need not draw
 * again. wlroots has no public call for it (0.20): the texture goes back
 * into its client buffer, and wlroots' own listener on the renderer is
 * hooked to the new one, so a second reset drops it as the first did. */
static void reupload(struct wlr_surface *s, int sx, int sy, void *data) {
	struct wlr_renderer *r = data;
	struct wlr_client_buffer *cb = s->buffer;
	if (!cb || cb->texture || !cb->source) return;
	struct wlr_texture *t = wlr_texture_from_buffer(r, cb->source);
	if (!t) return;
	cb->texture = t;
	wl_list_remove(&cb->WLR_PRIVATE.renderer_destroy.link);
	wl_signal_add(&r->events.destroy, &cb->WLR_PRIVATE.renderer_destroy);
}

/* Buffers an app has already let go (foot's title bar) cannot be uploaded
 * again, and a same-size configure does not make it draw: a moment
 * inactive, then back, does (title bars change with focus). */
static int renderer_nudge_back(void *data) {
	struct pano_server *server = data;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (w->mapped && win_ready(w)) win_set_activated(w, w->sh && w->sh->focus == w);
	}
	server_schedule_frame(server);
	return 0;
}

static void renderer_redo(void *data) {
	struct pano_server *server = data;
	server->renderer_redo = NULL;
	struct wlr_renderer *r = NULL;
	if (!server->cpu_render) r = wlr_renderer_autocreate(server->backend);
	if (!r) r = wlr_pixman_renderer_create();
	struct wlr_allocator *a = r ? wlr_allocator_autocreate(server->backend, r) : NULL;
	if (!a) {
		wlr_log(WLR_ERROR, "GPU reset: no new renderer; ending");
		if (r) wlr_renderer_destroy(r);
		wl_display_terminate(server->wl_display);
		return;
	}
	struct wlr_renderer *old_r = server->renderer;
	struct wlr_allocator *old_a = server->allocator;
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) { mip_free(w); win_icon_drop_texture(w); }
	text_set_renderer(r);
	icon_set_renderer(r);
	server->renderer = r;
	server->allocator = a;
	bool was_cpu = server->cpu_render;
	server->cpu_render = wlr_renderer_is_pixman(r);
	wl_list_remove(&server->renderer_lost.link);
	wl_signal_add(&r->events.lost, &server->renderer_lost);
	wlr_compositor_set_renderer(server->compositor, r);
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) wlr_output_init_render(o->wlr_output, a, r);
	wlr_allocator_destroy(old_a);
	wlr_renderer_destroy(old_r);
	/* the apps' last frames on the new renderer; and a configure each, so
	 * one whose buffer is gone draws again */
	wl_list_for_each(w, &server->windows, link) {
		if (w->mapped) win_for_each_surface(w, reupload, r);
		w->cfg_w = w->cfg_h = 0;
		if (w->mapped && win_ready(w)) win_set_activated(w, !(w->sh && w->sh->focus == w));
	}
	static struct wl_event_source *nudge;
	if (!nudge) nudge = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), renderer_nudge_back, server);
	wl_event_source_timer_update(nudge, 150);
	shell_arrange(server);
	wlr_log(WLR_ERROR, "GPU reset: new renderer (%s)", server->cpu_render ? "CPU" : "GPU");
	notice(server, "%s", server->cpu_render && !was_cpu ? "The GPU was reset: drawing on the CPU now"
		: "The graphics were reset and recovered");
}

static void renderer_lost(struct wl_listener *l, void *data) {
	struct pano_server *server = wl_container_of(l, server, renderer_lost);
	wlr_log(WLR_ERROR, "GPU reset: the renderer is lost");
	if (!server->renderer_redo) server->renderer_redo =
		wl_event_loop_add_idle(wl_display_get_event_loop(server->wl_display), renderer_redo, server);
}

/* tests: lose the renderer every PANORAMA_TEST_GPU_RESET seconds, or,
 * with PANORAMA_TEST_GPU_RESET=signal, once on each SIGRTMIN+3 */
static int on_test_reset_signal(int sig, void *data) {
	(void)sig;
	struct pano_server *server = data;
	wlr_log(WLR_INFO, "test: GPU reset");
	wl_signal_emit_mutable(&server->renderer->events.lost, NULL);
	return 0;
}

/* tests: lose the renderer every PANORAMA_TEST_GPU_RESET seconds */
static struct wl_event_source *reset_timer;
static int test_reset(void *data) {
	struct pano_server *server = data;
	wl_signal_emit_mutable(&server->renderer->events.lost, NULL);
	wl_event_source_timer_update(reset_timer, (int)(atof(getenv("PANORAMA_TEST_GPU_RESET")) * 1000));
	return 0;
}

bool safe_mode(void) {
	const char *s = getenv("PANORAMA_SAFE");
	return s && *s && strcmp(s, "0") != 0;
}

static bool output_commit_mode(struct wlr_output *wlr_output, struct wlr_output_mode *mode, int w, int h) {
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	if (mode) wlr_output_state_set_mode(&state, mode);
	else wlr_output_state_set_custom_mode(&state, w, h, 0);
	bool ok = !test_no_vram("screen") && !fake_gpu && wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	return ok;
}

static bool output_light(struct pano_server *server, struct wlr_output *wlr_output) {
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode == NULL) {
		/* nested: a window of our own choosing (PANORAMA_SIZE=WxH) */
		int w = 1920, h = 1080;
		const char *size = getenv("PANORAMA_SIZE");
		if (size) {
			sscanf(size, "%dx%d", &w, &h);
		}
		return output_commit_mode(wlr_output, NULL, w, h);
	}
	if (output_commit_mode(wlr_output, mode, 0, 0)) return true;
	wlr_log(WLR_ERROR, "output %s: no buffer for %dx%d (GPU memory full?)",
		wlr_output->name, mode->width, mode->height);
	if (!server->cpu_render || fake_gpu) return false;   /* main() starts again on the CPU */
	/* on the CPU: smaller modes need less, largest first */
	for (;;) {
		struct wlr_output_mode *best = NULL, *m;
		long tried = (long)mode->width * mode->height;
		wl_list_for_each(m, &wlr_output->modes, link) {
			long a = (long)m->width * m->height;
			if (a < tried && (!best || a > (long)best->width * best->height)) best = m;
		}
		if (!best) return false;
		mode = best;
		if (output_commit_mode(wlr_output, mode, 0, 0)) {
			wlr_log(WLR_INFO, "output %s: fell back to %dx%d", wlr_output->name, mode->width, mode->height);
			return true;
		}
	}
}

static void server_new_output(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, new_output);
	struct wlr_output *wlr_output = data;
	if (!wlr_output_init_render(wlr_output, server->allocator, server->renderer) ||
			!output_light(server, wlr_output)) {
		wlr_log(WLR_ERROR, "output %s: left off", wlr_output->name);
		server->outputs_failed++;
		return;
	}

	{   /* a test's screen plugged again: its old name (as a real screen keeps its connector name) */
		const char *again = getenv("PANORAMA_TEST_HOTPLUG_NAME");
		if (again && *again) { wlr_output_set_name(wlr_output, again); unsetenv("PANORAMA_TEST_HOTPLUG_NAME"); }
	}
	struct pano_output *output = calloc(1, sizeof(*output));
	output->wlr_output = wlr_output;
	output->server = server;
	output->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &output->frame);
	output->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &output->request_state);
	output->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &output->destroy);
	wl_list_insert(server->outputs.prev, &output->link);

	wlr_output_layout_add_auto(server->output_layout, wlr_output);
	wlr_log(WLR_INFO, "output %s: %dx%d", wlr_output->name, wlr_output->width, wlr_output->height);
	shell_output_added(output);
}

/* ---- every surface: a commit means something new to draw ---- */

struct pano_surface {
	struct pano_server *server;
	struct wl_listener commit, destroy;
};

static void surface_commit(struct wl_listener *listener, void *data) {
	struct pano_surface *s = wl_container_of(listener, s, commit);
	server_schedule_frame(s->server);
}

static void surface_destroy(struct wl_listener *listener, void *data) {
	struct pano_surface *s = wl_container_of(listener, s, destroy);
	wl_list_remove(&s->commit.link);
	wl_list_remove(&s->destroy.link);
	free(s);
	/* the area it covered needs drawing again */
}

static void server_new_surface(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, new_surface);
	struct wlr_surface *surface = data;
	struct pano_surface *s = calloc(1, sizeof(*s));
	s->server = server;
	s->commit.notify = surface_commit;
	wl_signal_add(&surface->events.commit, &s->commit);
	s->destroy.notify = surface_destroy;
	wl_signal_add(&surface->events.destroy, &s->destroy);
	/* the scale it should draw at, said at once: wlroots keeps it until the
	 * client asks; a client never told a scale (mpv) computes a 0x0
	 * viewport and dies. The window's own screen follows in shell_arrange. */
	surface_scale(server, surface, shell_client_scale(server->shell));
}

/* Apps draw sharp (feature-fractional-scale): an app is told the canvas
 * (1920x1080 at most, 90) as its size, and the screen's pixels per canvas
 * pixel as its scale: wp_fractional_scale_v1 exactly, wl_surface's
 * preferred buffer scale rounded up. On a 4K screen an app draws 3840x2160
 * for its 1920x1080 and nothing is upscaled. Xwayland's surfaces keep 1.
 * PANORAMA_APP_SCALE=canvas: scale 1 everywhere (as before).
 * PANORAMA_CLIENT_SCALE=n (tests only) plays a host of that scale. */
double shell_client_scale(struct pano_shell *sh) {
	static int test = -1, off = -1;
	if (test < 0) {
		const char *cs = getenv("PANORAMA_CLIENT_SCALE");
		test = cs && atoi(cs) > 1 && atoi(cs) <= 4 ? atoi(cs) : 0;
		unsetenv("PANORAMA_CLIENT_SCALE");   /* not for the apps */
		const char *a = getenv("PANORAMA_APP_SCALE");
		off = a && !strcmp(a, "canvas");
	}
	if (test) return test;
	if (off || !sh) return 1;
	struct wlr_box sb;
	if (!shell_box(sh, &sb)) return 1;
	int cw, ch;
	shell_canvas(sh, &cw, &ch);
	double r = ch > 0 ? (double)sb.height / ch : 1;
	r = round(r * 120) / 120;   /* the protocol's steps */
	return r < 1.0 + 1e-6 ? 1 : r > 4 ? 4 : r;
}

void surface_scale(struct pano_server *server, struct wlr_surface *surface, double scale) {
	if (server->xwayland && server->xwayland->server && surface->resource &&
			wl_resource_get_client(surface->resource) == server->xwayland->server->client) scale = 1;
	wlr_fractional_scale_v1_notify_scale(surface, scale);
	wlr_surface_set_preferred_buffer_scale(surface, (int32_t)ceil(scale - 1e-6));
}

static void scale_one(struct wlr_surface *surface, int sx, int sy, void *data) {
	struct pano_window *w = data;
	surface_scale(w->server, surface, w->told_scale);
}

/* a window (and its subsurfaces) at its screen's scale, when that changed */
void window_scale(struct pano_window *w) {
	struct wlr_surface *s = win_surface(w);
	if (!s || !w->sh) return;
	double sc = w->nnt ? 1 : shell_client_scale(w->sh);   /* NNT: 1:1 */
	if (sc == w->told_scale) return;
	w->told_scale = sc;
	wlr_surface_for_each_surface(s, scale_one, w);
}

/* ---- windows (xdg toplevels) ---- */

void window_mapped(struct pano_window *win) {
	win->mapped_ms = win->used_ms = now_ms();
	launch_arrived(win->server);
	struct pano_window *owner = win->nnt ? NULL : win_parent(win);   /* NNT: owned windows are windows */
	if (owner) {
		/* a dialog: merged into its main window, no tile of its own */
		wlr_log(WLR_INFO, "dialog \"%s\" merged into \"%s\"", win_title(win) ? win_title(win) : "?",
			win_title(owner) ? win_title(owner) : "?");
		win->dialog = true;
		win->owner = owner;
		win->sh = owner->sh;
		wl_list_insert(owner->dialogs.prev, &win->dialog_link);
		if (owner->xsurface) xwayland_recentre_dialogs(owner);
		if (owner->k == 0) owner->k = 1;   /* a hidden main window comes back */
		shell_focus(owner);                /* the keyboard goes to the dialog */
		shell_arrange(win->server);
		return;
	}
	win->mapped = true;
	shell_window_mapped(win);
}

void window_unmapped(struct pano_window *win) {
	if (win->dialog) {
		struct pano_window *o = win->owner;
		wl_list_remove(&win->dialog_link);
		win->dialog = false;
		win->owner = NULL;
		if (o->sh->focus == o) shell_focus(o);   /* the keyboard back to it */
		server_schedule_frame(win->server);
		return;
	}
	win->mapped = false;
	if (win->server->cursor_mode != CURSOR_PASSTHROUGH && win->server->drag.win == win) {
		win->server->cursor_mode = CURSOR_PASSTHROUGH;
		win->server->drag.win = NULL;
		win->server->drag.has_ghost = false;
	}
	shell_window_unmapped(win);
	/* its dialogs, left behind, become windows of their own */
	struct pano_window *d, *tmp;
	wl_list_for_each_safe(d, tmp, &win->dialogs, dialog_link) {
		wl_list_remove(&d->dialog_link);
		d->dialog = false;
		d->owner = NULL;
		d->mapped = true;
		shell_window_mapped(d);
	}
}

void window_free(struct pano_window *win) {
	if (win->dialog) wl_list_remove(&win->dialog_link);
	mip_free(win);
	win_icon_free(win);
	frame_forget(win);
	mirror_window_gone(win);
	tasks_window_gone(win);
	wl_list_remove(&win->link);
	free(win);
}

static void window_map(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, map);
	window_mapped(win);
}

static void window_unmap(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, unmap);
	window_unmapped(win);
}

static void window_commit(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, commit);
	win->mip_dirty = true;
	if (win->xdg_toplevel->base->initial_commit && win->xdg_toplevel->parent) {
		/* a dialog keeps its own size; it is drawn on its main window */
		wlr_xdg_toplevel_set_size(win->xdg_toplevel, 0, 0);
		decoration_apply(win);
	} else if (win->xdg_toplevel->base->initial_commit) {
		/* The canvas, always (51, 90): the app draws at most 1080p in the
		 * screen's shape, Panorama scales it into its tile. Tiled on all
		 * edges: no shadows. */
		win->sh = win->server->shell;   /* it opens on the current screen */
		shell_canvas(win->sh, &win->cfg_w, &win->cfg_h);
		wlr_xdg_toplevel_set_size(win->xdg_toplevel, win->cfg_w, win->cfg_h);
		wlr_xdg_toplevel_set_tiled(win->xdg_toplevel,
			WLR_EDGE_TOP | WLR_EDGE_BOTTOM | WLR_EDGE_LEFT | WLR_EDGE_RIGHT);
		decoration_apply(win);
	}
}

static void window_destroy(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, destroy);
	wl_list_remove(&win->map.link);
	wl_list_remove(&win->unmap.link);
	wl_list_remove(&win->commit.link);
	wl_list_remove(&win->destroy.link);
	wl_list_remove(&win->request_move.link);
	wl_list_remove(&win->request_resize.link);
	wl_list_remove(&win->request_maximize.link);
	wl_list_remove(&win->request_fullscreen.link);
	wl_list_remove(&win->request_minimize.link);
	window_free(win);
}

static void window_request_move(struct wl_listener *listener, void *data) {
	/* the app's own title bar was dragged: a Panorama drag (25) */
	struct pano_window *win = wl_container_of(listener, win, request_move);
	drag_begin(win->server, win);
}

static void window_request_resize(struct wl_listener *listener, void *data) {
	/* the app's edge dragged (102): in the free layout the window scales
	 * (the app keeps its canvas), in the grid a drag out or in is a step
	 * (16); the protocol wants a configure reply either way */
	struct pano_window *win = wl_container_of(listener, win, request_resize);
	struct wlr_xdg_toplevel_resize_event *ev = data;
	if (win->mapped) scale_begin(win->server, win, ev->edges);
	if (win->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(win->xdg_toplevel->base);
	}
}

static void window_request_maximize(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, request_maximize);
	if (win->mapped) {
		shell_maximize(win);
	}
	if (win->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(win->xdg_toplevel->base);
	}
}

static void window_request_fullscreen(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, request_fullscreen);
	if (win->mapped) {
		bool want = win->xdg_toplevel->requested.fullscreen;
		if (want != (win->sh && win->sh->fullscreen == win)) {
			shell_toggle_fullscreen(win);
		}
	}
	if (win->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(win->xdg_toplevel->base);
	}
}

static void window_request_minimize(struct wl_listener *listener, void *data) {
	struct pano_window *win = wl_container_of(listener, win, request_minimize);
	if (win->mapped) {
		shell_minimize(win);
	}
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data) {
	struct pano_server *server = wl_container_of(listener, server, new_xdg_toplevel);
	struct wlr_xdg_toplevel *xdg_toplevel = data;

	struct pano_window *win = calloc(1, sizeof(*win));
	win->server = server;
	win->xdg_toplevel = xdg_toplevel;
	xdg_toplevel->base->data = win;
	wl_list_init(&win->dialogs);
	wl_list_insert(server->windows.prev, &win->link);
	tasks_window_new(win);

	win->map.notify = window_map;
	wl_signal_add(&xdg_toplevel->base->surface->events.map, &win->map);
	win->unmap.notify = window_unmap;
	wl_signal_add(&xdg_toplevel->base->surface->events.unmap, &win->unmap);
	win->commit.notify = window_commit;
	wl_signal_add(&xdg_toplevel->base->surface->events.commit, &win->commit);
	win->destroy.notify = window_destroy;
	wl_signal_add(&xdg_toplevel->events.destroy, &win->destroy);
	win->request_move.notify = window_request_move;
	wl_signal_add(&xdg_toplevel->events.request_move, &win->request_move);
	win->request_resize.notify = window_request_resize;
	wl_signal_add(&xdg_toplevel->events.request_resize, &win->request_resize);
	win->request_maximize.notify = window_request_maximize;
	wl_signal_add(&xdg_toplevel->events.request_maximize, &win->request_maximize);
	win->request_fullscreen.notify = window_request_fullscreen;
	wl_signal_add(&xdg_toplevel->events.request_fullscreen, &win->request_fullscreen);
	win->request_minimize.notify = window_request_minimize;
	wl_signal_add(&xdg_toplevel->events.request_minimize, &win->request_minimize);
}

/* ---- popups: drawn and hit-tested with their window ---- */

static void popup_commit(struct wl_listener *listener, void *data) {
	struct pano_popup *popup = wl_container_of(listener, popup, commit);
	struct wlr_xdg_popup *xp = popup->xdg_popup;
	if (!xp->base->initial_commit) {
		return;
	}
	/* keep it inside its window: the app's whole world is its full-size window */
	struct wlr_surface *root = xp->parent;
	struct wlr_xdg_popup *p;
	while (root && (p = wlr_xdg_popup_try_from_wlr_surface(root)) != NULL) {
		root = p->parent;
	}
	struct wlr_xdg_toplevel *top = root ? wlr_xdg_toplevel_try_from_wlr_surface(root) : NULL;
	if (top) {
		wlr_xdg_popup_unconstrain_from_box(xp, &top->base->geometry);
	}
	wlr_xdg_surface_schedule_configure(xp->base);
}

static void popup_destroy(struct wl_listener *listener, void *data) {
	struct pano_popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

static void server_new_xdg_popup(struct wl_listener *listener, void *data) {
	struct wlr_xdg_popup *xdg_popup = data;
	struct pano_popup *popup = calloc(1, sizeof(*popup));
	popup->xdg_popup = xdg_popup;
	popup->commit.notify = popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
}

/* For panorama-session: a file touched every second while the event loop
 * runs. No touch for a while means hung: the supervisor kills us and the
 * console comes back. */
static void heartbeat(void) {
	static const char *path;
	static bool checked;
	if (!checked) { path = getenv("PANORAMA_HEARTBEAT"); checked = true; }
	if (!path) return;
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (fd >= 0) close(fd);
}

static int tick(void *data) {
	struct pano_server *server = data;
	heartbeat();
	bars_tick(server);
	if (server->shell->tiles[TILE_MONITOR].shown) server_schedule_frame(server);
	notify_tick(server);
	budget_tick(server);
	launch_tick(server);
	prio_tick(server);
	state_changed(server);   /* render modes and sleep change without an arrange */
	tasks_tick(server);
	/* snapshot tiles show their age */
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) {
		if (w->mapped && w->visible && w->frozen) {
			server_schedule_frame(server);
			break;
		}
	}
	wl_event_source_timer_update(server->tick, 1000);
	return 0;
}

/* ---- lid, hotplug, suspend (feature-hotplug-lid, IDEAS 112) ---- */

/* a laptop's own screen (PANORAMA_INTERNAL_OUTPUT names one: tests) */
static bool internal_screen(const char *name) {
	const char *t = getenv("PANORAMA_INTERNAL_OUTPUT");
	if (t && *t) return !strcmp(name, t);
	return !strncmp(name, "eDP", 3) || !strncmp(name, "LVDS", 4) || !strncmp(name, "DSI", 3);
}

/* off: its windows go to the other screens (and come back with it) */
static void screen_off(struct pano_output *o) {
	struct pano_server *server = o->server;
	struct wlr_output *wo = o->wlr_output;
	wlr_log(WLR_INFO, "lid: %s off", wo->name);
	shell_output_removed(o);
	wl_list_remove(&o->link);
	wl_list_insert(&server->parked, &o->link);
	wlr_output_layout_remove(server->output_layout, wo);
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	wlr_output_state_set_enabled(&st, false);
	wlr_output_commit_state(wo, &st);
	wlr_output_state_finish(&st);
	shell_screen_changed(server);
}

static void screen_on(struct pano_output *o) {
	struct pano_server *server = o->server;
	struct wlr_output *wo = o->wlr_output;
	if (!output_light(server, wo)) { wlr_log(WLR_ERROR, "lid: %s does not light again", wo->name); return; }
	wlr_log(WLR_INFO, "lid: %s on", wo->name);
	wl_list_remove(&o->link);
	wl_list_insert(server->outputs.prev, &o->link);
	wlr_output_layout_add_auto(server->output_layout, wo);
	shell_output_added(o);
	shell_screen_changed(server);
	server_schedule_frame(server);
}

/* closed with another screen: the laptop's own goes off; without one
 * logind suspends (Panorama holds no lid inhibitor), nothing to do here.
 * Open: back on. */
static void lid_changed(struct pano_server *server, bool closed) {
	server->lid_closed = closed;
	wlr_log(WLR_INFO, "lid: %s", closed ? "closed" : "open");
	struct pano_output *o, *tmp;
	if (closed) {
		bool other = false;
		wl_list_for_each(o, &server->outputs, link) other |= !internal_screen(o->wlr_output->name);
		if (!other) return;
		wl_list_for_each_safe(o, tmp, &server->outputs, link) if (internal_screen(o->wlr_output->name)) screen_off(o);
	} else {
		wl_list_for_each_safe(o, tmp, &server->parked, link) screen_on(o);
	}
}

static void switch_toggle(struct wl_listener *l, void *data) {
	struct pano_switch { struct pano_server *server; struct wl_listener toggle, destroy; } *s = wl_container_of(l, s, toggle);
	struct wlr_switch_toggle_event *e = data;
	if (e->switch_type == WLR_SWITCH_TYPE_LID) lid_changed(s->server, e->switch_state == WLR_SWITCH_STATE_ON);
}

static void switch_destroy(struct wl_listener *l, void *data) {
	struct pano_switch { struct pano_server *server; struct wl_listener toggle, destroy; } *s = wl_container_of(l, s, destroy);
	wl_list_remove(&s->toggle.link);
	wl_list_remove(&s->destroy.link);
	free(s);
}

void server_new_switch(struct pano_server *server, struct wlr_input_device *device) {
	struct pano_switch { struct pano_server *server; struct wl_listener toggle, destroy; } *s = calloc(1, sizeof(*s));
	if (!s) return;
	s->server = server;
	s->toggle.notify = switch_toggle;
	wl_signal_add(&wlr_switch_from_input_device(device)->events.toggle, &s->toggle);
	s->destroy.notify = switch_destroy;
	wl_signal_add(&device->events.destroy, &s->destroy);
	wlr_log(WLR_INFO, "switch: %s", device->name ? device->name : "?");
}

/* logind's PrepareForSleep (panorama-bus): going, the lock first
 * (lock_on_suspend); back, every screen drawn again in full */
void server_sleep(struct pano_server *server, bool going) {
	wlr_log(WLR_INFO, "suspend: %s", going ? "going to sleep" : "back");
	if (going) {
		bool nested = false;
		struct pano_output *o;
		wl_list_for_each(o, &server->outputs, link) nested |= wlr_output_is_wl(o->wlr_output);
		if (!nested && config_yes(SET_LOCK_SUSPEND) && lock_available() && !lock_active()) lock_start(server, NULL);
		return;
	}
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) wlr_output_schedule_frame(o->wlr_output);
	shell_screen_changed(server);
	shell_arrange(server);
	server_schedule_frame(server);
}

static void find_drm(struct wlr_backend *b, void *data) {
	if (wlr_backend_is_drm(b)) *(bool *)data = true;
}

/* tests: SIGRTMIN+2 the lid (PANORAMA_TEST_LID), SIGRTMIN+1 the current
 * screen unplugged, then plugged again (PANORAMA_TEST_HOTPLUG, headless). (SIGUSR2
 * is MOD+U's update.) */
static void find_headless(struct wlr_backend *b, void *data) {
	if (wlr_backend_is_headless(b)) *(struct wlr_backend **)data = b;
}

static int on_test_signal(int sig, void *data) {
	struct pano_server *server = data;
	if (sig == SIGRTMIN + 2) { lid_changed(server, !server->lid_closed); return 0; }
	static char gone[32];
	if (wl_list_length(&server->outputs) > 1 && server->shell->output) {
		struct pano_output *last = server->shell->output;   /* the current screen */
		snprintf(gone, sizeof(gone), "%s", last->wlr_output->name);
		wlr_log(WLR_INFO, "test: unplug %s", gone);
		wlr_output_destroy(last->wlr_output);
	} else {
		struct wlr_backend *hb = NULL;
		if (wlr_backend_is_multi(server->backend)) wlr_multi_for_each_backend(server->backend, find_headless, &hb);
		else if (wlr_backend_is_headless(server->backend)) hb = server->backend;
		if (!hb) return 0;
		wlr_log(WLR_INFO, "test: plug %s again", gone);
		setenv("PANORAMA_TEST_HOTPLUG_NAME", gone, 1);
		struct wlr_output *wo = wlr_headless_add_output(hb, 1280, 720);
		(void)wo;
	}
	return 0;
}

/* The backend went away under us (nested: the host compositor ended or
 * dropped us). wlroots asserts on listeners still attached, so let go of
 * them and end like on SIGTERM. Also runs at the normal end. */
static struct wl_listener backend_gone;
static struct pano_server *gone_server;
static void on_backend_gone(struct wl_listener *l, void *data) {
	struct pano_server *server = gone_server;
	wl_list_remove(&backend_gone.link);
	if (!server->backend) return;
	wlr_log(WLR_INFO, "backend gone: ending");
	wl_list_remove(&server->new_output.link);
	wl_list_remove(&server->new_input.link);
	server->backend = NULL;
	wl_display_terminate(server->wl_display);
}

static int on_signal(int sig, void *data) {
	struct pano_server *server = data;
	wlr_log(WLR_INFO, "signal %d: ending", sig);
	wl_display_terminate(server->wl_display);
	return 0;
}

static int slow_wake(void *data) {
	server_schedule_frame(data);
	return 0;
}

/* Runtime files of Panoramas and clocks no longer running (killed, so
 * they could not tidy up): panorama-PID.state, panorama-clock-PID,
 * panorama-term-PID-N. Swept at start, so long use does not pile them up. */
static void sweep_runtime(void) {
	const char *rt = getenv("XDG_RUNTIME_DIR");
	if (!rt || !*rt) return;
	DIR *d = opendir(rt);
	if (!d) return;
	struct dirent *e;
	int n = 0;
	while ((e = readdir(d))) {
		const char *p = e->d_name;
		if (strncmp(p, "panorama-", 9)) continue;
		p += 9;
		int kind = 0;   /* 0 PID.state, 1 clock-PID, 2 term-PID-N */
		if (!strncmp(p, "clock-", 6)) { p += 6; kind = 1; }
		else if (!strncmp(p, "term-", 5)) { p += 5; kind = 2; }
		char *end;
		long pid = strtol(p, &end, 10);
		if (pid <= 1 || end == p) continue;
		if (!(kind == 0 ? !strcmp(end, ".state") : kind == 1 ? !*end : *end == '-')) continue;
		if (kill((pid_t)pid, 0) == 0 || errno != ESRCH) continue;   /* alive (or not ours to judge) */
		char path[PATH_MAX];
		snprintf(path, sizeof(path), "%s/%s", rt, e->d_name);
		if (unlink(path) == 0) n++;
	}
	closedir(d);
	if (n) wlr_log(WLR_INFO, "runtime: %d stale file(s) of ended Panoramas removed", n);
}

int main(int argc, char *argv[]) {
	wlr_log_init(getenv("PANORAMA_DEBUG") ? WLR_DEBUG : WLR_INFO, NULL);
	sweep_runtime();
	a11y_init();
	char *startup_cmd = NULL;
	int c;
	while ((c = getopt(argc, argv, "s:h")) != -1) {
		switch (c) {
		case 's':
			startup_cmd = optarg;
			break;
		default:
			printf("Usage: %s [-s startup command]\n", argv[0]);
			return 0;
		}
	}

	static struct pano_server server = {0};
	char pidstr[16];
	snprintf(pidstr, sizeof(pidstr), "%d", (int)getpid());
	setenv("PANORAMA_PID", pidstr, true);   /* for scripts: apps are not our children */
	state_env();   /* PANORAMA_STATE: the grid state socket (89) */
	/* Super belongs to the desktop (63). Nested inside another desktop
	 * that keeps Super for itself, Alt stands in. PANORAMA_MOD=super|alt. */
	bool nested = getenv("WAYLAND_DISPLAY") || getenv("DISPLAY");
	const char *mod = getenv("PANORAMA_MOD");
	server.mod = (mod ? strcmp(mod, "alt") == 0 : nested) ? WLR_MODIFIER_ALT : WLR_MODIFIER_LOGO;
	setenv("PANORAMA_MODKEY", server.mod == WLR_MODIFIER_ALT ? "Alt" : "Super", true);   /* for the help app */
	server.term = getenv("PANORAMA_TERM") ? getenv("PANORAMA_TERM") : "foot";

	/* Safe mode (91): the smallest Panorama that still gives windows, a
	 * terminal and the way out; panorama-session asks for it after a crash */
	server.safe = safe_mode();
	if (server.safe) {
		wlr_log(WLR_ERROR, "SAFE MODE: CPU drawing, plain grid, no helpers, no Xwayland, settings file ignored");
		setenv("WLR_RENDERER", "pixman", true);
		unsetenv("DISPLAY");   /* no Xwayland: X11 apps must not reach a host X server either */
	}
	server.wl_display = wl_display_create();
	server.backend = wlr_backend_autocreate(wl_display_get_event_loop(server.wl_display), &server.session);
	if (!server.backend) {
		wlr_log(WLR_ERROR, "failed to create wlr_backend");
		return 1;
	}
	{   /* suspend handling (panorama-bus: logind) only for the real screen:
		 * not nested, not headless (tests) */
		bool drm = false;
		if (wlr_backend_is_multi(server.backend)) wlr_multi_for_each_backend(server.backend, find_drm, &drm);
		else drm = wlr_backend_is_drm(server.backend);
		if (!drm) setenv("PANORAMA_NO_LOGIND", "1", 1);
	}
	fake_gpu = test_no_vram("gpu") && !getenv("PANORAMA_GPU_FULL");
	server.renderer = test_no_vram("renderer") ? NULL :
		fake_gpu ? wlr_pixman_renderer_create() : wlr_renderer_autocreate(server.backend);
	if (!server.renderer && !getenv("WLR_RENDERER")) {
		/* wlroots tries the CPU only when there is no GPU at all; a GPU
		 * that cannot make a renderer (out of memory) gets the CPU here */
		wlr_log(WLR_ERROR, "no GPU renderer (no usable GL driver, or GPU memory full): drawing on the CPU");
		server.renderer = wlr_pixman_renderer_create();
		server.gpu_full = true;
	}
	if (!server.renderer) {
		wlr_log(WLR_ERROR, "failed to create wlr_renderer");
		return 1;
	}
	/* no GPU (or WLR_RENDERER=pixman): wlroots draws on the CPU; we keep
	 * small tiles cheap (snapshots, no halvings) */
	server.cpu_render = wlr_renderer_is_pixman(server.renderer);
	server.gpu_full |= getenv("PANORAMA_GPU_FULL") != NULL;
	unsetenv("PANORAMA_GPU_FULL");   /* not for the apps */
	if (server.cpu_render) wlr_log(WLR_INFO, "no GPU renderer: drawing on the CPU (pixman); small tiles are snapshots");
	wlr_renderer_init_wl_display(server.renderer, server.wl_display);
	server.renderer_lost.notify = renderer_lost;
	wl_signal_add(&server.renderer->events.lost, &server.renderer_lost);
	if (getenv("PANORAMA_TEST_GPU_RESET") && !strcmp(getenv("PANORAMA_TEST_GPU_RESET"), "signal")) {
		/* SIGRTMIN+3 loses the renderer once (the console test) */
		wl_event_loop_add_signal(wl_display_get_event_loop(server.wl_display), SIGRTMIN + 3, on_test_reset_signal, &server);
	} else if (getenv("PANORAMA_TEST_GPU_RESET")) {
		reset_timer = wl_event_loop_add_timer(wl_display_get_event_loop(server.wl_display), test_reset, &server);
		wl_event_source_timer_update(reset_timer, (int)(atof(getenv("PANORAMA_TEST_GPU_RESET")) * 1000));
	}
	text_init(server.renderer);
	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	if (!server.allocator) {
		wlr_log(WLR_ERROR, "failed to create wlr_allocator");
		return 1;
	}

	server.compositor = wlr_compositor_create(server.wl_display, 6, server.renderer);
	server.new_surface.notify = server_new_surface;
	wl_signal_add(&server.compositor->events.new_surface, &server.new_surface);
	wlr_subcompositor_create(server.wl_display);
	wlr_data_device_manager_create(server.wl_display);
	wlr_primary_selection_v1_device_manager_create(server.wl_display);
	wlr_viewporter_create(server.wl_display);
	wlr_single_pixel_buffer_manager_v1_create(server.wl_display);

	server.output_layout = wlr_output_layout_create(server.wl_display);
	wlr_xdg_output_manager_v1_create(server.wl_display, server.output_layout);
	wlr_screencopy_manager_v1_create(server.wl_display);   /* screenshots (grim) */
	wl_list_init(&server.outputs);
	wl_list_init(&server.parked);
	server.new_output.notify = server_new_output;
	wl_signal_add(&server.backend->events.new_output, &server.new_output);
	gone_server = &server;
	backend_gone.notify = on_backend_gone;
	wl_signal_add(&server.backend->events.destroy, &backend_gone);

	wl_list_init(&server.windows);
	server.xdg_shell = wlr_xdg_shell_create(server.wl_display, 6);
	server.new_xdg_toplevel.notify = server_new_xdg_toplevel;
	wl_signal_add(&server.xdg_shell->events.new_toplevel, &server.new_xdg_toplevel);
	server.new_xdg_popup.notify = server_new_xdg_popup;
	wl_signal_add(&server.xdg_shell->events.new_popup, &server.new_xdg_popup);

	shell_init(&server);
	input_init(&server);
	protocols_init(&server);
	ime_init(&server);
	lock_init(&server);   /* ext-session-lock-v1 (feature-users) */
	mirror_init(&server);
	tasks_init(&server);
	system_init(&server);   /* after the outputs list: its callbacks draw */
	icon_init(&server);
	search_init(&server);
	config_init(&server);
	theme_start(&server);   /* after the settings: they name it (105) */
	notify_init(&server);
	if (!server.safe) xwayland_init(&server);
	else wl_list_init(&server.xpopups);
	prio_init(&server);   /* sets DISPLAY: X11 apps come to us, not the host */   /* after shell_init: it sets the render default and start tiles */
	state_init(&server);
	server.tick = wl_event_loop_add_timer(wl_display_get_event_loop(server.wl_display), tick, &server);
	wl_event_source_timer_update(server.tick, 1000);
	/* SIGTERM (panorama-session's time limit), SIGINT: end cleanly */
	wl_event_loop_add_signal(wl_display_get_event_loop(server.wl_display), SIGTERM, on_signal, &server);
	wl_event_loop_add_signal(wl_display_get_event_loop(server.wl_display), SIGINT, on_signal, &server);
	if (getenv("PANORAMA_TEST_LID")) wl_event_loop_add_signal(wl_display_get_event_loop(server.wl_display), SIGRTMIN + 2, on_test_signal, &server);
	if (getenv("PANORAMA_TEST_HOTPLUG")) wl_event_loop_add_signal(wl_display_get_event_loop(server.wl_display), SIGRTMIN + 1, on_test_signal, &server);
	server.slow_timer = wl_event_loop_add_timer(wl_display_get_event_loop(server.wl_display), slow_wake, &server);

	const char *socket = wl_display_add_socket_auto(server.wl_display);
	if (!socket) {
		/* an error, not an abort: wlroots asserts on listeners still attached */
		wlr_log(WLR_ERROR, "no Wayland socket in %s (path too long? no permission?)", getenv("XDG_RUNTIME_DIR"));
		wl_list_remove(&server.new_output.link);
		wl_list_remove(&server.new_input.link);
		wlr_backend_destroy(server.backend);
		return 1;
	}
	if (!wlr_backend_start(server.backend)) {
		wl_list_remove(&server.new_output.link);
		wl_list_remove(&server.new_input.link);
		wlr_backend_destroy(server.backend);
		wl_display_destroy(server.wl_display);
		return 1;
	}
	if (server.outputs_failed && wl_list_empty(&server.outputs)) {
		/* nothing lit (screens found at start have been seen by now) */
		wl_list_remove(&server.new_output.link);
		wl_list_remove(&server.new_input.link);
		wl_display_destroy_clients(server.wl_display);
		wlr_backend_destroy(server.backend);
		if ((!server.cpu_render && !getenv("WLR_RENDERER")) || fake_gpu) {
			wlr_log(WLR_ERROR, "no screen could be lit on the GPU: starting again on the CPU");
			setenv("WLR_RENDERER", "pixman", true);
			setenv("PANORAMA_GPU_FULL", "1", true);
			execv("/proc/self/exe", argv);
			wlr_log(WLR_ERROR, "could not start again: %m");
		}
		wlr_log(WLR_ERROR, "no screen could be lit (GPU memory full?): Panorama ends");
		return 3;
	}
	setenv("WAYLAND_DISPLAY", socket, true);
	update_init(&server, argv);
	if (update_restoring()) {
		update_restore(&server);   /* an update: the apps from before, not the startup ones */
	} else {
	own_apps_start(&server);
	if (startup_cmd) {
		char tc[256];
		spawn_app(terminal_cmd(startup_cmd, tc, sizeof(tc)));   /* "foot": with the larger font */
	}
	}
	if (getenv("PANORAMA_TEST_BARS")) {
		bars_show_all(&server, true);   /* for screenshots in tests */
	}
	wlr_log(WLR_INFO, "Panorama on WAYLAND_DISPLAY=%s, modifier %s", socket,
		server.mod == WLR_MODIFIER_LOGO ? "Super" : "Alt");
	wl_display_run(server.wl_display);

	/* Leaving: the apps go, then the backend, which gives the console (and
	 * the GPU) back. The rest the process exit frees; wlroots asserts on
	 * every listener still attached, and an abort here helps no one. */
	wlr_log(WLR_INFO, "Panorama ends");
	wl_display_destroy_clients(server.wl_display);
	if (!server.update_exec) stop_app_scopes();
	if (server.backend) {
		wl_list_remove(&server.new_output.link);
		wl_list_remove(&server.new_input.link);
		struct wlr_backend *b = server.backend;
		server.backend = NULL;   /* on_backend_gone: nothing left to do */
		wlr_backend_destroy(b);
	}
	update_exec(&server);   /* MOD+U: the new build takes over (100); returns only on failure */
	return server.update_exec ? 1 : 0;
}
