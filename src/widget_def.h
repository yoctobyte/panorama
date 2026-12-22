/* Panorama: the widget catalogue (IDEAS 105, THEMING.md layer 3).
 *
 * Every widget Panorama draws, its states and its properties. Each
 * (widget, state, property) is a theme key:
 *
 *   <widget>.<prop>                  the normal state     button.bg
 *   <widget>.<state>.<prop>          another state        button.hover.bg
 *   <component>.<widget>[.<state>].<prop>   one place     menu.item.hover.bg
 *
 * A key the theme does not set resolves, in order: the component's key ->
 * the widget's key in that state -> the state's role (hover.bg ->
 * color.hover) -> the widget's normal key -> the property's role
 * (bg -> color.surface_alt). Built-in values for components keep today's
 * look; a theme that sets a role overrides them (theme.c raw()).
 *
 * `panorama-theme schema` prints the whole table with the defaults.
 * Pure data, no wlroots: theme.c builds the schema from it, widget.c
 * draws from it. */
#ifndef PANO_WIDGET_DEF_H
#define PANO_WIDGET_DEF_H

enum widget_kind {
	WK_PANEL,         /* a surface: menus, popups, Panorama's tiles, the bars */
	WK_TITLE,         /* a panel's heading */
	WK_ITEM,          /* a menu entry: a label (danger: Close, Kill) */
	WK_BUTTON,        /* a push button with a label (power, Clear all) */
	WK_ROW,           /* a list row: icon, label, detail (files, apps, notes, results) */
	WK_TILE,          /* an icon over a label (favourites, launchers) */
	WK_TOGGLE,        /* a segmented choice (Grid | Auto | Free); active = chosen */
	WK_SLIDER,        /* a track with a fill and a knob (volume, brightness) */
	WK_FIELD,         /* a text entry (search) */
	WK_BADGE,         /* a small pill: counts, the snapshot age */
	WK_NOTICE,        /* a short message that goes away (notice()) */
	WK_TOOLTIP,       /* a hint at the pointer */
	WK_SEPARATOR,     /* a line between groups */
	WK_SCROLLBAR,     /* a track and a thumb */
	WK_TITLEBAR,      /* a window frame's title bar (focused = the active window) */
	WK_FRAME_BUTTON,  /* minimize / maximize / close on a title bar */
	WK_FRAME_BORDER,  /* a window frame's edge (focused = the active window) */
	WK_COUNT
};

enum wstate { W_NORMAL, W_HOVER, W_PRESSED, W_ACTIVE, W_DISABLED, W_FOCUSED, W_STATES };

enum wprop {
	WP_BG,              /* paint: colour, gradient or image */
	WP_FG,              /* text and glyph colour */
	WP_FG_DIM,          /* secondary text: details, hints, placeholders */
	WP_DANGER,          /* text of a destructive entry */
	WP_ACCENT,          /* a strip, a slider's fill, a caret, a selection */
	WP_BORDER,          /* colour of the edge line */
	WP_BORDER_WIDTH,    /* size; 0: none */
	WP_RADIUS,          /* size: rounded corners */
	WP_BEVEL,           /* none | raised | sunken (pressed inverts raised) */
	WP_LIGHT,           /* a bevel's lit edge */
	WP_DARK,            /* a bevel's shaded edge */
	WP_SHADOW,          /* none | hard | soft */
	WP_SHADOW_COLOR,
	WP_SHADOW_OFFSET,   /* size */
	WP_PAD_X,           /* size: inner space left and right */
	WP_PAD_Y,           /* size: inner space top and bottom */
	WP_HEIGHT,          /* size: a row's, an item's, a title bar's height */
	WP_TEXT_SIZE,       /* size */
	WP_ICON_SIZE,       /* size */
	WP_ACCENT_HEIGHT,   /* size: the accent strip; 0: none */
	WP_ALIGN,           /* left | centre | right */
	WP_IMAGE,           /* a 9-slice image file: replaces bg, border and bevel */
	WP_COUNT
};

extern const char *const widget_names[WK_COUNT];
extern const char *const wstate_names[W_STATES];
extern const char *const wprop_names[WP_COUNT];

/* places that may tune a widget for themselves (<component>.<widget>...) */
#define WCOMPONENTS "menu settings bars search notify monitor tasks status help clock desktop taskbar start_menu topbar sidebar"

#endif
