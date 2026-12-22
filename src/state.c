/* Panorama: the grid state for apps (IDEAS 89). Where every window sits
 * (front, tile, shared quarter, hidden...), its size on screen, and each
 * screen's layout, as plain text lines to the panorama-state helper, which
 * serves them on the socket $PANORAMA_STATE (see src/helpers/state.c for
 * the format). Nothing Wayland in it: the same lines on any backend.
 * The whole state goes out when it changed, at most once per idle. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/xwayland.h>
#include "helper.h"
#include "icon.h"
#include "state_mirror.h"
#include "panorama.h"
#include "kbd.h"
#include "notify.h"
#include "theme.h"

static struct helper *hp;
static struct wl_event_source *idle;
static char *last;          /* the last state sent in full */
static unsigned next_id;

/* before any helper or app starts: they all inherit the path */
void state_env(void) {
	const char *run = getenv("XDG_RUNTIME_DIR");
	char p[256];
	snprintf(p, sizeof(p), "%s/panorama-%d.state", run && *run ? run : "/tmp", (int)getpid());
	setenv("PANORAMA_STATE", p, true);
}

/* commands from apps (the notifications app: dismiss, invoke, clear;
 * any app: icon <px> <key>) */
static void on_line(const char *line, void *data) {
	char verb[16];
	unsigned id = 0;
	int px = 0, off = 0;
	if (sscanf(line, "icon %d %n", &px, &off) == 1 && off > 0 && px > 0 && px <= 256) {
		icon_fetch(line + off, px);
		return;
	}
	if (!strncmp(line, "pointer warp ", 13)) {   /* SetCursorPos (feature-nnt-windows) */
		input_warp(data, line);
		return;
	}
	if (!strncmp(line, "pointer ", 8)) {   /* tests only (feature-nnt-windows) */
		if (getenv("PANORAMA_TEST_POINTER")) input_test_pointer(data, line);
		return;
	}
	if (sscanf(line, "%15s %u", verb, &id) >= 1 &&
			(!strcmp(verb, "dismiss") || !strcmp(verb, "invoke") || !strcmp(verb, "clear")))
		notify_command(verb, id);
}

static void on_state(bool up, void *data) {
	free(last);   /* a new helper knows nothing: say it all again */
	last = NULL;
	if (up) state_changed(data);
}

void state_init(struct pano_server *server) {
	hp = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-state", on_line, on_state, server);
}

static const char *mode_name(struct pano_shell *sh) {
	return sh->free_mode ? "free" : sh->auto_mode ? "auto" : "grid";
}

static const char *state_of(struct pano_window *w, struct pano_window *front) {
	struct pano_shell *sh = w->sh;
	if (sh->fullscreen == w) return sh->bare == w ? "fullscreen" : "maximized";
	if (!w->visible || w->k <= 0) return "hidden";
	if (sh->free_mode) return "window";
	if (w->sub) return "shared";
	return w == front ? "front" : "tile";
}

static void add(char **buf, size_t *len, size_t *cap, const char *line) {
	size_t n = strlen(line);
	if (*len + n + 2 > *cap) {
		*cap = (*len + n + 2) * 2;
		*buf = realloc(*buf, *cap);
	}
	memcpy(*buf + *len, line, n);
	(*buf)[*len + n] = '\n';
	*len += n + 1;
	(*buf)[*len] = 0;
}

