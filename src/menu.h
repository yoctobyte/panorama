/* Panorama: the window menu (right click on a window out of focus, 93). */
#ifndef PANO_MENU_H
#define PANO_MENU_H

#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/pass.h>

struct pano_server;
struct pano_window;

bool menu_open(void);
void menu_show(struct pano_server *server, struct pano_window *win, double x, double y);
void menu_close(struct pano_server *server);
void menu_window_gone(struct pano_server *server, struct pano_window *win);
/* true: the pointer is over the menu */
bool menu_motion(struct pano_server *server, double x, double y);
/* true: the click was the menu's (an item, or closing it) */
bool menu_click(struct pano_server *server, double x, double y);
/* true: the menu took the key */
bool menu_key(struct pano_server *server, uint32_t sym);
void menu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);

#endif
