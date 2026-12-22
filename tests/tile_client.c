/* For tests/mirror.sh: a small window that follows its own tile through
 * panorama-tile-v1 and prints every state line it is told, for argv[1]
 * seconds. */
#define _GNU_SOURCE
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "panorama-tile-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct panorama_tile_manager_v1 *tiles;
static struct wl_surface *surf;
static int cw = 320, ch = 200;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
	if (!strcmp(iface, wl_compositor_interface.name)) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, panorama_tile_manager_v1_interface.name)) tiles = wl_registry_bind(r, name, &panorama_tile_manager_v1_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg = { reg_global, reg_remove };

static void ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { ping };

static void draw(void) {
	int fd = memfd_create("tile", 0), size = cw * ch * 4;
	if (fd < 0 || ftruncate(fd, size) < 0) exit(1);
	uint32_t *px = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	for (int i = 0; i < cw * ch; i++) px[i] = 0xff305080;
	munmap(px, (size_t)size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, cw, ch, cw * 4, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_surface_attach(surf, b, 0, 0);
	wl_surface_damage_buffer(surf, 0, 0, cw, ch);
	wl_surface_commit(surf);
}

static void xs_configure(void *d, struct xdg_surface *xs, uint32_t serial) {
	xdg_surface_ack_configure(xs, serial);
	draw();
}
static const struct xdg_surface_listener xs_l = { xs_configure };
static void top_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *s) {
	if (w > 0 && h > 0) { cw = w; ch = h; }
}
static void top_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener top_l = { top_configure, top_close };

static void tile_state(void *d, struct panorama_tile_v1 *t, const char *line) {
	printf("%s\n", line);
	fflush(stdout);
}
static const struct panorama_tile_v1_listener tile_l = { tile_state };

int main(int argc, char **argv) {
	int secs = argc > 1 ? atoi(argv[1]) : 5;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) return 1;
	wl_registry_add_listener(wl_display_get_registry(dpy), &reg, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm) return 1;
	if (!tiles) { printf("no panorama_tile_manager_v1\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);
	surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *top = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(top, &top_l, NULL);
	xdg_toplevel_set_app_id(top, "tile-client");
	wl_surface_commit(surf);
	wl_display_roundtrip(dpy);
	wl_display_roundtrip(dpy);
	struct panorama_tile_v1 *tile = panorama_tile_manager_v1_get_tile(tiles, top);
	panorama_tile_v1_add_listener(tile, &tile_l, NULL);
	time_t end = time(NULL) + secs;
	while (time(NULL) < end) {
		wl_display_flush(dpy);
		struct pollfd pf = { wl_display_get_fd(dpy), POLLIN, 0 };
		if (poll(&pf, 1, 200) > 0 && wl_display_dispatch(dpy) < 0) break;
		wl_display_dispatch_pending(dpy);
	}
	return 0;
}
