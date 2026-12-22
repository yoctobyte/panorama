#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "xdg-shell-client-protocol.h"
#include "../shape.h"
#include "client.h"
#include "../fontpath.h"

static struct {
	struct wl_display *dpy;
	struct wl_compositor *comp;
	struct wl_shm *shm;
	struct xdg_wm_base *wm;
	struct wl_seat *seat;
	struct wl_pointer *pointer;
	struct wl_surface *surf;
	struct xdg_surface *xs;
	struct xdg_toplevel *top;
	bool configured, dirty, closed;
	int cfg_w, cfg_h;
	double px, py;
	int state_fd;
	char sbuf[4096];
	size_t sn;
	char pend_state[16];
	int pend_tw, pend_th, pend_focus;
	uint64_t state_retry_ms;
	const struct app_ops *ops;
	struct app a;
} C = { .state_fd = -1 };

static FT_Library ft;
static FT_Face face;

static uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* ---- drawing ---- */

void app_fill(struct app *a, int x, int y, int w, int h, uint32_t argb) {
	int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
	int x1 = x + w > a->w ? a->w : x + w, y1 = y + h > a->h ? a->h : y + h;
	uint32_t al = argb >> 24;
	for (int j = y0; j < y1; j++) {
		uint32_t *row = a->px + (size_t)j * a->w;
		for (int i = x0; i < x1; i++) {
			if (al == 255) { row[i] = argb; continue; }
			uint32_t d = row[i], o = 0xff000000;
			for (int sft = 0; sft < 24; sft += 8) {
				uint32_t s = (argb >> sft) & 255, t = (d >> sft) & 255;
				o |= ((s * al + t * (255 - al)) / 255) << sft;
			}
			row[i] = o;
		}
	}
}

static uint32_t next_cp(const unsigned char **p) {
	const unsigned char *s = *p;
	uint32_t c = *s++;
	int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
	if (extra) c &= 0x3f >> extra;
	while (extra-- && (*s & 0xc0) == 0x80) c = (c << 6) | (*s++ & 0x3f);
	*p = s;
	return c;
}

static void blend_bitmap(struct app *a, FT_Bitmap *b, int gx, int gy, uint32_t argb) {
	for (unsigned j = 0; j < b->rows; j++) {
		int yy = gy + (int)j;
		if (yy < 0 || yy >= a->h) continue;
		for (unsigned i = 0; i < b->width; i++) {
			int xx = gx + (int)i;
			if (xx < 0 || xx >= a->w) continue;
			uint32_t cov = b->buffer[j * (unsigned)b->pitch + i] * ((argb >> 24) & 255) / 255;
			if (!cov) continue;
			uint32_t *d = &a->px[(size_t)yy * a->w + xx], o = 0xff000000;
			for (int sft = 0; sft < 24; sft += 8) {
				uint32_t sc = (argb >> sft) & 255, t = (*d >> sft) & 255;
				o |= ((sc * cov + t * (255 - cov)) / 255) << sft;
			}
			*d = o;
		}
	}
}

static int text_run(struct app *a, int x, int y, int px, uint32_t argb, const char *s, int max_w) {
	if (!face || px <= 0) return 0;
	FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
	int pen = 0, base = (int)(face->size->metrics.ascender >> 6);
	struct shaped *sg;
	int ns = shape_needed(s) ? shape(face, px, s, &sg) : -1;
	if (ns >= 0) {   /* beyond Latin: fallback fonts, harfbuzz (shape.h); 26.6 */
		int p26 = 0;
		for (int i = 0; i < ns; i++) {
			if (max_w > 0 && (p26 + sg[i].adv + 63) >> 6 > max_w) break;
			if (a && !FT_Load_Glyph(sg[i].face, sg[i].gi, FT_LOAD_RENDER)) {
				FT_GlyphSlot g = sg[i].face->glyph;
				blend_bitmap(a, &g->bitmap, x + ((p26 + sg[i].dx + 32) >> 6) + g->bitmap_left,
					y + base - ((sg[i].dy + 32) >> 6) - g->bitmap_top, argb);
			}
			p26 += sg[i].adv;
		}
		free(sg);
		return (p26 + 63) >> 6;
	}
	for (const unsigned char *p = (const unsigned char *)s; *p; ) {
		uint32_t c = next_cp(&p);
		if (FT_Load_Char(face, c, a ? FT_LOAD_RENDER : FT_LOAD_DEFAULT)) continue;
		FT_GlyphSlot g = face->glyph;
		int adv = (int)(g->advance.x >> 6);
		if (max_w > 0 && pen + adv > max_w) break;
		if (a) blend_bitmap(a, &g->bitmap, x + pen + g->bitmap_left, y + base - g->bitmap_top, argb);
		pen += adv;
	}
	return pen;
}