static void send_state(void *data) {
	struct pano_server *server = data;
	idle = NULL;
	bool up = helper_up(hp);   /* down: the mirrors still hear it (state_mirror.c) */
	char *buf = NULL, line[640];
	size_t len = 0, cap = 0;
	/* Tab separates the path, which may contain spaces. The generation
	 * changes on file edits as well as when selecting a different theme. */
	snprintf(line, sizeof(line), "theme generation=%u\t%s", theme_generation(), *theme_dir() ? theme_dir() : "builtin");
	for (char *p = line; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
	add(&buf, &len, &cap, line);
	if (icon_app_generation()) {
		snprintf(line, sizeof(line), "icons generation=%u", icon_app_generation());
		add(&buf, &len, &cap, line);
	}
	struct pano_output *o;
	wl_list_for_each(o, &server->outputs, link) {
		struct pano_shell *sh = &o->shell;
		struct wlr_box sb;
		if (!shell_box(sh, &sb)) continue;
		struct pano_window *front = shell_front(sh), *w;
		snprintf(line, sizeof(line), "layout screen=%s size=%dx%d mode=%s level=%s n=%d front_k=%d scene=%s",
			o->wlr_output->name, sb.width, sb.height, mode_name(sh), auto_level_name(sh->auto_level),
			sh->n, front ? front->k : 0, scene_name(sh->scene));
		if (shell_sets_on()) snprintf(line + strlen(line), sizeof(line) - strlen(line), " set=%d", sh->ws + 1);   /* feature-workspaces */
		for (char *p = line; *p; p++) if (*p == '\n') *p = ' ';
		add(&buf, &len, &cap, line);
		wl_list_for_each(w, &server->windows, link) {
			if (!w->mapped || w->sh != sh) continue;
			if (!w->id) w->id = ++next_id;
			char app[128];
			snprintf(app, sizeof(app), "%s", win_app_id(w) ? win_app_id(w) : "-");
			for (char *p = app; *p; p++) if (*p == ' ' || *p == '\n' || *p == '=') *p = '_';
			int tw = 0, th = 0;
			if (w->visible) { tw = (int)(w->target.w + 0.5); th = (int)(w->target.h + 0.5); }
			int area = sb.width > 0 ? (int)(100.0 * tw * th / ((double)sb.width * sb.height) + 0.5) : 0;
			struct wlr_surface *srf = win_surface(w);
			int bw = srf ? srf->current.buffer_width : 0, bh = srf ? srf->current.buffer_height : 0;
			char x11[400] = "";
			if (shell_sets_on()) snprintf(x11, sizeof(x11), " set=%d", w->ws + 1);
			if (w->xsurface) {
				struct wlr_xwayland_surface *xs = w->xsurface;
				char cls[64], ttl[160];
				snprintf(cls, sizeof(cls), "%s", xs->class ? xs->class : "-");
				snprintf(ttl, sizeof(ttl), "%s", xs->title && *xs->title ? xs->title : "-");
				for (char *p = cls; *p; p++) if (*p == ' ' || *p == '\n' || *p == '=') *p = '_';
				for (char *p = ttl; *p; p++) if (*p == ' ' || *p == '\n' || *p == '=' || *p == '\t') *p = '_';
				snprintf(x11 + strlen(x11), sizeof(x11) - strlen(x11), " x11=0x%x class=%s owner=0x%x geom=%d,%d,%dx%d title=%s",
					(unsigned)xs->window_id, cls, xs->parent ? (unsigned)xs->parent->window_id : 0u,
					xs->x, xs->y, xs->width, xs->height, ttl);
				if (w->nnt) snprintf(x11 + strlen(x11), sizeof(x11) - strlen(x11), " nnt=1 stack=%llu min=%d topmost=%d",
					(unsigned long long)w->nz, w->minimized, xs->above);
			}
			snprintf(line, sizeof(line), "win id=%u pid=%d app=%s screen=%s state=%s focus=%d tile=%dx%d area=%d buffer=%dx%d cell=%d,%d,%d sub=%d render=%s asleep=%d suspended=%d at=%d,%d%s",
				w->id, w->pid, app, o->wlr_output->name, state_of(w, front), w == sh->focus,
				tw, th, area, bw, bh, w->r, w->c, w->k, w->sub, render_name(window_render(w)), w->frozen, w->told_suspended, (int)(w->target.x - sb.x), (int)(w->target.y - sb.y), x11);
			add(&buf, &len, &cap, line);
			mirror_window(w, line);   /* the app's own copy: Wayland protocol, X11 property */
		}
	}
	/* keyboard layout=us(alt-intl) index=2 of=2 (feature-keyboard-layouts) */
	{   /* active: what the seat's keyboard really has (a test can see a real keyboard switch) */
		struct wlr_keyboard *skb = wlr_seat_get_keyboard(server->seat);
		const char *act = "-";
		if (skb && skb->xkb_state && skb->keymap) {
			xkb_layout_index_t g = xkb_state_serialize_layout(skb->xkb_state, XKB_STATE_LAYOUT_EFFECTIVE);
			const char *nm = xkb_keymap_layout_get_name(skb->keymap, g);
			act = nm ? nm : "-";
		}
		char an[96];
		snprintf(an, sizeof(an), "%s", act);
		for (char *p = an; *p; p++) if (*p == ' ') *p = '_';
		snprintf(line, sizeof(line), "keyboard layout=%s index=%d of=%d active=%s", kbd_name(), kbd_group() + 1, kbd_count(), an);
	}
	add(&buf, &len, &cap, line);
	/* notifications (98): note id=.. urgency=.. time=.. default=0|1 icon=.. app=..<TAB>summary<TAB>body
	 * (icon: a name, a path or a picture in the icon cache; - for none) */
	unsigned nid;
	int urg;
	long wall;
	const char *napp, *sum, *body, *nicon;
	bool def;
	for (int i = 0; notify_note(i, &nid, &urg, &wall, &napp, &sum, &body, &def, &nicon); i++) {
		char big[1600], a[128];
		snprintf(a, sizeof(a), "%s", napp[0] ? napp : "-");
		for (char *p = a; *p; p++) if (*p == ' ' || *p == '=' || *p == '\t') *p = '_';
		bool ic = nicon[0] && !strpbrk(nicon, " \t=\n");
		snprintf(big, sizeof(big), "note id=%u urgency=%d time=%ld default=%d icon=%s app=%s\t%s\t%s", nid, urg, wall, def,
			ic ? nicon : "-", a, sum, body);
		for (char *p = big; *p; p++) if (*p == '\n') *p = ' ';
		add(&buf, &len, &cap, big);
	}
	add(&buf, &len, &cap, "done");
	if (!up || (last && !strcmp(last, buf))) { free(buf); return; }
	bool ok = true;
	for (char *s = buf, *nl; ok && (nl = strchr(s, '\n')); s = nl + 1) {
		*nl = 0;
		ok = helper_send(hp, s);
		*nl = '\n';
	}
	free(last);
	last = ok ? buf : NULL;   /* a dropped line: all again next time */
	if (!ok) free(buf);
}

/* something moved: send once the current burst of changes is over */
void state_changed(struct pano_server *server) {
	if (!hp || idle) return;
	idle = wl_event_loop_add_idle(wl_display_get_event_loop(server->wl_display),
		send_state, server);
}
