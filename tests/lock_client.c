/* tests/lock.sh's screen locker: ext-session-lock-v1, a red surface on the
 * first output, keys printed ("key N"). lock_client unlock SECS: unlocks
 * after SECS; lock_client die SECS: exits after SECS without unlocking
 * (a crashed locker). Prints "locked" when the compositor says so,
 * "finished" if it refused. */
#define _GNU_SOURCE
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "ext-session-lock-v1-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct wl_output *out;
static struct wl_seat *seat;
static struct ext_session_lock_manager_v1 *mgr;
static struct wl_surface *surf;
static bool locked, finished;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
	if (!strcmp(iface, wl_compositor_interface.name)) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_output_interface.name) && !out) out = wl_registry_bind(r, name, &wl_output_interface, 1);
	else if (!strcmp(iface, wl_seat_interface.name)) seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	else if (!strcmp(iface, ext_session_lock_manager_v1_interface.name)) mgr = wl_registry_bind(r, name, &ext_session_lock_manager_v1_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void lk_locked(void *d, struct ext_session_lock_v1 *l) { locked = true; printf("locked\n"); fflush(stdout); }
static void lk_finished(void *d, struct ext_session_lock_v1 *l) { finished = true; printf("finished\n"); fflush(stdout); }
static const struct ext_session_lock_v1_listener lk_l = { lk_locked, lk_finished };

static void ls_configure(void *d, struct ext_session_lock_surface_v1 *ls, uint32_t serial, uint32_t w, uint32_t h) {
	ext_session_lock_surface_v1_ack_configure(ls, serial);
	size_t size = (size_t)w * h * 4;
	int fd = memfd_create("lock", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, (off_t)size) < 0) exit(1);
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	for (size_t i = 0; i < size / 4; i++) px[i] = 0xffff0000;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
	struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, (int32_t)w, (int32_t)h, (int32_t)w * 4, WL_SHM_FORMAT_XRGB8888);
	wl_surface_attach(surf, buf, 0, 0);
	wl_surface_damage(surf, 0, 0, (int32_t)w, (int32_t)h);
	wl_surface_commit(surf);
}
static const struct ext_session_lock_surface_v1_listener ls_l = { ls_configure };

static void kb_keymap(void *d, struct wl_keyboard *k, uint32_t f, int fd, uint32_t s) { close(fd); }
static void kb_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *su, struct wl_array *a) { printf("keyboard enter\n"); fflush(stdout); }
static void kb_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *su) {}
static void kb_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) {
	if (st) { printf("key %u\n", key); fflush(stdout); }
}
static void kb_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t g) {}
static const struct wl_keyboard_listener kb_l = { kb_keymap, kb_enter, kb_leave, kb_key, kb_mods, NULL };

int main(int argc, char **argv) {
	bool die = argc > 1 && !strcmp(argv[1], "die");
	int secs = argc > 2 ? atoi(argv[2]) : 3;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) return 1;
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!mgr || !comp || !shm || !out) { printf("no lock manager\n"); return 1; }
	if (seat) wl_keyboard_add_listener(wl_seat_get_keyboard(seat), &kb_l, NULL);
	struct ext_session_lock_v1 *lock = ext_session_lock_manager_v1_lock(mgr);
	ext_session_lock_v1_add_listener(lock, &lk_l, NULL);
	surf = wl_compositor_create_surface(comp);
	struct ext_session_lock_surface_v1 *ls = ext_session_lock_v1_get_lock_surface(lock, surf, out);
	ext_session_lock_surface_v1_add_listener(ls, &ls_l, NULL);
	wl_display_flush(dpy);
	time_t end = time(NULL) + secs;
	while (time(NULL) < end && !finished) {
		wl_display_flush(dpy);
		struct pollfd p = { wl_display_get_fd(dpy), POLLIN, 0 };
		if (poll(&p, 1, 200) > 0 && wl_display_dispatch(dpy) < 0) return 1;
		wl_display_dispatch_pending(dpy);
	}
	if (die) _exit(0);   /* gone without unlocking */
	if (locked) ext_session_lock_v1_unlock_and_destroy(lock);
	wl_display_roundtrip(dpy);
	printf("unlocked\n");
	return 0;
}
