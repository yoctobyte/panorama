/* Panorama: themes. See theme.h and docs/THEMING.md. */
#define _DEFAULT_SOURCE
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "fontpath.h"
#include "theme.h"
#include "widget_def.h"

/* ---- the schema: every key a theme may set, with today's value ---- */

enum ttype { T_COLOR, T_SIZE, T_NUM, T_TEXT, T_ENUM, T_LIST, T_IMAGE, T_PAINT, T_BOOL };
static const char *const tnames[] = { "colour", "size", "number", "text", "choice", "list", "image", "paint", "yes/no" };

struct tok {
	const char *key;
	enum ttype t;
	const char *def;        /* built-in (today's) value; NULL: the fallback's */
	const char *fallback;   /* the role it follows when the theme sets that */
	const char *opts;       /* T_ENUM: "a|b|c" */
	const char *doc;
};

static const struct tok schema[] = {
	/* meta */
	{ "name", T_TEXT, "Panorama", NULL, NULL, "shown in the settings" },
	{ "inherit", T_TEXT, "", NULL, NULL, "a theme to start from (its name)" },
	{ "description", T_TEXT, "", NULL, NULL, "" },
	{ "author", T_TEXT, "", NULL, NULL, "" },
	{ "license", T_TEXT, "", NULL, NULL, "of the theme's own files (images, fonts)" },
	{ "references", T_LIST, "", NULL, NULL, "what it mimics: screenshots or links, for the artist" },
	{ "requires", T_LIST, "", NULL, NULL, "packages it expects (icon, cursor, GTK themes, fonts)" },

	/* colours by role: widgets and components follow these */
	{ "color.desktop", T_COLOR, "#0d1018", NULL, NULL, "behind everything" },
	{ "color.surface", T_COLOR, "#131823", NULL, NULL, "panels: menus, popups, bars, Panorama's tiles" },
	{ "color.surface_alt", T_COLOR, "#1b2130", NULL, NULL, "on a panel: buttons, fields, rows at rest" },
	{ "color.border", T_COLOR, "#2a3350", NULL, NULL, "edge lines" },
	{ "color.hover", T_COLOR, "#2a3350", NULL, NULL, "under the pointer" },
	{ "color.pressed", T_COLOR, "#33406a", NULL, NULL, "held down" },
	{ "color.text", T_COLOR, "#dbe3ee", NULL, NULL, "" },
	{ "color.text_dim", T_COLOR, "#cfd8e6b3", NULL, NULL, "secondary text" },
	{ "color.text_disabled", T_COLOR, "#5a6070", NULL, NULL, "" },
	{ "color.accent", T_COLOR, "#8ab5ff", NULL, NULL, "focus, selection, the chosen one, fills" },
	{ "color.accent_text", T_COLOR, "#0d1018", NULL, NULL, "text on the accent" },
	{ "color.danger", T_COLOR, "#f7768e", NULL, NULL, "close, kill, urgent" },
	{ "color.warn", T_COLOR, "#ffd27a", NULL, NULL, "" },
	{ "color.ok", T_COLOR, "#9ece6a", NULL, NULL, "" },
	{ "color.shadow", T_COLOR, "#00000060", NULL, NULL, "" },
	{ "color.light", T_COLOR, "#ffffff40", NULL, NULL, "a bevel's lit edge" },
	{ "color.dark", T_COLOR, "#00000080", NULL, NULL, "a bevel's shaded edge" },

	/* type and sizes (px at 1080 lines) */
	{ "font.ui", T_TEXT, "", NULL, NULL, "a family or a file; \"\": the system's sans (fontpath)" },
	{ "font.mono", T_TEXT, "", NULL, NULL, "" },
	{ "size.text", T_SIZE, "21", NULL, NULL, "body text" },
	{ "size.small", T_SIZE, "17", NULL, NULL, "" },
	{ "size.title", T_SIZE, "30", NULL, NULL, "" },
	{ "size.pad_x", T_SIZE, "14", NULL, NULL, "inner space left and right" },
	{ "size.pad_y", T_SIZE, "9", NULL, NULL, "inner space top and bottom" },
	{ "size.row", T_SIZE, "40", NULL, NULL, "a row's or an item's height" },
	{ "size.icon", T_SIZE, "32", NULL, NULL, "" },

	/* shape */
	{ "shape.radius", T_SIZE, "0", NULL, NULL, "rounded corners" },
	{ "shape.border", T_SIZE, "0", NULL, NULL, "edge line width" },
	{ "shape.bevel", T_ENUM, "none", NULL, "none|raised|sunken", "raised: 3D edges, light top-left" },
	{ "shape.shadow", T_ENUM, "none", NULL, "none|hard|soft", "hard: an offset block; soft: blurred" },
	{ "shape.shadow_offset", T_SIZE, "4", NULL, NULL, "" },
	{ "shape.gap", T_SIZE, "8", NULL, NULL, "between tiles" },

	/* the desktop and windows */
	{ "desktop.background", T_PAINT, NULL, "color.desktop", NULL, "a colour, a gradient [a, b] or an image" },
	{ "focus.outline", T_COLOR, "#8ab5ff", "color.accent", NULL, "around the window in focus" },
	{ "focus.width", T_SIZE, "3", NULL, NULL, "px (not scaled)" },
	{ "snapshot.dim", T_COLOR, "#00000059", NULL, NULL, "over a sleeping snapshot tile" },
	{ "snapshot.bg", T_COLOR, "#000000b3", NULL, NULL, "the snapshot's age pill" },
	{ "snapshot.fg", T_COLOR, "#ffd27a", NULL, NULL, "the snapshot's age text" },
	{ "icon.fallback_palette", T_LIST, "", NULL, NULL, "colours behind an app's letter when it has no icon; empty: Panorama's" },
	{ "drag.ghost", T_COLOR, "#8ab5ff99", NULL, NULL, "where a dragged window lands" },
	{ "drag.swap", T_COLOR, "#ffbf4fb3", NULL, NULL, "landing on another window: they swap" },

	/* frames: which windows get Panorama's title bar (protocols.c); its
	 * look is the titlebar, frame_button and frame_border widgets */
	{ "frame.mode", T_ENUM, "app", NULL, "app|auto|panorama",
	  "app: apps draw their own; auto: Panorama frames the apps that let it; panorama: all it can" },
	{ "frame.always", T_LIST, "", NULL, NULL, "app ids framed even when they draw their own" },
	{ "frame.never", T_LIST, "", NULL, NULL, "app ids never framed" },
	{ "frame.min_tile", T_SIZE, "300", NULL, NULL, "a tile narrower than this shows no frame" },
	{ "frame.buttons", T_LIST, "minimize, maximize, close", NULL, NULL, "order, left to right" },
	{ "frame.buttons_side", T_ENUM, "right", NULL, "left|right", "" },

	/* imagery */
	{ "image.start", T_IMAGE, "", NULL, NULL, "a start button's picture" },

	/* the apps' own look (set for the apps Panorama starts) */
	{ "apps.gtk_theme", T_TEXT, "", NULL, NULL, "GTK_THEME" },
	{ "apps.icon_theme", T_TEXT, "", NULL, NULL, "" },
	{ "apps.cursor_theme", T_TEXT, "", NULL, NULL, "XCURSOR_THEME" },
	{ "apps.cursor_size", T_NUM, "24", NULL, NULL, "XCURSOR_SIZE" },
	{ "apps.color_scheme", T_ENUM, "prefer-dark", NULL, "default|prefer-dark|prefer-light", "the portal's colour scheme" },
	{ "apps.qt_style", T_TEXT, "", NULL, NULL, "QT_STYLE_OVERRIDE" },
	{ "search.scrim", T_COLOR, "#00000066", "color.shadow", NULL, "shell detail" },
	{ "notify.empty.fg", T_COLOR, "#cfd8e690", "color.text_dim", NULL, "shell detail" },
	{ "notify.urgent", T_COLOR, "#e0605aff", "color.danger", NULL, "shell detail" },
	{ "monitor.empty.fg", T_COLOR, "#cfd8e690", "color.text_dim", NULL, "shell detail" },
	{ "monitor.graph.bg", T_COLOR, "#1b2130ff", "color.surface_alt", NULL, "shell detail" },
	{ "monitor.graph.memory", T_COLOR, "#3fb27fff", "color.ok", NULL, "shell detail" },
	{ "monitor.graph.gpu", T_COLOR, "#d69a3fff", "color.warn", NULL, "shell detail" },
	{ "monitor.graph.network", T_COLOR, "#b23fa8ff", "color.accent", NULL, "shell detail" },
	{ "tasks.unresponsive.overlay", T_COLOR, "#40000055", "color.danger", NULL, "shell detail" },
	{ "tasks.panel.urgent.bg", T_COLOR, "#802020e0", "color.danger", NULL, "shell detail" },
	{ "bars.tile.accent", T_COLOR, "#8ab4ffff", "color.accent", NULL, "shell detail" },
	{ "bars.tile.fg_dim", T_COLOR, "#dfe6f290", "color.text_dim", NULL, "shell detail" },
	{ "bars.icon.fg", T_COLOR, "#ffffffff", "color.accent_text", NULL, "shell detail" },
	{ "bars.tray.active.bg", T_COLOR, "#3a2a1bff", "color.warn", NULL, "shell detail" },
	{ "bars.clock.fg", T_COLOR, "#ffffffff", "color.text", NULL, "shell detail" },
	{ "bars.info.fg", T_COLOR, "#dfe6f2d0", "color.text_dim", NULL, "shell detail" },
	{ "bars.notice.accent", T_COLOR, "#e0a030ff", "color.warn", NULL, "shell detail" },
	{ "status.seconds.fg", T_COLOR, "#dbe3ee99", "color.text_dim", NULL, "shell detail" },
	{ "status.date.fg", T_COLOR, "#cfd8e6c0", "color.text_dim", NULL, "shell detail" },
	{ "clock.body.fg", T_COLOR, "#cfd8e6b0", "color.text_dim", NULL, "app detail" },
	{ "clock.seconds.fg", T_COLOR, "#dbe3ee99", "color.text_dim", NULL, "app detail" },
	{ "clock.date.fg", T_COLOR, "#cfd8e6c0", "color.text_dim", NULL, "app detail" },
	{ "clock.meta.fg", T_COLOR, "#cfd8e690", "color.text_dim", NULL, "app detail" },
	{ "clock.weekend.fg", T_COLOR, "#f7768e90", "color.danger", NULL, "app detail" },
	{ "clock.button.hint", T_COLOR, "#cfd8e680", "color.text_dim", NULL, "app detail" },
	{ "clock.today.fg", T_COLOR, "#131823ff", "color.accent_text", NULL, "app detail" },
	{ "notify.body.fg", T_COLOR, "#cfd8e6c0", "color.text_dim", NULL, "app detail" },
	{ "notify.meta.fg", T_COLOR, "#cfd8e680", "color.text_dim", NULL, "app detail" },
	{ "tasks.urgent.fg", T_COLOR, "#eef2f8", "color.accent_text", NULL, "text on the unresponsive window strip" },
	{ "bars.icon.terminal", T_COLOR, "#3fb27f", "color.ok", NULL, "terminal fallback icon" },
	{ "bars.icon.directory", T_COLOR, "#4c8dea", "color.accent", NULL, "directory fallback icon" },
	{ "bars.icon.file", T_COLOR, "#8a9bb0", "color.text_disabled", NULL, "file fallback icon" },

	{ "notify.dismiss.fg", T_COLOR, "#cfd8e6c0", "notify.frame_button.fg", NULL, "notification app dismiss glyph" },

};
#define NSCHEMA (int)(sizeof(schema) / sizeof(schema[0]))

