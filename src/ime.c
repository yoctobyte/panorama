/* Panorama: input methods (text-input-v3 + input-method-v2). The
 * compositor only relays: an app's text field says "I take text" (enable),
 * the input method (fcitx5, ibus's Wayland frontend, a virtual keyboard)
 * is told to activate, and what it composes goes back to the field as a
 * preedit or a commit. While it grabs the keyboard, keys reach it first,
 * after Panorama's own bindings. One seat, one input method at a time.
 * Its candidate popups are drawn with the window whose text field has the
 * focus, just under the text cursor, at the tile's scale. */
#include <stdlib.h>
#include <time.h>
#include <wlr/types/wlr_input_method_v2.h>
#include <wlr/types/wlr_text_input_v3.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/util/log.h>
#include "ime.h"
#include "panorama.h"

struct ti {
	struct wlr_text_input_v3 *in;
	struct wl_list link;
	struct wl_listener enable, commit, disable, destroy;
};

static struct {
	struct pano_server *server;
	struct wlr_input_method_v2 *im;
	struct wlr_input_method_keyboard_grab_v2 *grab;
	struct wl_list tis;
	struct wl_listener new_ti, new_im, im_commit, im_grab, im_destroy, grab_destroy, focus, new_popup;
	struct wl_list popups;   /* struct popup */
} R;

struct popup {
	struct wlr_input_popup_surface_v2 *p;
	struct wl_list link;
	struct wl_listener commit, destroy;
};

/* the text input that has the keyboard focus and is enabled */
static struct ti *focused(void) {
	struct ti *t;
	wl_list_for_each(t, &R.tis, link)
		if (t->in->focused_surface && t->in->current_enabled) return t;
	return NULL;
}

static void send_state(struct wlr_text_input_v3 *in) {
	struct wlr_input_method_v2 *im = R.im;
	if (in->active_features & WLR_TEXT_INPUT_V3_FEATURE_SURROUNDING_TEXT)
		wlr_input_method_v2_send_surrounding_text(im, in->current.surrounding.text ? in->current.surrounding.text : "",
			in->current.surrounding.cursor, in->current.surrounding.anchor);
	wlr_input_method_v2_send_text_change_cause(im, in->current.text_change_cause);
	if (in->active_features & WLR_TEXT_INPUT_V3_FEATURE_CONTENT_TYPE)
		wlr_input_method_v2_send_content_type(im, in->current.content_type.hint, in->current.content_type.purpose);
	wlr_input_method_v2_send_done(im);
}

static void ti_enable(struct wl_listener *l, void *data) {
	struct ti *t = wl_container_of(l, t, enable);
	if (!R.im) return;
	wlr_input_method_v2_send_activate(R.im);
	send_state(t->in);
}

static void ti_commit(struct wl_listener *l, void *data) {
	struct ti *t = wl_container_of(l, t, commit);
	if (!R.im || !t->in->current_enabled || !t->in->focused_surface) return;
	send_state(t->in);
}

static void ti_disable(struct wl_listener *l, void *data) {
	if (!R.im) return;
	wlr_input_method_v2_send_deactivate(R.im);
	wlr_input_method_v2_send_done(R.im);
}

static void ti_destroy(struct wl_listener *l, void *data) {
	struct ti *t = wl_container_of(l, t, destroy);
	if (t->in->current_enabled && R.im) {
		wlr_input_method_v2_send_deactivate(R.im);
		wlr_input_method_v2_send_done(R.im);
	}
	wl_list_remove(&t->enable.link);
	wl_list_remove(&t->commit.link);
	wl_list_remove(&t->disable.link);
	wl_list_remove(&t->destroy.link);
	wl_list_remove(&t->link);
	free(t);
}

static void enter_if_focused(struct wlr_text_input_v3 *in, struct wlr_surface *s) {
	if (s && wl_resource_get_client(in->resource) == wl_resource_get_client(s->resource))
		wlr_text_input_v3_send_enter(in, s);
}

