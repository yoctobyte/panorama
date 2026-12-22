/* Panorama: the start menu popup (skin.start_menu). See startmenu.c. */
#ifndef PANO_STARTMENU_H
#define PANO_STARTMENU_H

#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/pass.h>

struct pano_server;

bool startmenu_open(void);
/* open with its bottom left at x,y (layout) */
void startmenu_show(struct pano_server *server, int x, int y);
/* Start or the modifier alone: open over the taskbar, or close */
void startmenu_toggle(struct pano_server *server);
void startmenu_close(struct pano_server *server);
/* the power rows alone, hanging from (right, top): the top right corner */
void startmenu_power(struct pano_server *server, int right, int top);
bool startmenu_motion(struct pano_server *server, double x, double y);
bool startmenu_click(struct pano_server *server, double x, double y);
bool startmenu_key(struct pano_server *server, uint32_t sym);
void startmenu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);

#endif