/* ---- the widget catalogue (widget_def.h): generated schema keys ---- */

const char *const widget_names[WK_COUNT] = { "panel", "title", "item", "button", "row", "tile", "toggle", "slider",
	"field", "badge", "notice", "tooltip", "separator", "scrollbar", "titlebar", "frame_button", "frame_border" };
const char *const wstate_names[W_STATES] = { "normal", "hover", "pressed", "active", "disabled", "focused" };
const char *const wprop_names[WP_COUNT] = { "bg", "fg", "fg_dim", "danger", "accent", "border", "border_width",
	"radius", "bevel", "light", "dark", "shadow", "shadow_color", "shadow_offset", "pad_x", "pad_y", "height",
	"text_size", "icon_size", "accent_height", "align", "image" };

/* each property: its type and the role it follows unless a widget says */
static const struct { enum ttype t; const char *role, *opts; } wprop_def[WP_COUNT] = {
	[WP_BG] = { T_PAINT, "color.surface_alt", NULL }, [WP_FG] = { T_COLOR, "color.text", NULL },
	[WP_FG_DIM] = { T_COLOR, "color.text_dim", NULL }, [WP_DANGER] = { T_COLOR, "color.danger", NULL },
	[WP_ACCENT] = { T_COLOR, "color.accent", NULL }, [WP_BORDER] = { T_COLOR, "color.border", NULL },
	[WP_BORDER_WIDTH] = { T_SIZE, "shape.border", NULL }, [WP_RADIUS] = { T_SIZE, "shape.radius", NULL },
	[WP_BEVEL] = { T_ENUM, "shape.bevel", "none|raised|sunken" }, [WP_LIGHT] = { T_COLOR, "color.light", NULL },
	[WP_DARK] = { T_COLOR, "color.dark", NULL }, [WP_SHADOW] = { T_ENUM, "shape.shadow", "none|hard|soft" },
	[WP_SHADOW_COLOR] = { T_COLOR, "color.shadow", NULL }, [WP_SHADOW_OFFSET] = { T_SIZE, "shape.shadow_offset", NULL },
	[WP_PAD_X] = { T_SIZE, "size.pad_x", NULL }, [WP_PAD_Y] = { T_SIZE, "size.pad_y", NULL },
	[WP_HEIGHT] = { T_SIZE, "size.row", NULL }, [WP_TEXT_SIZE] = { T_SIZE, "size.text", NULL },
	[WP_ICON_SIZE] = { T_SIZE, "size.icon", NULL }, [WP_ACCENT_HEIGHT] = { T_SIZE, NULL, NULL },
	[WP_ALIGN] = { T_ENUM, NULL, "left|centre|right" }, [WP_IMAGE] = { T_IMAGE, NULL, NULL },
};

/* the roles of the states: hover.bg follows color.hover, and so on; a
 * (state, property) not here follows the widget's normal key */
static const struct { enum wstate s; enum wprop p; const char *role; } state_roles[] = {
	{ W_HOVER, WP_BG, "color.hover" }, { W_PRESSED, WP_BG, "color.pressed" },
	{ W_ACTIVE, WP_BG, "color.accent" }, { W_ACTIVE, WP_FG, "color.accent_text" },
	{ W_DISABLED, WP_FG, "color.text_disabled" }, { W_FOCUSED, WP_BORDER, "color.accent" },
};

/* The catalogue: each widget's states and properties. A property alone
 * follows its role; "prop=@key" follows another key; "prop=value" is a
 * built-in value; "state.prop=..." is that state's own. */
static const struct { enum widget_kind w; const char *states, *props, *doc; } catalogue[] = {
	{ WK_PANEL, "", "bg=@color.surface fg border border_width radius bevel light dark shadow shadow_color "
		"shadow_offset pad_x pad_y accent accent_height=0 image", "a surface: menus, popups, Panorama's tiles, the bars" },
	{ WK_TITLE, "", "fg=@color.text_dim fg_dim text_size=@size.small pad_x pad_y align=left", "a panel's heading" },
	{ WK_ITEM, "hover pressed disabled", "bg=transparent fg danger radius pad_x pad_y height text_size image",
		"a menu entry; danger: Close, Kill" },
	{ WK_BUTTON, "hover pressed active disabled focused", "bg fg border border_width radius bevel light dark pad_x pad_y "
		"height text_size align=centre image", "a push button with a label" },
	{ WK_ROW, "hover pressed active", "bg=transparent fg fg_dim radius pad_x pad_y height text_size icon_size image",
		"a list row: icon, label, detail (files, apps, notes, results)" },
	{ WK_TILE, "hover pressed active", "bg=transparent fg radius pad_x pad_y icon_size=64 text_size=@size.small image",
		"an icon over a label (favourites)" },
	{ WK_TOGGLE, "hover pressed active disabled", "bg fg border border_width radius bevel light dark pad_x height "
		"text_size image", "a segmented choice; active: the chosen part" },
	{ WK_SLIDER, "hover pressed disabled", "bg fg=@color.text accent border border_width radius=4 height=8 image",
		"bg: the track, accent: the fill, fg: the knob" },
	{ WK_FIELD, "focused disabled", "bg fg fg_dim accent border border_width radius bevel light dark pad_x pad_y height "
		"text_size image", "a text entry; fg_dim: the placeholder, accent: the caret" },
	{ WK_BADGE, "", "bg=#000000b3 fg=@color.warn radius=99 pad_x=8 text_size=@size.small", "a small pill: counts, ages" },
	{ WK_NOTICE, "", "bg=@color.surface fg border border_width radius bevel light dark shadow shadow_color shadow_offset "
		"pad_x pad_y text_size image", "a short message that goes away" },
	{ WK_TOOLTIP, "", "bg=@color.surface fg border border_width radius pad_x=8 pad_y=4 text_size=@size.small",
		"a hint at the pointer" },
	{ WK_SEPARATOR, "", "fg=@color.border height=1 pad_x pad_y=4", "a line between groups; height: its thickness" },
	{ WK_SCROLLBAR, "hover pressed", "bg=transparent accent=@color.text_disabled height=8 radius=4 bevel light dark",
		"bg: the track, accent: the thumb, height: its width" },
	{ WK_TITLEBAR, "focused", "bg fg=@color.text_dim focused.bg=@color.surface focused.fg=@color.text height=30 "
		"text_size=@size.small pad_x align=left radius bevel light dark image",
		"a window frame's title bar; focused: the active window" },
	{ WK_FRAME_BUTTON, "hover pressed", "bg=transparent fg danger radius bevel light dark height=22 icon_size=14 image",
		"minimize / maximize / close; danger: close under the pointer" },
	{ WK_FRAME_BORDER, "focused", "border=@color.surface_alt border_width=1", "a window frame's edge; focused: the active window" },
};
#define NCAT (int)(sizeof(catalogue) / sizeof(catalogue[0]))

/* today's look, per component (only what differs from the widget's
 * roles); a theme that sets the role overrides these */
