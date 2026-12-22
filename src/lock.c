/* Panorama: the screen lock. See lock.h. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/util/log.h>
#include "lock.h"
#include "system.h"
#include "text.h"
#include "ui.h"

static struct {
	struct pano_server *server;
	struct wlr_session_lock_manager_v1 *mgr;
	struct wlr_session_lock_v1 *lock;   /* the locker's, NULL when it died or none yet */
	bool locked;                         /* the screen: stays so until the locker unlocks */
	bool sent_locked;
	struct wlr_output *covered[16];      /* screens whose desktop-free frame is out */
	int ncovered;
	char then[512];                      /* run once locked (switch user) */
	struct wl_listener new_lock, new_surface, unlock, destroy;
} L;

struct lock_surface {
	struct wlr_session_lock_surface_v1 *s;
	struct wl_listener destroy;
	struct wl_list link;
};
static struct wl_list surfaces;   /* struct lock_surface */

/* the lockers that speak ext-session-lock-v1, the first installed */
static const char *const lockers[] = { "swaylock", "gtklock", "waylock", "hyprlock", NULL };

static const char *locker(void) {
	const char *env = getenv("PANORAMA_LOCKER");   /* tests, or the user's own */
	if (env && *env) return env;
	for (int i = 0; lockers[i]; i++) if (tool_exists(lockers[i])) return lockers[i];
	return NULL;
}

bool lock_available(void) { return locker() != NULL; }
bool lock_active(void) { return L.locked; }

/* GDM: a greeter on a new VT (what gdmflexiserver did); LightDM: dm-tool */
const char *lock_switch_cmd(void) {
	const char *env = getenv("PANORAMA_SWITCH_USER");
	if (env) return *env ? env : NULL;
	if (tool_exists("dm-tool")) return "dm-tool switch-to-greeter";
	if (tool_exists("busctl") && access("/usr/share/dbus-1/system.d/gdm.conf", F_OK) == 0)
		return "busctl --system call org.gnome.DisplayManager /org/gnome/DisplayManager/LocalDisplayFactory "
			"org.gnome.DisplayManager.LocalDisplayFactory CreateTransientDisplay";
	return NULL;
}

static void surface_destroy(struct wl_listener *l, void *data) {
	struct lock_surface *ls = wl_container_of(l, ls, destroy);
	wl_list_remove(&ls->destroy.link);
	wl_list_remove(&ls->link);
	free(ls);
}

static struct wlr_session_lock_surface_v1 *surface_for(struct wlr_output *o) {
	struct lock_surface *ls;
	wl_list_for_each(ls, &surfaces, link) if (ls->s->output == o) return ls->s;
	return NULL;
}

static void handle_new_surface(struct wl_listener *l, void *data) {
	struct wlr_session_lock_surface_v1 *s = data;
	struct lock_surface *ls = calloc(1, sizeof(*ls));
	if (!ls) return;
	ls->s = s;
	ls->destroy.notify = surface_destroy;
	wl_signal_add(&s->events.destroy, &ls->destroy);
	wl_list_insert(&surfaces, &ls->link);
	wlr_session_lock_surface_v1_configure(s, (uint32_t)s->output->width, (uint32_t)s->output->height);
	server_schedule_frame(L.server);
}

static void forget_lock(void) {
	if (!L.lock) return;
	wl_list_remove(&L.new_surface.link);
	wl_list_remove(&L.unlock.link);
	wl_list_remove(&L.destroy.link);
	L.lock = NULL;
}

static void handle_unlock(struct wl_listener *l, void *data) {
	forget_lock();
	L.locked = false;
	L.then[0] = 0;
	wlr_log(WLR_INFO, "lock: unlocked");
	struct pano_server *server = L.server;
	wlr_seat_keyboard_clear_focus(server->seat);
	if (server->shell->focus) shell_focus(server->shell->focus);
	cursor_update_focus(server, 0);
	server_schedule_frame(server);
}

static void handle_destroy(struct wl_listener *l, void *data) {
	/* gone without unlocking (it crashed, it was killed): stay locked */
	forget_lock();
	if (L.locked) wlr_log(WLR_ERROR, "lock: the locker went away; the screen stays locked (MOD+L starts one again)");
	server_schedule_frame(L.server);
}

static void handle_new_lock(struct wl_listener *l, void *data) {
	struct wlr_session_lock_v1 *lock = data;
	if (L.lock) {   /* one locker at a time */
		wlr_session_lock_v1_destroy(lock);
		return;
	}
	L.lock = lock;
	if (!L.locked) L.ncovered = 0;   /* already locked (a new locker): the screens stay covered */
	L.locked = true;
	L.sent_locked = false;
	L.new_surface.notify = handle_new_surface;
	wl_signal_add(&lock->events.new_surface, &L.new_surface);
	L.unlock.notify = handle_unlock;
	wl_signal_add(&lock->events.unlock, &L.unlock);
	L.destroy.notify = handle_destroy;
	wl_signal_add(&lock->events.destroy, &L.destroy);
	struct pano_server *server = L.server;
	wlr_seat_keyboard_clear_focus(server->seat);
	wlr_seat_pointer_clear_focus(server->seat);
	wlr_log(WLR_INFO, "lock: locked");
	server_schedule_frame(server);
}

