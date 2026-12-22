/* Panorama: the task overview and killer (IDEAS 76). */
#ifndef PANO_TASKS_H
#define PANO_TASKS_H

#include <wlr/render/pass.h>
#include "panorama.h"

void tasks_init(struct pano_server *server);
/* every 2 s: CPU and memory per app (its process tree), and a ping */
void tasks_tick(struct pano_server *server);
void tasks_window_new(struct pano_window *win);
void tasks_window_gone(struct pano_window *win);
/* the overview's overlay on a tile: stats and a close button */
void tasks_render(struct pano_server *server, struct wlr_render_pass *pass, struct pano_window *win,
	double ox, double oy, double u);
bool tasks_show(struct pano_server *server);
/* a click on a tile's close button; true if taken */
bool tasks_click(struct pano_server *server, double x, double y);
/* politely; or, for an app that does not answer, by force */
void tasks_close(struct pano_window *win, bool force);
const char *tasks_summary(struct pano_window *win);

#endif