static const struct { const char *key, *value; } component_defaults[] = {
	{ "menu.panel.bg", "#1a1f2bf0" }, { "menu.panel.accent", "#7aa2f7" }, { "menu.panel.accent_height", "3" },
	{ "menu.panel.shadow", "hard" }, { "menu.panel.shadow_color", "#00000060" }, { "menu.panel.shadow_offset", "4" },
	{ "menu.title.fg", "#9aa5ce" }, { "menu.title.text_size", "17" },
	{ "menu.item.fg", "#e6e9f0" }, { "menu.item.hover.bg", "#2a3350" }, { "menu.item.disabled.fg", "#5a6070" },
	{ "menu.item.danger", "#f7768e" }, { "menu.item.text_size", "21" },
	{ "settings.panel.bg", "#131823" }, { "settings.panel.accent", "#8ab5ff" },
	{ "settings.title.fg", "#dbe3ee" }, { "settings.title.fg_dim", "#cfd8e680" },
	{ "settings.button.bg", "#1b2130" }, { "settings.button.fg", "#dfe6f2" },
	{ "settings.row.bg", "#1b2130" }, { "settings.row.fg", "#dfe6f2" }, { "settings.row.fg_dim", "#cfd8e6d0" },
	{ "search.panel.bg", "#131823f5" },
	{ "search.field.accent", "#8ab5ffff" },
	{ "search.field.bg", "transparent" },
	{ "search.field.fg", "#eef2f8ff" },
	{ "search.field.fg_dim", "#cfd8e670" },
	{ "search.row.active.bg", "#243049ff" },
	{ "search.row.fg", "#dfe6f2ff" },
	{ "search.row.fg_dim", "#cfd8e690" },
	{ "notify.panel.bg", "#131823ff" },
	{ "notify.panel.accent", "#8ab5ffff" },
	{ "notify.title.fg", "#dbe3eeff" },
	{ "notify.title.fg_dim", "#cfd8e680" },
	{ "notify.row.bg", "#1b2130ff" },
	{ "notify.row.fg", "#dfe6f2ff" },
	{ "notify.row.fg_dim", "#cfd8e6c0" },
	{ "notify.frame_button.fg", "#cfd8e6a0" },
	{ "notify.row.active.bg", "#3a2a1bff" },
	{ "monitor.panel.bg", "#131823ff" },
	{ "monitor.panel.accent", "#8ab5ffff" },
	{ "monitor.title.fg", "#dbe3eeff" },
	{ "monitor.row.fg", "#dfe6f2ff" },
	{ "monitor.row.fg_dim", "#cfd8e6b0" },
	{ "tasks.panel.bg", "#101420d0" },
	{ "tasks.panel.fg", "#eef2f8ff" },
	{ "tasks.button.active.bg", "#d04040ff" },
	{ "tasks.button.bg", "#303a50e0" },
	{ "tasks.button.fg", "#ffffffff" },
	{ "search.row.active.fg", "#dfe6f2ff" },
	{ "search.row.active.fg_dim", "#cfd8e690" },
	{ "notify.row.active.fg", "#dfe6f2ff" },
	{ "bars.tile.bg", "#1b2130ff" },
	{ "bars.tile.fg", "#dfe6f2ff" },
	{ "bars.row.bg", "#1b2130ff" },
	{ "bars.row.fg", "#dfe6f2ff" },
	{ "bars.slider.bg", "#2c3547ff" }, { "bars.slider.height", "0" }, { "bars.slider.radius", "0" },
	{ "bars.slider.border_width", "0" }, { "bars.slider.fg", "#00000000" },
	{ "bars.slider.accent", "#8ab5ffff" },
	{ "bars.toggle.active.bg", "#3d5f9eff" },
	{ "bars.button.active.bg", "#b2453fff" },
	{ "bars.notice.bg", "#302010f0" },
	{ "bars.notice.fg", "#f0f0f0ff" },
	{ "bars.panel.bg", "#101420e0" },
	{ "bars.title.fg", "#dfe6f280" },
	{ "bars.row.active.bg", "#23304aff" },
	{ "bars.row.fg_dim", "#dfe6f290" },
	{ "status.panel.bg", "#131823ff" },
	{ "status.title.fg", "#dbe3eeff" },
	{ "status.title.fg_dim", "#cfd8e690" },
	{ "help.panel.bg", "#131823ff" },
	{ "help.panel.accent", "#8ab5ffff" },
	{ "help.title.fg", "#dbe3eeff" },
	{ "help.row.fg_dim", "#cfd8e6d0" },
	{ "bars.toggle.bg", "#1b2130ff" },
	{ "bars.toggle.fg", "#dfe6f2ff" },
	{ "bars.toggle.active.fg", "#dfe6f2ff" },
	{ "bars.button.bg", "#1b2130ff" },
	{ "bars.button.fg", "#dfe6f2ff" },
	{ "bars.button.active.fg", "#dfe6f2ff" },
	{ "clock.panel.bg", "#131823ff" },
	{ "clock.title.fg", "#dbe3eeff" },
	{ "clock.panel.accent", "#8ab5ffff" },
	{ "clock.button.disabled.bg", "#171c28ff" },
	{ "clock.button.bg", "#1e2535ff" },
	{ "clock.button.disabled.border", "#3a4050ff" },
	{ "clock.button.disabled.fg", "#6a7080ff" },
	{ "help.title.fg_dim", "#cfd8e690" },
	{ "help.button.disabled.bg", "#171c28ff" },
	{ "help.button.disabled.fg", "#6a7080ff" },
	{ "notify.button.bg", "#23304aff" },
	{ "notify.frame_button.bg", "#23293aff" },
	{ "bars.row.active.fg", "#dfe6f2" }, { "bars.row.active.fg_dim", "#dfe6f290" },

};
#define NCDEF (int)(sizeof(component_defaults) / sizeof(component_defaults[0]))

#define MAXGEN 1400
static struct tok gschema[MAXGEN];
static char gkey[MAXGEN][64], gref[MAXGEN][64], gval[MAXGEN][32];
static int ngen;
static unsigned char gwidget[MAXGEN];   /* which catalogue entry, for the schema print */

static bool has_state(const char *states, enum wstate st) {
	char tmp[96], *save = NULL;
	snprintf(tmp, sizeof(tmp), "%s", states);
	for (char *w = strtok_r(tmp, " ", &save); w; w = strtok_r(NULL, " ", &save))
		if (!strcmp(w, wstate_names[st])) return true;
	return false;
}

static void gen_add(int ci, const char *key, enum wprop p, const char *spec, const char *fallback, const char *doc) {
	if (ngen >= MAXGEN) return;
	int i = ngen++;
	snprintf(gkey[i], sizeof(gkey[0]), "%s", key);
	gschema[i] = (struct tok){ gkey[i], wprop_def[p].t, NULL, NULL, wprop_def[p].opts, doc };
	gwidget[i] = (unsigned char)ci;
	if (spec && spec[0] == '@') {
		snprintf(gref[i], sizeof(gref[0]), "%s", spec + 1);
		gschema[i].fallback = gref[i];
	} else if (spec) {
		snprintf(gval[i], sizeof(gval[0]), "%s", spec);
		gschema[i].def = gval[i];
		if (fallback) { snprintf(gref[i], sizeof(gref[0]), "%s", fallback); gschema[i].fallback = gref[i]; }
	} else if (fallback) {
		snprintf(gref[i], sizeof(gref[0]), "%s", fallback);
		gschema[i].fallback = gref[i];
	}
}

/* "prop=spec" in a widget's list: the spec for (state, prop), or NULL */
static const char *spec_of(const char *props, const char *state, const char *prop, char *out, size_t n, bool *listed) {
	char tmp[600], *save = NULL, want[64];
	if (state) snprintf(want, sizeof(want), "%s.%s", state, prop);
	else snprintf(want, sizeof(want), "%s", prop);
	snprintf(tmp, sizeof(tmp), "%s", props);
	for (char *w = strtok_r(tmp, " ", &save); w; w = strtok_r(NULL, " ", &save)) {
		char *eq = strchr(w, '=');
		size_t len = eq ? (size_t)(eq - w) : strlen(w);
		if (len == strlen(want) && !strncmp(w, want, len)) {
			if (listed) *listed = true;
			if (!eq) return NULL;
			snprintf(out, n, "%s", eq + 1);
			return out;
		}
	}
	return NULL;
}

static void schema_init(void) {
	if (ngen) return;
	for (int ci = 0; ci < NCAT; ci++) {
		const char *wn = widget_names[catalogue[ci].w];
		for (int st = 0; st < W_STATES; st++) {
			if (st != W_NORMAL && !has_state(catalogue[ci].states, (enum wstate)st)) continue;
			for (int p = 0; p < WP_COUNT; p++) {
				char key[64], spec[64];
				bool listed = false;
				spec_of(catalogue[ci].props, NULL, wprop_names[p], spec, sizeof(spec), &listed);
				if (!listed) continue;   /* the widget has no such property */
				if (st == W_NORMAL) {
					snprintf(key, sizeof(key), "%s.%s", wn, wprop_names[p]);
					const char *sp = spec_of(catalogue[ci].props, NULL, wprop_names[p], spec, sizeof(spec), NULL);
					/* a plain value still yields to the role when the theme sets the role */
					/* a widget's own value is its design: only roles it follows move with the theme */
					gen_add(ci, key, (enum wprop)p, sp, sp ? NULL : wprop_def[p].role, "");
					if (!sp && !wprop_def[p].role) gschema[ngen - 1].def = "";
					continue;
				}
				snprintf(key, sizeof(key), "%s.%s.%s", wn, wstate_names[st], wprop_names[p]);
				char normal[64];
				snprintf(normal, sizeof(normal), "%s.%s", wn, wprop_names[p]);
				const char *sp = spec_of(catalogue[ci].props, wstate_names[st], wprop_names[p], spec, sizeof(spec), NULL);
				const char *role = NULL;
				for (size_t r = 0; r < sizeof(state_roles) / sizeof(state_roles[0]); r++)
					if ((int)state_roles[r].s == st && (int)state_roles[r].p == p) role = state_roles[r].role;
				if (sp) gen_add(ci, key, (enum wprop)p, sp, NULL, "");
				else if (role) { char at[66]; snprintf(at, sizeof(at), "@%s", role); gen_add(ci, key, (enum wprop)p, at, NULL, ""); }
				else gen_add(ci, key, (enum wprop)p, NULL, normal, "");
			}
		}
	}
}

static const struct tok *tok_static(const char *key) {
	for (int i = 0; i < NSCHEMA; i++) if (!strcmp(schema[i].key, key)) return &schema[i];
	return NULL;
}

static const struct tok *tok_gen(const char *key) {
	schema_init();
	for (int i = 0; i < ngen; i++) if (!strcmp(gkey[i], key)) return &gschema[i];
	return NULL;
}

/* "menu.item.hover.bg" -> "item.hover.bg" when "menu" is a component */
static const char *component_rest(const char *key) {
	const char *dot = strchr(key, '.');
	if (!dot) return NULL;
	char c[32];
	snprintf(c, sizeof(c), " %.*s ", (int)(dot - key), key);
	char all[160];
	snprintf(all, sizeof(all), " %s ", WCOMPONENTS);
	return strstr(all, c) && tok_gen(dot + 1) ? dot + 1 : NULL;
}

static const char *component_default(const char *key) {
	for (int i = 0; i < NCDEF; i++) if (!strcmp(component_defaults[i].key, key)) return component_defaults[i].value;
	return NULL;
}

/* Behaviour a theme may ask for (decision 2: "behaviour changes where
 * practical; a theme could request a behaviour we don't support yet").
 * now: what Panorama does today; supported: the values it can do. A key
 * not in this table is a wish too: reported, kept for the backlog. */
struct beh { const char *key, *values, *now, *supported, *doc; };
static const struct beh behaviours[] = {
	{ "focus", "click|hover", "click", "click", "which window gets the keys" },
	{ "window_open", "front|tile", "front", "front", "a new window: in front, or as a tile" },
	{ "minimize", "miniature|taskbar|hidden", "miniature", "miniature", "where a minimized window goes" },
	{ "edge_bars", "on|off", "on", "on", "the bars that slide in at the screen edges" },
	{ "mod_tap", "none|overview|start_menu|search", "none", "none|overview|start_menu|search", "the modifier key pressed alone (Win95: start menu; GNOME: activities)" },
	{ "title_double_click", "maximize|shade|minimize|none", "maximize", "maximize|minimize|none", "on a Panorama frame" },
	{ "taskbar_click_active", "minimize|front", "front", "minimize|front", "a click on the active window's taskbar button (a dock taskbar)" },
	{ "desktop_icons", "none|files", "none", "none|files", "icons on the desktop" },
	{ "corners", "on|off", "on", "on|off", "resting in a corner: top left the overview, top right power, bottom right the calendar, bottom left the start menu (or search)" },
	{ "clock_click", "app|calendar", "app", "app|calendar", "what a click on the clock opens" },
	{ "close_button", "close|minimize", "close", "close|minimize", "a Panorama frame's close button" },
	{ "layout", "auto|grid|free", "", "auto|grid|free", "the layout a theme starts in (\"\": the user's setting)" },
};
#define NBEH (int)(sizeof(behaviours) / sizeof(behaviours[0]))