static void new_ti(struct wl_listener *l, void *data) {
	struct wlr_text_input_v3 *in = data;
	struct ti *t = calloc(1, sizeof(*t));
	if (!t) return;
	t->in = in;
	t->enable.notify = ti_enable; wl_signal_add(&in->events.enable, &t->enable);
	t->commit.notify = ti_commit; wl_signal_add(&in->events.commit, &t->commit);
	t->disable.notify = ti_disable; wl_signal_add(&in->events.disable, &t->disable);
	t->destroy.notify = ti_destroy; wl_signal_add(&in->events.destroy, &t->destroy);
	wl_list_insert(&R.tis, &t->link);
	enter_if_focused(in, R.server->seat->keyboard_state.focused_surface);
}

/* the keyboard focus moved: text inputs follow it */
static void focus_change(struct wl_listener *l, void *data) {
	struct wlr_seat_keyboard_focus_change_event *e = data;
	struct ti *t;
	wl_list_for_each(t, &R.tis, link) {
		if (t->in->focused_surface && t->in->focused_surface != e->new_surface) {
			if (t->in->current_enabled && R.im) {
				wlr_input_method_v2_send_deactivate(R.im);
				wlr_input_method_v2_send_done(R.im);
			}
			wlr_text_input_v3_send_leave(t->in);
		}
		if (!t->in->focused_surface) enter_if_focused(t->in, e->new_surface);
	}
}

static void im_commit(struct wl_listener *l, void *data) {
	struct ti *t = focused();
	if (!t || !R.im) return;
	struct wlr_input_method_v2_state *st = &R.im->current;
	if (st->preedit.text)
		wlr_text_input_v3_send_preedit_string(t->in, st->preedit.text, st->preedit.cursor_begin, st->preedit.cursor_end);
	if (st->commit_text) wlr_text_input_v3_send_commit_string(t->in, st->commit_text);
	if (st->delete.before_length || st->delete.after_length)
		wlr_text_input_v3_send_delete_surrounding_text(t->in, st->delete.before_length, st->delete.after_length);
	wlr_text_input_v3_send_done(t->in);
}

static void grab_destroy(struct wl_listener *l, void *data) {
	wl_list_remove(&R.grab_destroy.link);
	R.grab = NULL;
	/* the app gets the modifiers back as they are now */
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(R.server->seat);
	if (kb) wlr_seat_keyboard_notify_modifiers(R.server->seat, &kb->modifiers);
}

static void im_grab(struct wl_listener *l, void *data) {
	R.grab = data;
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(R.server->seat);
	wlr_input_method_keyboard_grab_v2_set_keyboard(R.grab, kb);
	R.grab_destroy.notify = grab_destroy;
	wl_signal_add(&R.grab->events.destroy, &R.grab_destroy);
}

static void im_destroy(struct wl_listener *l, void *data) {
	wl_list_remove(&R.im_commit.link);
	wl_list_remove(&R.im_grab.link);
	wl_list_remove(&R.im_destroy.link);
	wl_list_remove(&R.new_popup.link);
	R.im = NULL;
	struct ti *t = focused();
	if (t) {   /* no half-composed text left behind */
		wlr_text_input_v3_send_preedit_string(t->in, NULL, 0, 0);
		wlr_text_input_v3_send_done(t->in);
	}
	wlr_log(WLR_INFO, "input method gone");
}

/* ---- candidate popups ---- */

/* where the popup goes, in the text field's window: under its cursor */
static bool anchor(struct ti *t, struct wlr_box *cr) {
	if (!t || !t->in->focused_surface) return false;
	*cr = t->in->current.cursor_rectangle;
	if (!(t->in->active_features & WLR_TEXT_INPUT_V3_FEATURE_CURSOR_RECTANGLE)) *cr = (struct wlr_box){ 0, 0, 0, 0 };
	return true;
}

static void popup_commit(struct wl_listener *l, void *data) {
	struct popup *pp = wl_container_of(l, pp, commit);
	struct wlr_box cr;
	if (anchor(focused(), &cr)) {
		/* the text field's cursor, as seen from the popup's corner */
		struct wlr_box r = { 0, -cr.height, cr.width, cr.height };
		wlr_input_popup_surface_v2_send_text_input_rectangle(pp->p, &r);
	}
	server_schedule_frame(R.server);
}

static void popup_destroy(struct wl_listener *l, void *data) {
	struct popup *pp = wl_container_of(l, pp, destroy);
	wl_list_remove(&pp->commit.link);
	wl_list_remove(&pp->destroy.link);
	wl_list_remove(&pp->link);
	free(pp);
	server_schedule_frame(R.server);
}

