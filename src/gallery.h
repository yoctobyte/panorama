/* Panorama: the widget gallery (105). See gallery.c. */
#ifndef PANO_GALLERY_H
#define PANO_GALLERY_H

#include <stdbool.h>
#include <wlr/render/pass.h>

bool gallery_on(void);
void gallery_render(struct wlr_render_pass *pass, int width, int height, double ox, double oy);

#endif
