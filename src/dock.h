/* Panorama: docks, strips a theme asks for that take their room from the
 * windows (skin.taskbar / topbar / sidebar: dock <side> <size>). See dock.c. */
#ifndef PANO_DOCK_H
#define PANO_DOCK_H

#include <stdbool.h>
#include <wlr/render/pass.h>
#include <wlr/util/box.h>

struct pano_server;
struct pano_shell;

/* the screen less the docks; false when there are none */
bool dock_work_box(struct pano_shell *sh, struct wlr_box sb, struct wlr_box *wb);
/* whether a dock takes this screen side (enum side): the edge bar leaves it */
bool dock_edge(struct pano_shell *sh, int side);
void dock_render(struct pano_shell *sh, struct wlr_render_pass *pass, double ox, double oy);
/* 0: not on a dock; 1: on one; 2: on a button that opens a popup (Start, the clock) */
int dock_at(struct pano_server *server, double x, double y);
bool dock_press(struct pano_server *server, double x, double y, bool secondary);
void dock_release(struct pano_server *server);

#endif
