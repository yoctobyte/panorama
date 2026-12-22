/* Panorama: a theme's apps.* (IDEAS 105): what the toolkits of the apps
 * Panorama starts read, through their environment, and the compositor's
 * own pointer. Only what is installed is set; otherwise (and when the
 * theme says nothing) the values Panorama itself was started with stay.
 * The host desktop's settings are never touched. Apps already running
 * keep their look until they start again. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/util/log.h>
#include "appearance.h"
#include "notify.h"
#include "panorama.h"
#include "theme.h"

static const char *vars[] = { "GTK_THEME", "XCURSOR_THEME", "XCURSOR_SIZE", "QT_STYLE_OVERRIDE", "ADW_DEBUG_COLOR_SCHEME" };
#define NV (sizeof(vars) / sizeof(vars[0]))
static char *orig[NV];
static bool saved;

static void put(int i, const char *v) {
	if (v && *v) setenv(vars[i], v, 1);
	else if (orig[i]) setenv(vars[i], orig[i], 1);
	else unsetenv(vars[i]);
}

/* The settings portal (panorama-bus, not nested): what Firefox, Chromium,
 * GTK 4 and Qt 6 read there. Only installed themes are named. */
static void line(char *buf, size_t n, size_t *len, const char *ns, const char *key, char type, const char *val) {
	if (*len < n) *len += (size_t)snprintf(buf + *len, n - *len, "setting\t%s\t%s\t%c\t%s\n", ns, key, type, val);
}

static void portal_settings(const char *gtk, const char *cur, const char *size, const char *cs) {
	char buf[2048] = "", v[160];
	size_t len = 0, n = sizeof(buf);
	const char *A = "org.freedesktop.appearance", *G = "org.gnome.desktop.interface";
	bool dark = !strcmp(cs, "prefer-dark"), light = !strcmp(cs, "prefer-light");
	line(buf, n, &len, A, "color-scheme", 'u', dark ? "1" : light ? "2" : "0");
	uint32_t a = theme_color("color.accent");
	snprintf(v, sizeof(v), "%.4f %.4f %.4f", ((a >> 16) & 255) / 255.0, ((a >> 8) & 255) / 255.0, (a & 255) / 255.0);
	line(buf, n, &len, A, "accent-color", 'c', v);
	line(buf, n, &len, G, "color-scheme", 's', dark || light ? cs : "default");
	if (theme_gtk_installed(gtk)) line(buf, n, &len, G, "gtk-theme", 's', gtk);
	const char *icons = theme_str("apps.icon_theme");
	if (theme_icons_installed(icons)) line(buf, n, &len, G, "icon-theme", 's', icons);
	if (theme_cursor_installed(cur)) line(buf, n, &len, G, "cursor-theme", 's', cur);
	if (*size) line(buf, n, &len, G, "cursor-size", 'i', size);
	if (theme_has("font.ui") && *theme_str("font.ui")) {
		snprintf(v, sizeof(v), "%s 11", theme_str("font.ui"));
		line(buf, n, &len, G, "font-name", 's', v);
	}
	if (theme_has("font.mono") && *theme_str("font.mono")) {
		snprintf(v, sizeof(v), "%s 11", theme_str("font.mono"));
		line(buf, n, &len, G, "monospace-font-name", 's', v);
	}
	notify_settings(buf);
}

void appearance_apply(struct pano_server *server) {
	if (!saved) {
		for (size_t i = 0; i < NV; i++) orig[i] = getenv(vars[i]) ? strdup(getenv(vars[i])) : NULL;
		saved = true;
	}
	const char *gtk = theme_str("apps.gtk_theme"), *cur = theme_str("apps.cursor_theme");
	put(0, theme_gtk_installed(gtk) ? gtk : NULL);
	put(1, theme_cursor_installed(cur) ? cur : NULL);
	char size[16] = "";
	if (theme_has("apps.cursor_size") && theme_num("apps.cursor_size") >= 8 && theme_num("apps.cursor_size") <= 256)
		snprintf(size, sizeof(size), "%d", (int)theme_num("apps.cursor_size"));
	put(2, size);
	put(3, theme_str("apps.qt_style"));
	/* libadwaita reads this one, also when nested (the settings portal,
	 * portal_settings(), is Panorama's own session's) */
	const char *cs = theme_has("apps.color_scheme") ? theme_str("apps.color_scheme") : "";
	put(4, !strcmp(cs, "prefer-dark") || !strcmp(cs, "prefer-light") || !strcmp(cs, "default") ? cs : NULL);

	portal_settings(gtk, cur, size, cs);
	/* Panorama's own pointer: the same theme and size */
	if (!server->cursor) return;
	const char *name = getenv("XCURSOR_THEME");
	int px = getenv("XCURSOR_SIZE") ? atoi(getenv("XCURSOR_SIZE")) : 24;
	if (px < 8 || px > 256) px = 24;
	static char now_name[64] = "\001";
	static int now_px;
	if (!strcmp(now_name, name ? name : "") && now_px == px) return;
	struct wlr_xcursor_manager *m = wlr_xcursor_manager_create(name, (uint32_t)px);
	if (!m) return;
	struct wlr_xcursor_manager *old = server->cursor_mgr;
	server->cursor_mgr = m;
	/* the pointer moves to the new manager before the old one goes (a
	 * client's own pointer image comes back on its next enter) */
	wlr_cursor_set_xcursor(server->cursor, m, cursor_idle_name(server));
	if (old) wlr_xcursor_manager_destroy(old);
	xwayland_cursor_refresh(server);
	snprintf(now_name, sizeof(now_name), "%s", name ? name : "");
	now_px = px;
	wlr_log(WLR_INFO, "pointer: %s, %d px", name && *name ? name : "default", px);
}
