/* Panorama: the monitor tile (IDEAS 77). */
#ifndef PANO_MONITOR_H
#define PANO_MONITOR_H

#include <wlr/render/pass.h>
#include "panorama.h"

bool monitor_click(struct pano_server *server, double x, double y);
void monitor_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);

#endif