/* Components and where they live today (skin). supported: the places
 * Panorama can put them now, "|" between them. */
struct comp { const char *name, *today, *supported, *doc; };
static const struct comp comps[] = {
	{ "files", "edge west top", "edge west top|none|in start_menu", "recent files and folders" },
	{ "running", "edge west bottom", "edge west bottom|in taskbar middle|in sidebar", "the running apps" },
	{ "favourites", "edge south", "edge south|in start_menu|in sidebar", "launchers" },
	{ "system", "edge east", "edge east|in start_menu|in topbar right", "quick settings, power" },
	{ "tray", "edge east", "edge east|in taskbar right", "status icons of apps" },
	{ "clock", "app", "app|in taskbar right|in topbar middle", "panorama-clock" },
	{ "help", "app", "app", "panorama-help" },
	{ "notifications", "app", "app|in clock", "panorama-notify" },
	{ "search", "popup centre", "popup centre", "MOD+Space" },
	{ "window_menu", "popup pointer", "popup pointer", "right click on a tile" },
	{ "monitor", "tile", "tile", "the task monitor tile" },
	{ "settings", "tile", "tile", "the settings tile" },
	{ "taskbar", "none", "none|dock south|dock north", "a strip with start, running, tray, clock (Win95)" },
	{ "topbar", "none", "none|dock north|dock south", "a strip on top (GNOME)" },
	{ "sidebar", "none", "none|dock west|dock east", "an always-shown launcher (Ubuntu's dock)" },
	{ "activities", "none", "none|in topbar left", "the overview button (GNOME)" },
	{ "start_menu", "none", "none|popup south left", "favourites, files, power in one menu" },
};
#define NCOMP (int)(sizeof(comps) / sizeof(comps[0]))

/* ---- what the loaded theme says ---- */

#define MAXE 1024
#define MAXLAYER 6
struct entry {
	char key[96];
	char val[512];
	bool list;       /* val: items, one per line */
	int layer, line;
};
static struct entry E[MAXE];
static int nE;
static char layer_dir[MAXLAYER][PATH_MAX];
static char layer_file[MAXLAYER][PATH_MAX];
static int nlayer;
static char cur_name[64] = "panorama";
static unsigned gen = 1;

#define MAXISSUE 128
static struct { int level; char text[240]; } issues[MAXISSUE];
static int nissue, nwish;

static void issue(int level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void issue(int level, const char *fmt, ...) {
	if (level == THEME_WISH) nwish++;
	if (nissue >= MAXISSUE) return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(issues[nissue].text, sizeof(issues[0].text), fmt, ap);
	va_end(ap);
	issues[nissue++].level = level;
}

int theme_issues(theme_issue_fn fn, void *data) {
	for (int i = 0; i < nissue; i++) fn(issues[i].level, issues[i].text, data);
	return nissue;
}
int theme_wish_count(void) { return nwish; }
const char *theme_name(void) { return cur_name; }
const char *theme_dir(void) { return nlayer ? layer_dir[nlayer - 1] : ""; }
unsigned theme_generation(void) { return gen; }
int theme_source_count(void) { return nlayer; }
const char *theme_source(int i) { return i >= 0 && i < nlayer ? layer_dir[i] : NULL; }

static const struct tok *tok_static(const char *key);
static const struct tok *tok_gen(const char *key);
static const char *component_rest(const char *key);

/* a key's schema entry; a component key (menu.item.fg) has its widget's */
static const struct tok *tok_of(const char *key) {
	const struct tok *t = tok_static(key);
	if (!t) t = tok_gen(key);
	if (!t) { const char *rest = component_rest(key); if (rest) t = tok_gen(rest); }
	return t;
}

static const struct entry *entry_of(const char *key) {
	for (int i = nE - 1; i >= 0; i--) if (!strcmp(E[i].key, key)) return &E[i];
	return NULL;
}

/* ---- the YAML subset ---- */

static void norm_key(char *k) {
	for (char *p = k; *p; p++) {
		*p = (char)tolower((unsigned char)*p);
		if (*p == '-' || *p == ' ') *p = '_';
	}
	/* spellings */
	static const char *const alias[][2] = { { "behavior", "behaviour" }, { "colour", "color" }, { "colors", "color" },
		{ "colours", "color" }, { "favorites", "favourites" }, { "center", "centre" } };
	char out[96] = "";
	char *save = NULL, tmp[96];
	snprintf(tmp, sizeof(tmp), "%s", k);
	for (char *part = strtok_r(tmp, ".", &save); part; part = strtok_r(NULL, ".", &save)) {
		for (size_t a = 0; a < sizeof(alias) / sizeof(alias[0]); a++)
			if (!strcmp(part, alias[a][0])) part = (char *)alias[a][1];
		if (*out) strncat(out, ".", sizeof(out) - strlen(out) - 1);
		strncat(out, part, sizeof(out) - strlen(out) - 1);
	}
	snprintf(k, 96, "%s", out);
}

static char *trim(char *s) {
	while (isspace((unsigned char)*s)) s++;
	for (char *e = s + strlen(s); e > s && isspace((unsigned char)e[-1]); ) *--e = 0;
	return s;
}

static void unquote(char *s) {
	size_t n = strlen(s);
	if (n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1] == s[0]) {
		memmove(s, s + 1, n - 2);
		s[n - 2] = 0;
	}
}

static int cur_layer, cur_line;

static void set(const char *key, const char *val, bool list) {
	if (nE >= MAXE) { issue(THEME_ERROR, "too many values (more than %d)", MAXE); return; }
	struct entry *e = &E[nE++];
	snprintf(e->key, sizeof(e->key), "%s", key);
	norm_key(e->key);
	snprintf(e->val, sizeof(e->val), "%s", val);
	e->list = list;
	e->layer = cur_layer;
	e->line = cur_line;
}

/* split a flow collection's inside at top-level commas */
static int split_flow(char *s, char **parts, int max) {
	int n = 0, depth = 0;
	char q = 0, *start = s;
	for (char *p = s; ; p++) {
		if (q) { if (*p == q) q = 0; else if (!*p) break; continue; }
		if (*p == '"' || *p == '\'') q = *p;
		else if (*p == '[' || *p == '{') depth++;
		else if (*p == ']' || *p == '}') depth--;
		else if ((*p == ',' && depth == 0) || !*p) {
			bool end = !*p;
			*p = 0;
			char *t = trim(start);
			if (*t && n < max) parts[n++] = t;
			if (end) break;
			start = p + 1;
		}
	}
	return n;
}

static void set_value(const char *key, char *v);

static void set_flow_list(const char *key, char *inner) {
	char *parts[64], out[512] = "";
	int n = split_flow(inner, parts, 64);
	for (int i = 0; i < n; i++) {
		if (parts[i][0] == '[' || parts[i][0] == '{') {
			issue(THEME_ERROR, "line %d: %s: lists in lists are not supported", cur_line, key);
			continue;
		}
		unquote(parts[i]);
		if (i) strncat(out, "\n", sizeof(out) - strlen(out) - 1);
		strncat(out, parts[i], sizeof(out) - strlen(out) - 1);
	}
	set(key, out, true);
}

static void set_value(const char *key, char *v) {
	v = trim(v);
	size_t n = strlen(v);
	if (v[0] == '[' && n && v[n - 1] == ']') {
		v[n - 1] = 0;
		set_flow_list(key, v + 1);
	} else if (v[0] == '{' && n && v[n - 1] == '}') {
		v[n - 1] = 0;
		char *parts[64];
		int m = split_flow(v + 1, parts, 64);
		for (int i = 0; i < m; i++) {
			char *c = strstr(parts[i], ": ");
			if (!c && parts[i][strlen(parts[i]) - 1] == ':') c = parts[i] + strlen(parts[i]) - 1;
			if (!c) { issue(THEME_ERROR, "line %d: %s: \"%s\" is not key: value", cur_line, key, parts[i]); continue; }
			*c = 0;
			char k[96], *kk = trim(parts[i]);
			unquote(kk);
			snprintf(k, sizeof(k), "%s.%s", key, kk);
			set_value(k, c + 1);
		}
	} else if (v[0] == '|' || v[0] == '>') {
		issue(THEME_ERROR, "line %d: %s: block text (| or >) is not supported", cur_line, key);
	} else if (v[0] == '&' || v[0] == '*') {
		issue(THEME_ERROR, "line %d: %s: anchors and aliases are not supported", cur_line, key);
	} else {
		unquote(v);
		set(key, v, false);
	}
}

static bool is_hex_colour(const char *p) {
	if (*p != '#') return false;
	int n = 0;
	while (isxdigit((unsigned char)p[1 + n])) n++;
	return (n == 3 || n == 4 || n == 6 || n == 8) && (!p[1 + n] || isspace((unsigned char)p[1 + n]) || p[1 + n] == ',' || p[1 + n] == ']');
}

/* cut a comment: '#' at the start or after a space, outside quotes. A
 * colour written without quotes (color: #fff) is kept, with a hint. */
static void strip_comment(char *s) {
	char q = 0;
	for (char *p = s; *p; p++) {
		if (q) { if (*p == q) q = 0; continue; }
		if (*p == '"' || *p == '\'') { q = *p; continue; }
		if (*p == '#' && (p == s || isspace((unsigned char)p[-1]))) {
			char *b = p;
			while (b > s && isspace((unsigned char)b[-1])) b--;
			if (b > s && (b[-1] == ':' || b[-1] == '[' || b[-1] == ',' || b[-1] == '-') && is_hex_colour(p)) {
				static int hinted;
				if (!hinted++) issue(THEME_INFO, "line %d: colours without quotes work here; other YAML tools read them as comments: write \"%.9s\"", cur_line, p);
				while (*p && !isspace((unsigned char)*p) && *p != ',' && *p != ']') p++;
				if (!*p) return;
				continue;
			}
			*p = 0;
			return;
		}
	}
}

