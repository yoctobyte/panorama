/* Prints the Wayland globals the compositor offers, one interface a line. */
#include <stdio.h>
#include <wayland-client.h>
static void g(void *d, struct wl_registry *r, uint32_t n, const char *i, uint32_t v) { printf("%s %u\n", i, v); }
static void gr(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener L = { g, gr };
int main(void) {
	struct wl_display *d = wl_display_connect(NULL);
	if (!d) return 1;
	wl_registry_add_listener(wl_display_get_registry(d), &L, NULL);
	wl_display_roundtrip(d);
	wl_display_disconnect(d);
	return 0;
}
