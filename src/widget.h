/* Panorama: widgets (IDEAS 105, THEMING.md layer 3).
 *
 * The shell says what (a panel, an item, a button, in a state); the
 * widget, from the theme, says how: flat, bevelled, rounded with a shadow,
 * or a 9-slice image. Every widget, state and property is in the catalogue
 * (widget_def.h) and so a theme key: `panorama-theme schema` lists them.
 *
 * comp: the place drawing it ("menu", "settings", ... see WCOMPONENTS),
 * so one place can be tuned (menu.item.hover.bg) without the others; NULL
 * for the widget's own keys. Boxes are canvas pixels; sizes from the
 * theme are px at 1080 lines, scaled by the canvas.
 *
 * Every widget below draws. The shell uses panel, title and item (the
 * window menu) today; the rest wait for their components to move onto
 * them (THEMING.md: the sister's part). Not drawn yet: images (WP_IMAGE,
 * reported as a wish), icon glyphs for the frame buttons (a plain mark). */
#ifndef PANO_WIDGET_H
#define PANO_WIDGET_H

#include <stddef.h>
#include "canvas.h"
#include "theme.h"
#include "widget_def.h"

/* ---- properties ---- */

/* the key for (comp, widget, state, prop); a state the widget does not
 * have gives the normal key */
const char *wkey(char *buf, size_t n, const char *comp, enum widget_kind w, enum wstate s, enum wprop p);
/* a size the renderer computes today, unless the theme sets it (see widget.c) */
int wmetric(const char *comp, enum widget_kind w, enum wprop p, double u, int today);
uint32_t wcolor(const char *comp, enum widget_kind w, enum wstate s, enum wprop p);
double wsize(const char *comp, enum widget_kind w, enum wstate s, enum wprop p);   /* px at 1080 */
int wpx(struct canvas *c, const char *comp, enum widget_kind w, enum wstate s, enum wprop p);
const char *wstr(const char *comp, enum widget_kind w, enum wstate s, enum wprop p);
struct theme_paint wpaint(const char *comp, enum widget_kind w, enum wstate s, enum wprop p);

/* the common body: shadow, background, bevel or border (every widget
 * with a box uses it) */
void widget_box(struct canvas *c, const char *comp, enum widget_kind w, enum wstate s, struct cbox b);

/* ---- the widgets ---- */

void widget_panel(struct canvas *c, const char *comp, struct cbox b);
void widget_title(struct canvas *c, const char *comp, struct cbox b, const char *text);
void widget_item(struct canvas *c, const char *comp, struct cbox b, const char *label, enum wstate s, bool danger);
void widget_button(struct canvas *c, const char *comp, struct cbox b, const char *label, enum wstate s);
void widget_row(struct canvas *c, const char *comp, struct cbox b, const char *icon, const char *label,
	const char *detail, enum wstate s);
void widget_tile(struct canvas *c, const char *comp, struct cbox b, const char *icon, const char *label, enum wstate s);
/* n parts, `on` chosen, `hover` under the pointer (-1: none) */
void widget_toggle(struct canvas *c, const char *comp, struct cbox b, const char *const *labels, int n, int on, int hover);
void widget_slider(struct canvas *c, const char *comp, struct cbox b, double value, enum wstate s);
/* caret: a byte offset into text, or -1 */
void widget_field(struct canvas *c, const char *comp, struct cbox b, const char *text, const char *placeholder,
	enum wstate s, int caret);
void widget_badge(struct canvas *c, const char *comp, struct cbox b, const char *text);
void widget_notice(struct canvas *c, const char *comp, struct cbox b, const char *text);
void widget_tooltip(struct canvas *c, const char *comp, struct cbox b, const char *text);
void widget_separator(struct canvas *c, const char *comp, struct cbox b);
/* pos, frac: the thumb's start and length, 0..1 of the track */
void widget_scrollbar(struct canvas *c, const char *comp, struct cbox b, double pos, double frac, enum wstate s);
void widget_titlebar(struct canvas *c, const char *comp, struct cbox b, const char *title, bool focused);
enum frame_button { FB_MINIMIZE, FB_MAXIMIZE, FB_CLOSE };
void widget_frame_button(struct canvas *c, const char *comp, struct cbox b, enum frame_button kind, enum wstate s);
void widget_frame_border(struct canvas *c, const char *comp, struct cbox b, bool focused);

/* sizes a layout needs before drawing (px on this canvas) */
int widget_height(struct canvas *c, const char *comp, enum widget_kind w);
/* a box's inside, after its padding */
struct cbox widget_inner(struct canvas *c, const char *comp, enum widget_kind w, struct cbox b);

#endif
