/* Panorama: small drawing helpers shared by the shell's own UI. */
#ifndef PANO_UI_H
#define PANO_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "widget.h"
#include <wlr/render/pass.h>

/* A widget body in layout coordinates; u is screen/tile pixels per 1080. */
void ui_widget(struct wlr_render_pass *pass, struct wlr_box b, double ox, double oy, double u,
	const char *comp, enum widget_kind kind, enum wstate state);

struct wlr_render_color ui_color(uint32_t argb);
void ui_rect(struct wlr_render_pass *pass, struct wlr_box b, double ox, double oy, uint32_t argb);
/* Text at x,y (layout coords); returns its drawn width. max_w > 0 clips. */
int ui_text(struct wlr_render_pass *pass, const char *s, int px, uint32_t argb, int x, int y,
	double ox, double oy, int max_w, bool centre);
/* An icon by name, or a letter on a colour. */
void ui_icon(struct wlr_render_pass *pass, const char *icon, const char *label, struct wlr_box b,
	double ox, double oy, float alpha);
uint32_t ui_hue(const char *s);

#endif