int app_text(struct app *a, int x, int y, int px, uint32_t argb, const char *s, int max_w) {
	return text_run(a, x, y, px, argb, s, max_w);
}

int app_text_width(const char *s, int px) {
	return text_run(NULL, 0, 0, px, 0, s, 0);
}

bool app_front(const struct app *a) {
	return !strcmp(a->state, "front") || !strcmp(a->state, "maximized") || !strcmp(a->state, "fullscreen");
}

/* ---- launching ---- */

void app_launch(const char *cmd) {
	pid_t p = fork();
	if (p == 0) {
		setsid();
		if (fork() == 0) {
			execl("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (p > 0) while (waitpid(p, NULL, 0) < 0 && errno == EINTR) {}
}

static bool in_path(const char *name) {
	const char *path = getenv("PATH");
	char buf[4096];
	snprintf(buf, sizeof(buf), "%s", path ? path : "/usr/bin:/bin");
	for (char *sv = NULL, *d = strtok_r(buf, ":", &sv); d; d = strtok_r(NULL, ":", &sv)) {
		char p[PATH_MAX];
		snprintf(p, sizeof(p), "%s/%s", d, name);
		if (access(p, X_OK) == 0) return true;
	}
	return false;
}

void app_launch_in_terminal(const char *cmd) {
	static const char *const terms[][2] = { { "foot", "foot" }, { "kitty", "kitty" },
		{ "alacritty", "alacritty -e" }, { "xterm", "xterm -e" } };
	char full[2048], q[1500];
	size_t k = 0;
	for (const char *c = cmd; *c && k + 5 < sizeof(q); c++) {
		if (*c == '\'') { memcpy(q + k, "'\\''", 4); k += 4; } else q[k++] = *c;
	}
	q[k] = 0;
	for (size_t i = 0; i < sizeof(terms) / sizeof(terms[0]); i++) {
		if (!in_path(terms[i][0])) continue;
		snprintf(full, sizeof(full), "%s sh -c '%s'", terms[i][1], q);
		app_launch(full);
		return;
	}
}

/* ---- the grid state ($PANORAMA_STATE) ---- */

static void state_connect(void) {
	const char *p = getenv("PANORAMA_STATE");
	C.state_retry_ms = now_ms() + 2000;
	if (!p || !*p) return;
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", p);
	char req[128];
	int rl = snprintf(req, sizeof(req), "%s\n", C.ops->watch ? C.ops->watch : "watch self");
	if (fd < 0 || connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 || write(fd, req, (size_t)rl) != rl) {
		if (fd >= 0) close(fd);
		return;
	}
	C.state_fd = fd;
	C.sn = 0;
}

static void field(const char *line, const char *name, char *out, size_t n) {
	out[0] = 0;
	size_t l = strlen(name);
	for (const char *p = line; (p = strstr(p, name)); p += l) {
		if ((p == line || p[-1] == ' ') && p[l] == '=') {
			p += l + 1;
			size_t k = strcspn(p, " ");
			if (k >= n) k = n - 1;
			memcpy(out, p, k);
			out[k] = 0;
			return;
		}
	}
}

void app_send(const char *line) {
	if (C.state_fd < 0) return;
	char buf[256];
	int n = snprintf(buf, sizeof(buf), "%s\n", line);
	if (send(C.state_fd, buf, (size_t)n, MSG_NOSIGNAL) != n) {}
}

void app_quit(void) { C.closed = true; }

/* the theme's font (105), or the system's; kept when nothing new is found */
static void load_font(void) {
	static char cur[PATH_MAX];
	char fp[PATH_MAX];
	if (!ft || !font_for(theme_str("font.ui"), theme_dir(), fp, sizeof(fp), NULL) || !strcmp(fp, cur)) return;
	FT_Face nf;
	if (FT_New_Face(ft, fp, 0, &nf)) return;
	if (face) FT_Done_Face(face);
	face = nf;
	snprintf(cur, sizeof(cur), "%s", fp);
}

static void state_line(char *line) {
	if (!strncmp(line, "icons ", 6)) { C.dirty = true; return; }   /* an icon asked for: look again */
	if (!strncmp(line, "theme ", 6)) {
		char *path = strchr(line, '\t');
		if (path && path[1]) {
			theme_load(path + 1);
			load_font();
			C.dirty = true;
		}
		return;
	}
	if (C.ops->line && strncmp(line, "win ", 4) && strncmp(line, "layout ", 7)) {
		C.ops->line(&C.a, line);
		if (!strcmp(line, "done")) C.dirty = true;
	}
	if (!strncmp(line, "win ", 4)) {
		char v[32];
		field(line, "state", C.pend_state, sizeof(C.pend_state));
		field(line, "tile", v, sizeof(v));
		sscanf(v, "%dx%d", &C.pend_tw, &C.pend_th);
		field(line, "focus", v, sizeof(v));
		C.pend_focus = atoi(v);
	} else if (!strcmp(line, "done")) {
		struct app *a = &C.a;
		if (strcmp(a->state, C.pend_state) || a->tile_w != C.pend_tw || a->tile_h != C.pend_th || a->focus != !!C.pend_focus) {
			snprintf(a->state, sizeof(a->state), "%s", C.pend_state);
			a->tile_w = C.pend_tw;
			a->tile_h = C.pend_th;
			a->focus = C.pend_focus;
			C.dirty = true;
		}
	}
}

static void state_read(void) {
	if (C.sn >= sizeof(C.sbuf) / 2) C.sn = 0;   /* a line too long: drop it */
	char in[sizeof(C.sbuf) / 2];
	ssize_t r = read(C.state_fd, in, sizeof(in));
	if (r <= 0) {
		close(C.state_fd);
		C.state_fd = -1;
		C.state_retry_ms = now_ms() + 2000;
		return;
	}
	memcpy(C.sbuf + C.sn, in, (size_t)r);
	C.sn += (size_t)r;
	char *s = C.sbuf, *nl;
	while ((nl = memchr(s, '\n', C.sn - (size_t)(s - C.sbuf)))) {
		*nl = 0;
		state_line(s);
		s = nl + 1;
	}
	C.sn -= (size_t)(s - C.sbuf);
	memmove(C.sbuf, s, C.sn);
}

/* ---- Wayland ---- */

struct mapping { size_t len; void *mem; };

static void mapping_release(void *data, struct wl_buffer *b) {
	struct mapping *m = data;
	munmap(m->mem, m->len);
	free(m);
	wl_buffer_destroy(b);
}
static const struct wl_buffer_listener mapping_listener = { .release = mapping_release };

static void draw(void) {
	if (!C.configured || C.closed) return;
	int w = C.cfg_w > 0 ? C.cfg_w : 960, h = C.cfg_h > 0 ? C.cfg_h : 540;
	int stride = w * 4;
	size_t len = (size_t)stride * h;
	int fd = memfd_create("panorama-app", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, (off_t)len) < 0) { if (fd >= 0) close(fd); return; }
	void *mem = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (mem == MAP_FAILED) { close(fd); return; }
	struct wl_shm_pool *pool = wl_shm_create_pool(C.shm, fd, (int32_t)len);
	struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	struct mapping *m = malloc(sizeof(*m));
	m->len = len;
	m->mem = mem;
	wl_buffer_add_listener(buf, &mapping_listener, m);
	C.a.px = mem;
	C.a.w = w;
	C.a.h = h;
	C.ops->draw(&C.a);
	wl_surface_attach(C.surf, buf, 0, 0);
	wl_surface_damage_buffer(C.surf, 0, 0, w, h);
	wl_surface_commit(C.surf);
	C.dirty = false;
}

void app_redraw(struct app *a) { C.dirty = true; }

static void wm_ping(void *d, struct xdg_wm_base *wm, uint32_t serial) { xdg_wm_base_pong(wm, serial); }
static const struct xdg_wm_base_listener wm_listener = { .ping = wm_ping };

static void xs_configure(void *d, struct xdg_surface *xs, uint32_t serial) {
	xdg_surface_ack_configure(xs, serial);
	C.configured = true;
	C.dirty = true;
}
static const struct xdg_surface_listener xs_listener = { .configure = xs_configure };

static void top_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {
	if (w > 0 && h > 0) { C.cfg_w = w; C.cfg_h = h; }
}
static void top_close(void *d, struct xdg_toplevel *t) { C.closed = true; }
static void top_bounds(void *d, struct xdg_toplevel *t, int32_t w, int32_t h) {}
static void top_caps(void *d, struct xdg_toplevel *t, struct wl_array *c) {}
static const struct xdg_toplevel_listener top_listener = {
	.configure = top_configure, .close = top_close,
	.configure_bounds = top_bounds, .wm_capabilities = top_caps,
};

static void p_enter(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *f, wl_fixed_t x, wl_fixed_t y) {
	C.px = wl_fixed_to_double(x); C.py = wl_fixed_to_double(y);
}
static void p_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *f) {}
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
	C.px = wl_fixed_to_double(x); C.py = wl_fixed_to_double(y);
}
static void p_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t, uint32_t button, uint32_t state) {
	if (state == WL_POINTER_BUTTON_STATE_PRESSED && C.ops->click) C.ops->click(&C.a, (int)C.px, (int)C.py, (int)button);
}
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) {}
static void p_frame(void *d, struct wl_pointer *p) {}
static void p_source(void *d, struct wl_pointer *p, uint32_t s) {}
static void p_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {}
static void p_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {}
static const struct wl_pointer_listener pointer_listener = {
	.enter = p_enter, .leave = p_leave, .motion = p_motion, .button = p_button, .axis = p_axis,
	.frame = p_frame, .axis_source = p_source, .axis_stop = p_stop, .axis_discrete = p_discrete,
};