static bool parse_file(const char *path, char *inherit, size_t inn) {
	FILE *f = fopen(path, "r");
	if (!f) return false;
	struct { int indent; char key[96]; bool empty; } st[16];
	int depth = 0;
	char line[1024];
	char list_key[96] = "", list_val[512] = "";
	int list_indent = -1;
	cur_line = 0;
	inherit[0] = 0;
#define FLUSH_LIST() do { if (list_key[0]) { set(list_key, list_val, true); list_key[0] = 0; list_val[0] = 0; } } while (0)
	while (fgets(line, sizeof(line), f)) {
		cur_line++;
		line[strcspn(line, "\r\n")] = 0;
		if (strchr(line, '\t') && strspn(line, " \t") > strspn(line, " ")) {
			issue(THEME_ERROR, "line %d: tabs for indent (YAML wants spaces)", cur_line);
			continue;
		}
		strip_comment(line);
		int indent = (int)strspn(line, " ");
		char *s = trim(line);
		if (!*s || !strcmp(s, "---")) continue;
		if (s[0] == '-' && (s[1] == ' ' || !s[1])) {
			/* a block list item, under the last open key */
			while (depth > 0 && indent < st[depth - 1].indent) depth--;
			if (!depth || !st[depth - 1].empty) { issue(THEME_ERROR, "line %d: a list item without a key", cur_line); continue; }
			char *it = trim(s + 1);
			if (strstr(it, ": ") || it[0] == '{' || it[0] == '[') {
				issue(THEME_ERROR, "line %d: lists of maps are not supported", cur_line);
				continue;
			}
			if (strcmp(list_key, st[depth - 1].key)) {
				FLUSH_LIST();
				snprintf(list_key, sizeof(list_key), "%s", st[depth - 1].key);
				list_indent = indent;
			}
			unquote(it);
			if (list_val[0]) strncat(list_val, "\n", sizeof(list_val) - strlen(list_val) - 1);
			strncat(list_val, it, sizeof(list_val) - strlen(list_val) - 1);
			continue;
		}
		if (list_key[0] && indent <= list_indent) FLUSH_LIST();
		char *colon = NULL;
		{   /* the first ": " (or a trailing ':') outside quotes */
			char q = 0;
			for (char *p = s; *p; p++) {
				if (q) { if (*p == q) q = 0; continue; }
				if (*p == '"' || *p == '\'') { q = *p; continue; }
				if (*p == ':' && (p[1] == ' ' || !p[1])) { colon = p; break; }
			}
		}
		if (!colon) { issue(THEME_ERROR, "line %d: \"%s\" is not key: value", cur_line, s); continue; }
		*colon = 0;
		char *k = trim(s), *v = trim(colon + 1);
		unquote(k);
		while (depth > 0 && indent <= st[depth - 1].indent) depth--;
		/* a key that was opened but got nothing under it is empty */
		char full[96];
		if (depth) snprintf(full, sizeof(full), "%s.%s", st[depth - 1].key, k);
		else snprintf(full, sizeof(full), "%s", k);
		norm_key(full);
		if (depth) st[depth - 1].empty = false;
		if (!*v) {
			if (depth >= 16) { issue(THEME_ERROR, "line %d: nested too deep", cur_line); continue; }
			st[depth].indent = indent;
			snprintf(st[depth].key, sizeof(st[depth].key), "%s", full);
			st[depth].empty = true;
			depth++;
			continue;
		}
		if (!strcmp(full, "inherit")) {
			unquote(v);
			snprintf(inherit, inn, "%s", v);
		}
		set_value(full, v);
	}
	FLUSH_LIST();
#undef FLUSH_LIST
	fclose(f);
	return true;
}

/* ---- finding a theme ---- */

static bool dir_has_theme(const char *dir, char *file, size_t n) {
	snprintf(file, n, "%s/theme.yaml", dir);
	if (access(file, R_OK) == 0) return true;
	snprintf(file, n, "%s/theme.yml", dir);
	return access(file, R_OK) == 0;
}

static bool find_theme(const char *name, char *dir, size_t n, char *file, size_t fn) {
	if (strchr(name, '/')) {
		snprintf(dir, n, "%s", name);
		return dir_has_theme(dir, file, fn);
	}
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	char exe[PATH_MAX];
	ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	exe[len > 0 ? len : 0] = 0;
	char *sl = strrchr(exe, '/');
	if (sl) *sl = 0;
	char cands[4][PATH_MAX];
	int nc = 0;
	if (xdg && *xdg) snprintf(cands[nc++], PATH_MAX, "%s/panorama/themes/%s", xdg, name);
	else if (home) snprintf(cands[nc++], PATH_MAX, "%s/.config/panorama/themes/%s", home, name);
	if (getenv("PANORAMA_THEMES")) snprintf(cands[nc++], PATH_MAX, "%s/%s", getenv("PANORAMA_THEMES"), name);
	if (exe[0]) snprintf(cands[nc++], PATH_MAX, "%s/themes/%s", exe, name);
#ifdef PANO_THEMES_SRC
	snprintf(cands[nc++], PATH_MAX, "%s/%s", PANO_THEMES_SRC, name);
#endif
	for (int i = 0; i < nc; i++) {
		if (dir_has_theme(cands[i], file, fn)) { snprintf(dir, n, "%s", cands[i]); return true; }
	}
	return false;
}

/* ---- values ---- */

static bool parse_colour(const char *s, uint32_t *out);

bool theme_list_color(const char *key, int i, uint32_t *out) {
	char buf[64];
	const char *v = theme_list_item(key, i, buf, sizeof(buf));
	return v && parse_colour(v, out);
}

static bool parse_colour(const char *s, uint32_t *out) {
	while (isspace((unsigned char)*s)) s++;
	if (!strcasecmp(s, "transparent") || !strcasecmp(s, "none")) { *out = 0; return true; }
	if (*s != '#') return false;
	char hex[9] = "";
	int n = 0;
	for (const char *p = s + 1; isxdigit((unsigned char)*p) && n < 8; p++) hex[n++] = *p;
	const char *rest = s + 1 + n;
	unsigned long v = strtoul(hex, NULL, 16);
	uint32_t r, g, b, a = 255;
	if (n == 3 || n == 4) {
		r = ((v >> (n == 4 ? 12 : 8)) & 15) * 17; g = ((v >> (n == 4 ? 8 : 4)) & 15) * 17;
		b = ((v >> (n == 4 ? 4 : 0)) & 15) * 17; if (n == 4) a = (v & 15) * 17;
	} else if (n == 6 || n == 8) {
		r = (v >> (n == 8 ? 24 : 16)) & 255; g = (v >> (n == 8 ? 16 : 8)) & 255;
		b = (v >> (n == 8 ? 8 : 0)) & 255; if (n == 8) a = v & 255;
	} else return false;
	/* "#rrggbb 70%": an alpha */
	while (isspace((unsigned char)*rest)) rest++;
	if (*rest) {
		char *end;
		double pct = strtod(rest, &end);
		if (*end != '%' || end[1]) return false;
		a = (uint32_t)lround(fmax(0, fmin(100, pct)) * 2.55);
	}
	*out = a << 24 | r << 16 | g << 8 | b;
	return true;
}

static bool parse_num(const char *s, double *out) {
	char *end;
	double v = strtod(s, &end);
	while (isspace((unsigned char)*end)) end++;
	if (end == s || (*end && strcmp(end, "px"))) return false;
	*out = v;
	return true;
}

static bool in_opts(const char *opts, const char *v) {
	size_t n = strlen(v);
	for (const char *p = opts; p && *p; ) {
		const char *bar = strchr(p, '|');
		size_t len = bar ? (size_t)(bar - p) : strlen(p);
		if (len == n && !strncmp(p, v, n)) return true;
		p = bar ? bar + 1 : NULL;
	}
	return false;
}

/* the theme set this key itself (or a part of it, for a paint) */
static const struct entry *own(const char *key) {
	const struct entry *e = entry_of(key);
	if (e) return e;
	char k[128];
	snprintf(k, sizeof(k), "%s.gradient", key);
	if ((e = entry_of(k))) return e;
	snprintf(k, sizeof(k), "%s.image", key);
	return entry_of(k);
}

/* does the theme decide this key: itself, or a key it follows */
static bool themed(const char *key, int depth) {
	if (depth > 12) return false;
	if (own(key)) return true;
	const char *rest = tok_static(key) ? NULL : component_rest(key);
	if (rest) return themed(rest, depth + 1);
	const struct tok *t = tok_of(key);
	return t && t->fallback && themed(t->fallback, depth + 1);
}

/* A key's value: the theme's own; for a component key, today's value
 * unless the theme set the widget's key or a role it follows; then a
 * role the theme set; the built-in value; the role's built-in. src: the
 * key that gave it (a paint looks for its parts there). */
static const char *resolve(const char *key, int *layer, char *src, int depth) {
	if (depth > 12) return NULL;
	const struct entry *e = own(key);
	if (e) {
		if (layer) *layer = e->layer;
		if (src) snprintf(src, 96, "%s", key);
		return e->val;
	}
	const char *rest = tok_static(key) ? NULL : component_rest(key);
	if (rest) {
		const char *d = component_default(key);
		/* today's value for this place, until the theme sets the widget's
		 * key, a key it follows, or the property's role (bg: color.surface_alt) */
		const char *prop = strrchr(key, '.') + 1, *prole = NULL;
		for (int i = 0; i < WP_COUNT; i++) if (!strcmp(wprop_names[i], prop)) prole = wprop_def[i].role;
		if (d && !themed(rest, 0) && !(prole && themed(prole, 0))) {
			if (layer) *layer = -1;
			if (src) snprintf(src, 96, "%s", key);
			return d;
		}
		/* a state the place says nothing about: the place's normal value
		 * (menu.item.hover.fg -> menu.item.fg), unless the theme set the
		 * widget's state key itself */
		const char *d1 = strchr(rest, '.'), *d2 = d1 ? strchr(d1 + 1, '.') : NULL;
		if (d2 && !d && !themed(rest, 0)) {
			char normal[96];
			snprintf(normal, sizeof(normal), "%.*s.%.*s%s", (int)(rest - key - 1), key, (int)(d1 - rest), rest, d2);
			const struct tok *nt = tok_of(normal);
			if (nt) return resolve(normal, layer, src, depth + 1);
		}
		return resolve(rest, layer, src, depth + 1);
	}
	const struct tok *t = tok_of(key);
	if (!t) return NULL;
	if (t->fallback && themed(t->fallback, 0)) return resolve(t->fallback, layer, src, depth + 1);
	if (t->def) {
		if (layer) *layer = -1;
		if (src) snprintf(src, 96, "%s", key);
		return t->def;
	}
	return t->fallback ? resolve(t->fallback, layer, src, depth + 1) : NULL;
}

