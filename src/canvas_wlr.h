/* Panorama: the canvas on a wlroots render pass (compositor side). */
#ifndef PANO_CANVAS_WLR_H
#define PANO_CANVAS_WLR_H

#include <wlr/render/pass.h>
#include "canvas.h"

struct canvas_wlr {
	struct canvas c;
	struct wlr_render_pass *pass;
	double ox, oy;
};
/* a canvas for this pass (on the stack: struct canvas_wlr cw;) */
struct canvas *canvas_wlr(struct canvas_wlr *w, struct wlr_render_pass *pass, double ox, double oy, double u);

#endif