static void seat_caps(void *d, struct wl_seat *s, uint32_t caps) {
	if ((caps & WL_SEAT_CAPABILITY_POINTER) && !C.pointer) {
		C.pointer = wl_seat_get_pointer(s);
		wl_pointer_add_listener(C.pointer, &pointer_listener, NULL);
	}
}
static void seat_name(void *d, struct wl_seat *s, const char *n) {}
static const struct wl_seat_listener seat_listener = { .capabilities = seat_caps, .name = seat_name };

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
	if (!strcmp(iface, wl_compositor_interface.name)) C.comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name)) C.shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		C.wm = wl_registry_bind(r, name, &xdg_wm_base_interface, ver < 5 ? ver : 5);
		xdg_wm_base_add_listener(C.wm, &wm_listener, NULL);
	} else if (!strcmp(iface, wl_seat_interface.name) && !C.seat) {
		C.seat = wl_registry_bind(r, name, &wl_seat_interface, ver < 5 ? ver : 5);
		wl_seat_add_listener(C.seat, &seat_listener, NULL);
	}
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg_listener = { .global = reg_global, .global_remove = reg_remove };

int app_run(const char *app_id, const char *title, const struct app_ops *ops, void *data) {
	signal(SIGPIPE, SIG_IGN);
	signal(SIGCHLD, SIG_IGN);   /* launched programs are not ours to wait for */
	C.ops = ops;
	const char *theme = getenv("PANORAMA_THEME_DIR");
	if (!theme || !*theme) theme = getenv("PANORAMA_THEME");
	theme_load(theme && *theme ? theme : "panorama");
	C.a.data = data;
	C.a.modkey = getenv("PANORAMA_MODKEY") && *getenv("PANORAMA_MODKEY") ? getenv("PANORAMA_MODKEY") : "Super";
	if (FT_Init_FreeType(&ft) == 0) load_font();
	C.dpy = wl_display_connect(NULL);
	if (!C.dpy) { fprintf(stderr, "%s: no Wayland display\n", app_id); return 1; }
	struct wl_registry *reg = wl_display_get_registry(C.dpy);
	wl_registry_add_listener(reg, &reg_listener, NULL);
	wl_display_roundtrip(C.dpy);
	if (!C.comp || !C.shm || !C.wm) { fprintf(stderr, "%s: compositor lacks xdg-shell or shm\n", app_id); return 1; }
	C.surf = wl_compositor_create_surface(C.comp);
	C.xs = xdg_wm_base_get_xdg_surface(C.wm, C.surf);
	xdg_surface_add_listener(C.xs, &xs_listener, NULL);
	C.top = xdg_surface_get_toplevel(C.xs);
	xdg_toplevel_add_listener(C.top, &top_listener, NULL);
	xdg_toplevel_set_app_id(C.top, app_id);
	xdg_toplevel_set_title(C.top, title);
	wl_surface_commit(C.surf);
	state_connect();
	uint64_t next_tick = now_ms() + (ops->tick_ms ? (uint64_t)ops->tick_ms : 1000000);
	while (!C.closed) {
		if (C.dirty) draw();
		while (wl_display_prepare_read(C.dpy) != 0) wl_display_dispatch_pending(C.dpy);
		wl_display_flush(C.dpy);
		uint64_t now = now_ms();
		uint64_t wake = next_tick;
		if (C.state_fd < 0 && C.state_retry_ms < wake) wake = C.state_retry_ms;
		int timeout = wake > now ? (int)(wake - now) : 0;
		if (C.dirty) timeout = 0;
		struct pollfd pf[2] = { { wl_display_get_fd(C.dpy), POLLIN, 0 }, { C.state_fd, POLLIN, 0 } };
		int r = poll(pf, C.state_fd >= 0 ? 2 : 1, timeout);
		if (r > 0 && (pf[0].revents & POLLIN)) {
			if (wl_display_read_events(C.dpy) < 0) break;
		} else {
			wl_display_cancel_read(C.dpy);
		}
		if (r > 0 && (pf[0].revents & (POLLERR | POLLHUP))) break;
		if (wl_display_dispatch_pending(C.dpy) < 0) break;
		if (C.state_fd >= 0 && r > 0 && (pf[1].revents & (POLLIN | POLLHUP))) state_read();
		now = now_ms();
		if (C.state_fd < 0 && now >= C.state_retry_ms) state_connect();
		if (ops->tick_ms && now >= next_tick) {
			C.dirty = true;
			next_tick = now + (uint64_t)ops->tick_ms;
		}
	}
	wl_display_disconnect(C.dpy);
	return 0;
}
