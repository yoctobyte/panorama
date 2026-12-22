/* Panorama: good downscaling for small tiles (IDEAS 54). */
#ifndef PANO_MIP_H
#define PANO_MIP_H

#include <wlr/render/drm_format_set.h>
#include "panorama.h"

/* Bring the window's halvings up to date for drawing at scale s; call
 * before the output's render pass. */
void mip_update(struct pano_window *win, double s, const struct wlr_drm_format *fmt);
/* The halving to draw at scale s (its own scale out), or NULL to draw the
 * surfaces directly. */
struct wlr_texture *mip_get(struct pano_window *win, double s, double *level_scale);
void mip_free(struct pano_window *win);
size_t mip_bytes(struct pano_window *win);

#endif
