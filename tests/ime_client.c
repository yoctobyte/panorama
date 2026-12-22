/* A test input method (input-method-v2): when a text field activates it,
 * it commits argv[1] once, then exits. With argv[2] = seconds, it first
 * shows a 200x40 magenta candidate popup for that long.
 * tests/ime.sh builds and runs it. */
#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <wayland-client.h>
#include "input-method-unstable-v2-client-protocol.h"

static struct wl_seat *seat;
static struct wl_compositor *comp;
static struct wl_shm *shm;
static int popup_s;
static struct zwp_input_method_manager_v2 *mgr;
static struct zwp_input_method_v2 *im;
static uint32_t serial;
static int active, sent, unavailable;
static const char *text;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
	if (!strcmp(iface, wl_seat_interface.name) && !seat) seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	else if (!strcmp(iface, wl_compositor_interface.name)) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, zwp_input_method_manager_v2_interface.name))
		mgr = wl_registry_bind(r, name, &zwp_input_method_manager_v2_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg = { reg_global, reg_remove };

static void im_activate(void *d, struct zwp_input_method_v2 *m) { active = 1; }
static void im_deactivate(void *d, struct zwp_input_method_v2 *m) { active = 0; }
static void im_surrounding(void *d, struct zwp_input_method_v2 *m, const char *t, uint32_t c, uint32_t a) {}
static void im_cause(void *d, struct zwp_input_method_v2 *m, uint32_t c) {}
static void im_content(void *d, struct zwp_input_method_v2 *m, uint32_t h, uint32_t p) {}
static void popup_rect(void *d, struct zwp_input_popup_surface_v2 *p, int32_t x, int32_t y, int32_t w, int32_t h) {
	printf("ime: popup rectangle %d,%d %dx%d\n", x, y, w, h);
}
static const struct zwp_input_popup_surface_v2_listener popup_l = { popup_rect };

static void show_popup(struct wl_display *dpy) {
	int w = 200, h = 40, fd = memfd_create("ime-popup", 0);
	if (fd < 0 || ftruncate(fd, w * h * 4)) return;
	uint32_t *px = mmap(NULL, (size_t)w * h * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	for (int i = 0; i < w * h; i++) px[i] = 0xffff00ff;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, w * h * 4);
	struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
	struct wl_surface *s = wl_compositor_create_surface(comp);
	struct zwp_input_popup_surface_v2 *p = zwp_input_method_v2_get_input_popup_surface(im, s);
	zwp_input_popup_surface_v2_add_listener(p, &popup_l, NULL);
	wl_surface_attach(s, buf, 0, 0);
	wl_surface_damage(s, 0, 0, w, h);
	wl_surface_commit(s);
	wl_display_flush(dpy);
	printf("ime: popup up\n");
	fflush(stdout);
}

static struct wl_display *gdpy;
static int holding;   /* showing the popup: nested done events commit nothing */
static void im_done(void *d, struct zwp_input_method_v2 *m) {
	serial++;
	if (holding) return;
	if (active && !sent && popup_s > 0) {
		holding = 1;
		zwp_input_method_v2_commit(im, serial);   /* active as seen by the IM: popups may map */
		show_popup(gdpy);
		int left = popup_s * 10;
		popup_s = 0;
		while (left-- > 0) { wl_display_flush(gdpy); wl_display_roundtrip(gdpy); usleep(100000); }
		holding = 0;
	}
	if (active && !sent) {
		zwp_input_method_v2_commit_string(im, text);
		zwp_input_method_v2_commit(im, serial);
		sent = 1;
		printf("ime: committed\n");
	}
}
static void im_unavailable(void *d, struct zwp_input_method_v2 *m) { unavailable = 1; }
static const struct zwp_input_method_v2_listener im_l = {
	im_activate, im_deactivate, im_surrounding, im_cause, im_content, im_done, im_unavailable,
};

int main(int argc, char **argv) {
	text = argc > 1 ? argv[1] : "hello";
	popup_s = argc > 2 ? atoi(argv[2]) : 0;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) return 1;
	gdpy = dpy;
	wl_registry_add_listener(wl_display_get_registry(dpy), &reg, NULL);
	wl_display_roundtrip(dpy);
	if (!seat || !mgr) { printf("ime: no input-method-v2\n"); return 1; }
	im = zwp_input_method_manager_v2_get_input_method(mgr, seat);
	zwp_input_method_v2_add_listener(im, &im_l, NULL);
	printf("ime: up\n");
	fflush(stdout);
	while (!sent && !unavailable && wl_display_dispatch(dpy) != -1) {}
	wl_display_roundtrip(dpy);
	fflush(stdout);
	return unavailable ? 2 : 0;
}