void lock_init(struct pano_server *server) {
	L.server = server;
	wl_list_init(&surfaces);
	L.mgr = wlr_session_lock_manager_v1_create(server->wl_display);
	L.new_lock.notify = handle_new_lock;
	wl_signal_add(&L.mgr->events.new_lock, &L.new_lock);
}

void lock_start(struct pano_server *server, const char *then) {
	const char *cmd = locker();
	if (!cmd) {
		notice(server, "No screen locker installed (swaylock, gtklock): cannot lock%s", then ? " or switch users" : "");
		return;
	}
	snprintf(L.then, sizeof(L.then), "%s", then ? then : "");
	if (L.locked && L.lock) {   /* already locked: only the next step */
		if (L.then[0]) { spawn(L.then); L.then[0] = 0; }
		return;
	}
	wlr_log(WLR_INFO, "lock: starting %s", cmd);
	spawn(cmd);
}

void lock_switch_user(struct pano_server *server) {
	const char *sw = lock_switch_cmd();
	if (!sw) { notice(server, "No display manager to switch users with (GDM, LightDM)"); return; }
	lock_start(server, sw);
}

bool lock_render(struct pano_server *server, struct wlr_render_pass *pass, struct wlr_output *output, double ox, double oy) {
	if (!L.locked) return false;
	wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){
		.box = { 0, 0, output->width, output->height }, .color = { 0, 0, 0, 1 } });
	struct wlr_session_lock_surface_v1 *s = surface_for(output);
	if (s && s->surface->mapped) {
		struct wlr_texture *t = wlr_surface_get_texture(s->surface);
		if (t) {
			struct wlr_fbox src;
			wlr_surface_get_buffer_source_box(s->surface, &src);
			wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
				.texture = t, .src_box = src,
				.dst_box = { 0, 0, s->surface->current.width, s->surface->current.height } });
		}
		wlr_surface_send_enter(s->surface, output);
	} else if (!L.lock) {   /* the locker died: say so, nothing else shows */
		int px = output->height / 30;
		struct wlr_texture *t = text_get("Locked. The screen locker stopped: MOD+L starts it again.", px, 0xffc0c0c0);
		if (t) wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = t, .dst_box = { (output->width - (int)t->width) / 2, output->height / 2, (int)t->width, (int)t->height } });
	}
	(void)server; (void)ox; (void)oy;
	return true;
}

/* After the commit. The locker is told "locked" (and a switch-user
 * command runs) only once every lit screen has shown a frame without
 * the desktop: committed, not just drawn. */
void lock_frame_done(struct wlr_output *output, struct timespec *now, bool committed) {
	if (!L.locked) return;
	struct wlr_session_lock_surface_v1 *s = surface_for(output);
	if (s) wlr_surface_send_frame_done(s->surface, now);
	if (!committed) return;
	bool known = false;
	for (int i = 0; i < L.ncovered; i++) known |= L.covered[i] == output;
	if (!known && L.ncovered < 16) L.covered[L.ncovered++] = output;
	if (!L.lock || L.sent_locked) return;
	struct pano_output *o;
	wl_list_for_each(o, &L.server->outputs, link) {
		if (!o->wlr_output->enabled) continue;
		bool c = false;
		for (int i = 0; i < L.ncovered; i++) c |= L.covered[i] == o->wlr_output;
		if (!c) return;
	}
	L.sent_locked = true;
	wlr_session_lock_v1_send_locked(L.lock);
	if (L.then[0]) { wlr_log(WLR_INFO, "lock: locked; now %s", L.then); spawn(L.then); L.then[0] = 0; }
}

/* a screen gone: forget it; a screen whose size changed: the locker's
 * surface follows */
void lock_output_changed(struct wlr_output *output, bool gone) {
	for (int i = 0; i < L.ncovered; i++) if (L.covered[i] == output) { L.covered[i] = L.covered[--L.ncovered]; break; }
	if (gone || !L.locked) return;
	struct wlr_session_lock_surface_v1 *s = surface_for(output);
	if (s) wlr_session_lock_surface_v1_configure(s, output->width, output->height);
}

/* the lock surface of the screen under the pointer, at output coordinates */
static struct wlr_session_lock_surface_v1 *under(struct pano_server *server, double *sx, double *sy) {
	struct wlr_output *o = wlr_output_layout_output_at(server->output_layout, server->cursor->x, server->cursor->y);
	if (!o) return NULL;
	struct wlr_box b;
	wlr_output_layout_get_box(server->output_layout, o, &b);
	*sx = server->cursor->x - b.x;
	*sy = server->cursor->y - b.y;
	return surface_for(o);
}

bool lock_pointer(struct pano_server *server, uint32_t time) {
	if (!L.locked) return false;
	double sx, sy;
	struct wlr_session_lock_surface_v1 *s = under(server, &sx, &sy);
	if (s && s->surface->mapped) {
		wlr_seat_pointer_notify_enter(server->seat, s->surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat, time, sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	}
	return true;
}

bool lock_keyboard_focus(struct pano_server *server) {
	if (!L.locked) return false;
	double sx, sy;
	struct wlr_session_lock_surface_v1 *s = under(server, &sx, &sy);
	if (!s) { struct lock_surface *ls; wl_list_for_each(ls, &surfaces, link) { s = ls->s; break; } }
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	if (s && s->surface->mapped && kb && server->seat->keyboard_state.focused_surface != s->surface)
		wlr_seat_keyboard_notify_enter(server->seat, s->surface, kb->keycodes, kb->num_keycodes, &kb->modifiers);
	return true;
}