static const char *raw(const char *key, int *layer) { return resolve(key, layer, NULL, 0); }

bool theme_known(const char *key) { return tok_of(key) != NULL; }
bool theme_has(const char *key) { return themed(key, 0); }

/* a small cache on the key's text: drawing asks every frame */
#define CACHE 1024
static struct { char key[64]; unsigned gen; double v; } cache[CACHE];
static int cache_at(const char *key) {
	uint32_t h = 2166136261u;
	for (const char *p = key; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
	return (int)(h % CACHE);
}
static bool cached(int c, const char *key) { return cache[c].gen == gen && !strcmp(cache[c].key, key); }
static void cache_put(int c, const char *key, double v) {
	snprintf(cache[c].key, sizeof(cache[c].key), "%s", key);
	cache[c].gen = gen;
	cache[c].v = v;
}

static void unknown_key(const char *key) {
	static char told[32][64];
	static int nt;
	for (int i = 0; i < nt; i++) if (!strcmp(told[i], key)) return;
	if (nt < 32) snprintf(told[nt++], 64, "%s", key);
	fprintf(stderr, "theme: \"%s\" is not in the schema (a bug in Panorama)\n", key);
}

uint32_t theme_color(const char *key) {
	int c = cache_at(key);
	if (cached(c, key)) return (uint32_t)cache[c].v;
	const char *r = raw(key, NULL);
	uint32_t v = 0xffff00ff;   /* loud magenta: missing */
	const struct tok *t = tok_of(key);
	if (t && t->t == T_PAINT) {   /* a paint as a colour: its first colour */
		struct theme_paint p = theme_paint(key);
		v = p.kind == PAINT_IMAGE ? theme_color("color.surface") : p.a;
	} else if (!r) unknown_key(key);
	else if (!parse_colour(r, &v)) {
		/* a gradient or image where a colour is wanted: its first colour */
		char first[64];
		snprintf(first, sizeof(first), "%s", r);
		first[strcspn(first, "\n")] = 0;
		if (!parse_colour(first, &v)) v = 0xffff00ff;
	}
	cache_put(c, key, v);
	return v;
}

double theme_num(const char *key) {
	int c = cache_at(key);
	if (cached(c, key)) return cache[c].v;
	const char *r = raw(key, NULL);
	double v = 0;
	if (!r) unknown_key(key);
	else parse_num(r, &v);
	cache_put(c, key, v);
	return v;
}

double theme_size(const char *key) { return theme_num(key); }

const char *theme_str(const char *key) {
	const char *r = raw(key, NULL);
	if (!r) { unknown_key(key); return ""; }
	return r;
}

bool theme_is(const char *key, const char *value) { return !strcmp(theme_str(key), value); }

static const char *list_raw(const char *key, char *tmp, size_t n) {
	const char *r = theme_str(key);
	/* a plain "a, b, c" counts as a list too */
	snprintf(tmp, n, "%s", r);
	if (!strchr(tmp, '\n')) for (char *p = tmp; *p; p++) if (*p == ',') *p = '\n';
	return tmp;
}

int theme_list_count(const char *key) {
	char tmp[512];
	const char *r = list_raw(key, tmp, sizeof(tmp));
	char *t = trim((char *)r);
	if (!*t) return 0;
	int n = 1;
	for (; *t; t++) if (*t == '\n') n++;
	return n;
}

const char *theme_list_item(const char *key, int i, char *buf, int n) {
	char tmp[512];
	char *p = (char *)list_raw(key, tmp, sizeof(tmp));
	for (int k = 0; k < i && p; k++) { p = strchr(p, '\n'); if (p) p++; }
	if (!p) { buf[0] = 0; return buf; }
	snprintf(buf, (size_t)n, "%.*s", (int)strcspn(p, "\n"), p);
	char *t = trim(buf);
	memmove(buf, t, strlen(t) + 1);
	return buf;
}

static void image_path(const char *v, int layer, char *out, size_t n) {
	if (v[0] == '/' || layer < 0) snprintf(out, n, "%s", v);
	else snprintf(out, n, "%s/%s", layer_dir[layer], v);
}

struct theme_paint theme_paint(const char *key) {
	struct theme_paint p = { PAINT_SOLID, 0xffff00ff, 0, false, "" };
	int layer;
	char src[96] = "";
	const char *r = resolve(key, &layer, src, 0);
	if (!r) { unknown_key(key); return p; }
	/* { gradient: [a, b], direction: vertical } / { image: file.png }, on the key that gave it */
	char k2[128];
	snprintf(k2, sizeof(k2), "%s.gradient", src);
	const struct entry *g = entry_of(k2);
	snprintf(k2, sizeof(k2), "%s.image", src);
	const struct entry *im = entry_of(k2);
	snprintf(k2, sizeof(k2), "%s.direction", src);
	const struct entry *dir = entry_of(k2);
	const struct entry *e = entry_of(src);
	if (im) {
		p.kind = PAINT_IMAGE;
		image_path(im->val, im->layer, p.image, sizeof(p.image));
		return p;
	}
	const char *v = g ? g->val : r;
	if ((g || (e && e->list)) && strchr(v, '\n')) {
		char a[64], b[64];
		snprintf(a, sizeof(a), "%.*s", (int)strcspn(v, "\n"), v);
		snprintf(b, sizeof(b), "%s", strchr(v, '\n') + 1);
		b[strcspn(b, "\n")] = 0;
		if (parse_colour(a, &p.a) && parse_colour(b, &p.b)) {
			p.kind = PAINT_GRADIENT;
			p.vertical = dir && !strcmp(dir->val, "vertical");
		}
		return p;
	}
	if (parse_colour(v, &p.a)) return p;
	p.kind = PAINT_IMAGE;
	image_path(v, layer, p.image, sizeof(p.image));
	return p;
}

/* a folder <data dir>/<sub>/<name>[/<inside>] in the user's or the system's data */
static bool data_has(const char *sub, const char *legacy, const char *name, const char *inside) {
	if (!name || !*name || strchr(name, '/') || name[0] == '.') return false;
	char n2[128];
	snprintf(n2, sizeof(n2), "%.*s", (int)strcspn(name, ":"), name);   /* Name:variant */
	char p[PATH_MAX];
	const char *home = getenv("HOME"), *xdh = getenv("XDG_DATA_HOME"), *xdd = getenv("XDG_DATA_DIRS");
	if (xdh && *xdh) snprintf(p, sizeof(p), "%s/%s/%s/%s", xdh, sub, n2, inside);
	else snprintf(p, sizeof(p), "%s/.local/share/%s/%s/%s", home ? home : "", sub, n2, inside);
	if (!access(p, R_OK)) return true;
	if (home) { snprintf(p, sizeof(p), "%s/%s/%s/%s", home, legacy, n2, inside); if (!access(p, R_OK)) return true; }
	char dd[1024];
	snprintf(dd, sizeof(dd), "%s", xdd && *xdd ? xdd : "/usr/local/share:/usr/share");
	char *save = NULL;
	for (char *s = strtok_r(dd, ":", &save); s; s = strtok_r(NULL, ":", &save)) {
		snprintf(p, sizeof(p), "%s/%s/%s/%s", s, sub, n2, inside);
		if (!access(p, R_OK)) return true;
	}
	return false;
}
bool theme_gtk_installed(const char *name) { return data_has("themes", ".themes", name, ""); }
bool theme_cursor_installed(const char *name) { return data_has("icons", ".icons", name, "cursors"); }
bool theme_icons_installed(const char *name) { return data_has("icons", ".icons", name, "index.theme"); }

const char *theme_image(const char *key, char *buf, size_t n) {
	int layer;
	char src[96] = "";
	const char *r = resolve(key, &layer, src, 0);
	if (!r || !*r) { if (n) buf[0] = 0; return buf; }
	image_path(r, layer, buf, n);
	return buf;
}

/* ---- behaviour and places ---- */

static const struct beh *beh_of(const char *key) {
	for (int i = 0; i < NBEH; i++) if (!strcmp(behaviours[i].key, key)) return &behaviours[i];
	return NULL;
}

const char *theme_behaviour(const char *key) {
	const struct beh *b = beh_of(key);
	if (!b) return "";
	char k[96];
	snprintf(k, sizeof(k), "behaviour.%s", key);
	const struct entry *e = entry_of(k);
	if (e && in_opts(b->supported, e->val)) return e->val;
	return b->now;
}

static const struct comp *comp_of(const char *name) {
	for (int i = 0; i < NCOMP; i++) if (!strcmp(comps[i].name, name)) return &comps[i];
	return NULL;
}

static bool parse_place(const char *s, struct place *p) {
	memset(p, 0, sizeof(*p));
	char tmp[128], *save = NULL;
	snprintf(tmp, sizeof(tmp), "%s", s);
	static const char *const conts[] = { "edge", "dock", "popup", "tile", "app", "none" };
	static const char *const sides[] = { "", "north", "south", "east", "west", "centre" };
	char *w = strtok_r(tmp, " ", &save);
	if (!w) return false;
	if (!strcmp(w, "in")) {   /* in <host> [part] */
		char *h = strtok_r(NULL, " ", &save);
		if (!h) return false;
		p->container = CONT_NONE;
		snprintf(p->host, sizeof(p->host), "%s", h);
		char *part = strtok_r(NULL, " ", &save);
		if (part) snprintf(p->part, sizeof(p->part), "%s", part);
		return true;
	}
	int c = -1;
	for (int i = 0; i < 6; i++) if (!strcmp(w, conts[i])) c = i;
	if (c < 0) return false;
	p->container = (enum container)c;
	while ((w = strtok_r(NULL, " ", &save))) {
		bool done = false;
		for (int i = 1; i < 6; i++) if (!strcmp(w, sides[i])) { p->side = (enum side)i; done = true; }
		if (done) continue;
		char *end;
		double v = strtod(w, &end);
		if (end != w && !*end) { p->size = v; continue; }
		if (!strcmp(w, "top") || !strcmp(w, "bottom") || !strcmp(w, "left") || !strcmp(w, "right") ||
				!strcmp(w, "middle") || !strcmp(w, "pointer")) {
			snprintf(p->part, sizeof(p->part), "%s", w);
			continue;
		}
		return false;
	}
	return true;
}

/* the same place, written differently? compare what they mean */
static bool same_place(const char *a, const char *b) {
	struct place x, y;
	if (!parse_place(a, &x) || !parse_place(b, &y)) return false;
	return x.container == y.container && x.side == y.side && !strcmp(x.part, y.part) &&
		!strcmp(x.host, y.host) && (x.size == y.size || !x.size || !y.size);
}

static bool place_supported(const struct comp *c, const char *v) {
	char tmp[256], *save = NULL;
	snprintf(tmp, sizeof(tmp), "%s", c->supported);
	for (char *s = strtok_r(tmp, "|", &save); s; s = strtok_r(NULL, "|", &save))
		if (same_place(s, v)) return true;
	return false;
}

struct place theme_place(const char *component) {
	struct place p;
	const struct comp *c = comp_of(component);
	if (!c) { memset(&p, 0, sizeof(p)); p.container = CONT_NONE; return p; }
	char k[96];
	snprintf(k, sizeof(k), "skin.%s", component);
	const struct entry *e = entry_of(k);
	if (e && place_supported(c, e->val) && parse_place(e->val, &p)) return p;
	parse_place(c->today, &p);
	return p;
}

/* ---- checking a loaded theme ---- */

static double lum(uint32_t c) {
	double ch[3] = { ((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0 };
	for (int i = 0; i < 3; i++) ch[i] = ch[i] <= 0.03928 ? ch[i] / 12.92 : pow((ch[i] + 0.055) / 1.055, 2.4);
	return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
}

double theme_contrast(uint32_t fg, uint32_t bg) {
	/* fg over bg with its alpha */
	double a = (fg >> 24) / 255.0;
	uint32_t m = 0xff000000;
	for (int s = 0; s < 24; s += 8)
		m |= (uint32_t)lround(((fg >> s) & 255) * a + ((bg >> s) & 255) * (1 - a)) << s;
	double l1 = lum(m), l2 = lum(bg);
	return (fmax(l1, l2) + 0.05) / (fmin(l1, l2) + 0.05);
}

static void check_entry(const struct entry *e) {
	const char *k = e->key;
	if (!strncmp(k, "x.", 2) || !strncmp(k, "meta.", 5)) return;   /* free notes */
	if (!strncmp(k, "behaviour.", 10)) {
		const struct beh *b = beh_of(k + 10);
		if (!b) issue(THEME_WISH, "%s: %s: Panorama has no such behaviour yet", k, e->val);
		else if (!in_opts(b->values, e->val)) issue(THEME_ERROR, "line %d: %s: \"%s\" is not one of %s", e->line, k, e->val, b->values);
		else if (!in_opts(b->supported, e->val))
			issue(THEME_WISH, "%s: %s: not supported yet (Panorama does: %s)", k, e->val, b->now);
		return;
	}
	if (!strncmp(k, "skin.", 5)) {
		const struct comp *c = comp_of(k + 5);
		struct place p;
		if (!c) issue(THEME_WISH, "%s: %s: Panorama has no such component yet", k, e->val);
		else if (!parse_place(e->val, &p))
			issue(THEME_ERROR, "line %d: %s: \"%s\" is not a place (container [side] [part] [size], or in <host> [part])", e->line, k, e->val);
		else if (!place_supported(c, e->val))
			issue(THEME_WISH, "%s: %s: not supported yet (today: %s)", k, e->val, c->today);
		return;
	}
	const struct tok *t = tok_of(k);
	if (!t) {
		/* the parts of a paint: <key>.gradient / .image / .direction */
		char base[96];
		snprintf(base, sizeof(base), "%s", k);
		char *dot = strrchr(base, '.');
		if (dot && (!strcmp(dot, ".gradient") || !strcmp(dot, ".image") || !strcmp(dot, ".direction"))) {
			*dot = 0;
			const struct tok *bt = tok_of(base);
			if (bt && bt->t == T_PAINT) return;
		}
		issue(THEME_WARN, "line %d: unknown key \"%s\" (a typo, or a state the widget does not have? `panorama-theme schema` lists them)", e->line, k);
		return;
	}
	/* apps.*: set for the apps Panorama starts when installed (appearance.c) */
	if (!strncmp(k, "apps.", 5) && *e->val) {
		const char *a = k + 5;
		if (!strcmp(a, "gtk_theme") && !theme_gtk_installed(e->val))
			issue(THEME_WISH, "%s: %s: not installed; apps keep the GTK theme Panorama was started with", k, e->val);
		else if (!strcmp(a, "cursor_theme") && !theme_cursor_installed(e->val))
			issue(THEME_WISH, "%s: %s: not installed (no cursors folder); the pointer stays as it was", k, e->val);
		else if (!strcmp(a, "icon_theme") && !theme_icons_installed(e->val))
			issue(THEME_WISH, "%s: %s: not installed; icons come from hicolor", k, e->val);
		else if (!strcmp(a, "icon_theme") || (!strcmp(a, "color_scheme") && strcmp(e->val, "default")))
			issue(THEME_INFO, "%s: %s: apps follow it through Panorama's settings portal in its own session; nested, the host's portal answers (%s)",
				k, e->val, a[0] == 'i' ? "Panorama's own icons follow it" : "libadwaita apps follow it: ADW_DEBUG_COLOR_SCHEME");
	}
	{   /* images: PNG or SVG (the helper and the apps decode these two) */
		size_t n = strlen(e->val);
		bool img = t->t == T_IMAGE || (n > 4 && (!strcmp(e->val + n - 4, ".png") || !strcmp(e->val + n - 4, ".svg") || !strcmp(e->val + n - 4, ".jpg")));
		if (img && n > 4 && strcmp(e->val + n - 4, ".png") && strcmp(e->val + n - 4, ".svg"))
			issue(THEME_WARN, "line %d: %s: %s: only PNG and SVG images are read", e->line, k, e->val);
	}
	uint32_t c;
	double d;
	switch (t->t) {
	case T_COLOR:
		if (!parse_colour(e->val, &c)) issue(THEME_ERROR, "line %d: %s: \"%s\" is not a colour (#rgb, #rrggbb, #rrggbbaa, \"#rrggbb 70%%\")", e->line, k, e->val);
		break;
	case T_SIZE: case T_NUM:
		if (!parse_num(e->val, &d)) issue(THEME_ERROR, "line %d: %s: \"%s\" is not a number", e->line, k, e->val);
		break;
	case T_ENUM:
		if (!in_opts(t->opts, e->val)) issue(THEME_ERROR, "line %d: %s: \"%s\" is not one of %s", e->line, k, e->val, t->opts);
		break;
	case T_BOOL:
		if (strcmp(e->val, "yes") && strcmp(e->val, "no") && strcmp(e->val, "true") && strcmp(e->val, "false"))
			issue(THEME_ERROR, "line %d: %s: yes or no", e->line, k);
		break;
	case T_IMAGE: case T_PAINT: {
		if (!*e->val || parse_colour(e->val, &c) || e->list) break;
		char p[PATH_MAX];
		image_path(e->val, e->layer, p, sizeof(p));
		if (access(p, R_OK)) issue(THEME_ERROR, "line %d: %s: no file %s", e->line, k, p);
		break;
	}
	default: break;
	}
}

static void check_theme(void) {
	for (int i = 0; i < nE; i++) check_entry(&E[i]);
	/* text people must read */
	/* text people must read: fg on bg, bg over what is under it */
	static const char *const pairs[][3] = {
		{ "color.text", "color.surface", "color.desktop" },
		{ "menu.item.fg", "menu.panel.bg", "color.desktop" },
		{ "menu.item.hover.fg", "menu.item.hover.bg", "menu.panel.bg" },
		{ "settings.row.fg", "settings.row.bg", "settings.panel.bg" },
		{ "color.accent_text", "color.accent", "color.surface" },
		{ "button.fg", "button.bg", "panel.bg" },
		{ "field.fg", "field.bg", "panel.bg" },
		{ "row.fg", "row.bg", "panel.bg" },
		{ "titlebar.focused.fg", "titlebar.focused.bg", "color.desktop" },
	};
	for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
		uint32_t under = theme_color(pairs[i][2]) | 0xff000000;
		uint32_t bg = theme_color(pairs[i][1]);
		double a = (bg >> 24) / 255.0;
		uint32_t m = 0xff000000;
		for (int sh = 0; sh < 24; sh += 8)
			m |= (uint32_t)lround(((bg >> sh) & 255) * a + ((under >> sh) & 255) * (1 - a)) << sh;
		double r = theme_contrast(theme_color(pairs[i][0]), m);
		if (r < 4.5) issue(THEME_WARN, "contrast %s on %s: %.1f (4.5 wanted)", pairs[i][0], pairs[i][1], r);
	}
	/* and every widget, in every state, that puts text on a background
	 * (disabled is meant to be faint) */
	schema_init();
	for (int ci = 0; ci < NCAT; ci++) {
		const char *wn = widget_names[catalogue[ci].w];
		char fk[96], bk[96];
		snprintf(fk, sizeof(fk), "%s.fg", wn);
		snprintf(bk, sizeof(bk), "%s.bg", wn);
		if (!tok_gen(fk) || !tok_gen(bk) || catalogue[ci].w == WK_SLIDER) continue;   /* a slider's fg is its knob */
		for (int st = 0; st < W_STATES; st++) {
			if (st == W_DISABLED) continue;
			if (st != W_NORMAL) {
				if (!has_state(catalogue[ci].states, (enum wstate)st)) continue;
				snprintf(fk, sizeof(fk), "%s.%s.fg", wn, wstate_names[st]);
				snprintf(bk, sizeof(bk), "%s.%s.bg", wn, wstate_names[st]);
				if (!tok_gen(fk)) snprintf(fk, sizeof(fk), "%s.fg", wn);
				if (!tok_gen(bk)) snprintf(bk, sizeof(bk), "%s.bg", wn);
			}
			uint32_t under = theme_color("panel.bg") | 0xff000000, bg = theme_color(bk);
			double a = (bg >> 24) / 255.0;
			uint32_t m = 0xff000000;
			for (int sh = 0; sh < 24; sh += 8)
				m |= (uint32_t)lround(((bg >> sh) & 255) * a + ((under >> sh) & 255) * (1 - a)) << sh;
			double r = theme_contrast(theme_color(fk), m);
			if (r < 3.0) issue(THEME_WARN, "contrast %s on %s: %.1f (unreadable; 4.5 wanted)", fk, bk, r);
		}
	}
	/* fonts: used when installed; else the system sans, and the wish stays */
	char fp[4096];
	if (*theme_str("font.ui") && !font_find(theme_str("font.ui"), theme_dir(), fp, sizeof(fp)))
		issue(THEME_WISH, "font.ui: %s: not installed (theme folder, ~/.local/share/fonts, /usr/share/fonts); the system sans meanwhile", theme_str("font.ui"));
	/* font.mono: the terminal Panorama starts (foot, by fontconfig family) */
	const char *mono = theme_str("font.mono");
	if (*mono && (mono[0] == '/' || strspn(mono, FONT_FAMILY_CHARS) != strlen(mono)))
		issue(THEME_WARN, "font.mono: %s: a family name, for the terminal (letters, digits, spaces, - _ .)", mono);
	else if (*mono && !font_find(mono, theme_dir(), fp, sizeof(fp)))
		issue(THEME_WISH, "font.mono: %s: not installed; the terminal uses the system monospace meanwhile", mono);
}

bool theme_load(const char *name) {
	nE = 0; nlayer = 0; nissue = 0; nwish = 0;
	gen++;
	snprintf(cur_name, sizeof(cur_name), "panorama");
	if (!name || !*name || !strcmp(name, "builtin")) return true;
	/* the chain: name, what it inherits, ... (the base first) */
	char chain[MAXLAYER][PATH_MAX], files[MAXLAYER][PATH_MAX];
	int n = 0;
	char want[PATH_MAX], seen[MAXLAYER][PATH_MAX];
	snprintf(want, sizeof(want), "%s", name);
	while (*want && n < MAXLAYER) {
		for (int i = 0; i < n; i++)
			if (!strcmp(seen[i], want)) { issue(THEME_ERROR, "inherit loops at \"%s\"", want); goto chained; }
		snprintf(seen[n], PATH_MAX, "%s", want);
		if (!find_theme(want, chain[n], PATH_MAX, files[n], PATH_MAX)) {
			if (!strcmp(want, "panorama")) break;   /* the built-in */
			issue(THEME_ERROR, "theme \"%s\" not found (~/.config/panorama/themes/%s/theme.yaml)", want, want);
			if (n == 0) return false;
			break;
		}
		/* read only its inherit line first, to order the layers */
		char inh[PATH_MAX] = "";
		int keep = nE, keep_issues = nissue;
		parse_file(files[n], inh, sizeof(inh));
		nE = keep; nissue = keep_issues;
		n++;
		snprintf(want, sizeof(want), "%s", inh);
	}
chained:
	for (int i = n - 1; i >= 0; i--) {
		cur_layer = nlayer;
		snprintf(layer_dir[nlayer], PATH_MAX, "%s", chain[i]);
		snprintf(layer_file[nlayer], PATH_MAX, "%s", files[i]);
		nlayer++;
		char inh[PATH_MAX];
		parse_file(files[i], inh, sizeof(inh));
	}
	const char *slash = strrchr(name, '/');
	snprintf(cur_name, sizeof(cur_name), "%s", slash ? slash + 1 : name);
	gen++;
	check_theme();
	return true;
}

/* ---- for panorama-theme ---- */

static const char *place_str(const char *component, char *buf, size_t n) {
	struct place p = theme_place(component);
	static const char *const conts[] = { "edge", "dock", "popup", "tile", "app", "none" };
	static const char *const sides[] = { "", " north", " south", " east", " west", " centre" };
	if (p.host[0]) snprintf(buf, n, "in %s%s%s", p.host, p.part[0] ? " " : "", p.part);
	else snprintf(buf, n, "%s%s%s%s", conts[p.container], sides[p.side], p.part[0] ? " " : "", p.part);
	if (p.size) snprintf(buf + strlen(buf), n - strlen(buf), " %g", p.size);
	return buf;
}

void theme_dump(FILE *f) {
	fprintf(f, "# theme %s (%s)\n", cur_name, nlayer ? theme_dir() : "built-in");
	for (int i = 0; i < nlayer; i++) fprintf(f, "#   layer %d: %s\n", i, layer_file[i]);
	char prev[32] = "";
	for (int i = 0; i < NSCHEMA; i++) {
		const struct tok *t = &schema[i];
		int layer;
		const char *v = raw(t->key, &layer);
		const char *dot = strchr(t->key, '.');
		char sect[32];
		snprintf(sect, sizeof(sect), "%.*s", dot ? (int)(dot - t->key) : 0, t->key);
		if (strcmp(sect, prev)) { if (*sect) fprintf(f, "%s:\n", sect); snprintf(prev, sizeof(prev), "%s", sect); }
		char val[600];
		if (strchr(v ? v : "", '\n')) {
			snprintf(val, sizeof(val), "[%s]", v);
			for (char *p = val; *p; p++) if (*p == '\n') *p = ',';
		} else snprintf(val, sizeof(val), "\"%s\"", v ? v : "");
		fprintf(f, "%s%s: %s%s\n", *sect ? "  " : "", dot ? dot + 1 : t->key, val, layer >= 0 ? "   # theme" : "");
	}
	/* the widgets, as YAML: normal values, then each state's own */
	schema_init();
	int last = -1;
	char lastst[32] = "";
	for (int i = 0; i < ngen; i++) {
		const char *k = gkey[i], *d1 = strchr(k, '.'), *d2 = strchr(d1 + 1, '.');
		if (gwidget[i] != last) { fprintf(f, "%.*s:\n", (int)(d1 - k), k); last = gwidget[i]; lastst[0] = 0; }
		int layer;
		const char *v = raw(k, &layer);
		char val[600];
		snprintf(val, sizeof(val), "%s", v ? v : "");
		for (char *q = val; *q; q++) if (*q == '\n') *q = ',';
		if (d2) {
			char st[32];
			snprintf(st, sizeof(st), "%.*s", (int)(d2 - d1 - 1), d1 + 1);
			if (strcmp(st, lastst)) { fprintf(f, "  %s:\n", st); snprintf(lastst, sizeof(lastst), "%s", st); }
			fprintf(f, "    %s: \"%s\"%s\n", d2 + 1, val, layer >= 0 ? "   # theme" : "");
		} else fprintf(f, "  %s: \"%s\"%s\n", d1 + 1, val, layer >= 0 ? "   # theme" : "");
	}
	/* the places' own values (today's look, or the theme's) */
	fprintf(f, "# per place (component.widget...):\n");
	for (int i = 0; i < NCDEF; i++) {
		int layer;
		const char *v = raw(component_defaults[i].key, &layer);
		fprintf(f, "# %s: \"%s\"%s\n", component_defaults[i].key, v ? v : "", layer >= 0 ? "   (from the theme)" : "");
	}
	fprintf(f, "behaviour:   # in effect\n");
	for (int i = 0; i < NBEH; i++) fprintf(f, "  %s: %s\n", behaviours[i].key, theme_behaviour(behaviours[i].key));
	fprintf(f, "skin:   # in effect\n");
	char buf[128];
	for (int i = 0; i < NCOMP; i++) fprintf(f, "  %s: %s\n", comps[i].name, place_str(comps[i].name, buf, sizeof(buf)));
}

void theme_schema(FILE *f) {
	fprintf(f, "# Every key a theme.yaml may set (docs/THEMING.md). Default: today's look.\n");
	fprintf(f, "# A key with a role (-> role) follows the theme's role when the theme sets the role.\n\n");
	for (int i = 0; i < NSCHEMA; i++) {
		const struct tok *t = &schema[i];
		fprintf(f, "%-28s %-7s %-14s%s%s%s%s%s%s\n", t->key, tnames[t->t], t->def ? t->def : "",
			t->fallback ? " -> " : "", t->fallback ? t->fallback : "",
			t->opts ? "  [" : "", t->opts ? t->opts : "", t->opts ? "]" : "", "");
		if (t->doc && *t->doc) fprintf(f, "%28s %s\n", "", t->doc);
	}
	fprintf(f, "\nbehaviour.<key>: value   (a key or value not here is kept as a wish)\n");
	for (int i = 0; i < NBEH; i++)
		fprintf(f, "  %-22s [%s] today: %s; can do: %s\n%26s%s\n", behaviours[i].key, behaviours[i].values, behaviours[i].now,
			*behaviours[i].supported ? behaviours[i].supported : "(not yet)", "", behaviours[i].doc);
	fprintf(f, "\nskin.<component>: container [side] [part] [size] | in <host> [part]\n");
	fprintf(f, "  containers: edge dock popup tile app none; sides: north south east west centre\n");
	for (int i = 0; i < NCOMP; i++)
		fprintf(f, "  %-14s today: %-18s can do: %s   (%s)\n", comps[i].name, comps[i].today, comps[i].supported, comps[i].doc);
	schema_init();
	fprintf(f, "\nWidgets: <widget>.<prop> (normal), <widget>.<state>.<prop>, <place>.<widget>[.<state>].<prop>\n");
	fprintf(f, "  places: %s\n", WCOMPONENTS);
	fprintf(f, "  a value: built in; -> key: follows that key unless the theme sets this one\n");
	for (int ci = 0; ci < NCAT; ci++) {
		fprintf(f, "\n%s: %s\n  states: normal%s%s\n", widget_names[catalogue[ci].w], catalogue[ci].doc,
			*catalogue[ci].states ? " " : "", catalogue[ci].states);
		for (int i = 0; i < ngen; i++) {
			if (gwidget[i] != ci) continue;
			const struct tok *t = &gschema[i];
			fprintf(f, "  %-30s %-7s %s%s%s%s%s\n", t->key, tnames[t->t], t->def ? t->def : "",
				t->def && t->fallback ? " " : "", t->fallback ? "-> " : "", t->fallback ? t->fallback : "",
				t->opts ? (t->t == T_ENUM ? "" : "") : "");
		}
	}
	fprintf(f, "\nToday's values per place (a theme that sets the widget key or its role overrides them):\n");
	for (int i = 0; i < NCDEF; i++) fprintf(f, "  %-30s %s\n", component_defaults[i].key, component_defaults[i].value);
	fprintf(f, "x.<anything>, meta.<anything>: free, for the theme's own notes\n");
}