static void new_popup(struct wl_listener *l, void *data) {
	struct wlr_input_popup_surface_v2 *p = data;
	struct popup *pp = calloc(1, sizeof(*pp));
	if (!pp) return;
	pp->p = p;
	pp->commit.notify = popup_commit; wl_signal_add(&p->surface->events.commit, &pp->commit);
	pp->destroy.notify = popup_destroy; wl_signal_add(&p->events.destroy, &pp->destroy);
	wl_list_insert(&R.popups, &pp->link);
}

struct each { wlr_surface_iterator_func_t it; void *data; int dx, dy; };
static void each_shifted(struct wlr_surface *s, int sx, int sy, void *data) {
	struct each *e = data;
	e->it(s, sx + e->dx, sy + e->dy, e->data);
}

void ime_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data) {
	struct ti *t = focused();
	struct wlr_box cr;
	if (!R.im || wl_list_empty(&R.popups) || !anchor(t, &cr)) return;
	if (win_from_surface(R.server, t->in->focused_surface) != w) return;
	struct popup *pp;
	wl_list_for_each(pp, &R.popups, link) {
		if (!pp->p->surface->mapped) continue;
		struct each e = { it, data, cr.x, cr.y + cr.height };
		wlr_surface_for_each_surface(pp->p->surface, each_shifted, &e);
	}
}

void ime_popups_frame_done(const struct timespec *now) {
	struct popup *pp;
	wl_list_for_each(pp, &R.popups, link) wlr_surface_send_frame_done(pp->p->surface, now);
}

static void new_im(struct wl_listener *l, void *data) {
	struct wlr_input_method_v2 *im = data;
	if (R.im) {
		wlr_log(WLR_INFO, "a second input method: refused (one at a time)");
		wlr_input_method_v2_send_unavailable(im);
		return;
	}
	R.im = im;
	R.im_commit.notify = im_commit; wl_signal_add(&im->events.commit, &R.im_commit);
	R.im_grab.notify = im_grab; wl_signal_add(&im->events.grab_keyboard, &R.im_grab);
	R.im_destroy.notify = im_destroy; wl_signal_add(&im->events.destroy, &R.im_destroy);
	R.new_popup.notify = new_popup; wl_signal_add(&im->events.new_popup_surface, &R.new_popup);
	wlr_log(WLR_INFO, "input method connected");
	struct ti *t = focused();
	if (t) ti_enable(&t->enable, NULL);
}

/* keys from the input method's own virtual keyboard go to the app, or it
 * would get its own output back */
static bool from_im(struct wlr_keyboard *kb) {
	struct wlr_virtual_keyboard_v1 *vk = wlr_input_device_get_virtual_keyboard(&kb->base);
	return vk && R.im && wl_resource_get_client(vk->resource) == wl_resource_get_client(R.im->resource);
}

bool ime_key(struct wlr_keyboard *kb, uint32_t time, uint32_t keycode, uint32_t state) {
	if (!R.grab || from_im(kb)) return false;
	wlr_input_method_keyboard_grab_v2_set_keyboard(R.grab, kb);
	wlr_input_method_keyboard_grab_v2_send_key(R.grab, time, keycode, state);
	return true;
}

bool ime_modifiers(struct wlr_keyboard *kb) {
	if (!R.grab || from_im(kb)) return false;
	wlr_input_method_keyboard_grab_v2_set_keyboard(R.grab, kb);
	wlr_input_method_keyboard_grab_v2_send_modifiers(R.grab, &kb->modifiers);
	return true;
}

void ime_init(struct pano_server *server) {
	R.server = server;
	wl_list_init(&R.tis);
	wl_list_init(&R.popups);
	struct wlr_text_input_manager_v3 *tim = wlr_text_input_manager_v3_create(server->wl_display);
	struct wlr_input_method_manager_v2 *imm = wlr_input_method_manager_v2_create(server->wl_display);
	R.new_ti.notify = new_ti; wl_signal_add(&tim->events.new_text_input, &R.new_ti);
	R.new_im.notify = new_im; wl_signal_add(&imm->events.new_input_method, &R.new_im);
	R.focus.notify = focus_change; wl_signal_add(&server->seat->keyboard_state.events.focus_change, &R.focus);
}
