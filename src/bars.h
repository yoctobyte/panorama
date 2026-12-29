/* Panorama: the status tile and the edge bars. */
#ifndef PANO_BARS_H
#define PANO_BARS_H

#include <wlr/render/pass.h>
#include "panorama.h"

void bars_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
void notice_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
void status_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
bool bars_animate(double dt);
bool bars_visible(void);
bool bars_all(void);
/* keys while the bars are out by MOD+B (41): true if taken */
bool bars_keyboard(void);
bool bars_key(struct pano_server *server, xkb_keysym_t sym);
/* a running app's icon name (its desktop file's Icon=, else its app_id) */
const char *bars_app_icon(const char *app_id);
const char *bars_app_name(const char *app_id);
/* a window's name for people: its app's Name=, our own apps' titles, else the app_id */
struct pano_window;
const char *bars_window_label(struct pano_window *w);
/* the favourites (launchers), for the start menu; false past the last */
bool bars_launcher(int i, const char **name, const char **exec, const char **icon);
void bars_show_all(struct pano_server *server, bool on);
bool bars_motion(struct pano_server *server, double x, double y);
bool bars_scroll(struct pano_server *server, double x, double y, double delta);
bool bars_click(struct pano_server *server, double x, double y);
void help_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
void bars_tick(struct pano_server *server);

#endif
