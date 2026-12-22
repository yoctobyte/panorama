/* Panorama: window frames drawn by Panorama (IDEAS 105). See frame.c. */
#ifndef PANO_FRAME_H
#define PANO_FRAME_H

#include <stdbool.h>

struct pano_window;
struct pano_rect;
struct wlr_render_pass;

enum frame_part { FRAME_NONE, FRAME_TITLE, FRAME_MINIMIZE, FRAME_MAXIMIZE, FRAME_CLOSE, FRAME_BORDER };

/* drawn now (a frame is wanted, not full screen or maximized, the tile
 * large enough) */
bool frame_shown(struct pano_window *w);
/* wanted while not full screen: the app is sized for it (a small tile
 * just shows the picture a little smaller) */
bool frame_drawn_for(struct pano_window *w);
/* the room for the app's picture (its tile without the frame) */
struct pano_rect frame_inner(struct pano_window *w);
/* how much smaller to make the app, on a screen screen_h lines high */
void frame_room(struct pano_window *w, int screen_h, int *dw, int *dh);
void frame_render(struct wlr_render_pass *pass, struct pano_window *w, double ox, double oy);
enum frame_part frame_hit(struct pano_window *w, double lx, double ly);
/* buttons: hover (pointer motion), held down (a press), act on release
 * over the same button; a window going away is forgotten */
struct pano_server;
void frame_pointer(struct pano_server *server, double lx, double ly);
void frame_press(struct pano_window *w, enum frame_part p);
bool frame_release(struct pano_server *server, double lx, double ly);
void frame_act(struct pano_window *w, enum frame_part p);
void frame_forget(struct pano_window *w);

#endif
