/* Panorama: the state API's native mirrors (Wayland protocol, X11
 * property). See state_mirror.c. */
#ifndef PANO_STATE_MIRROR_H
#define PANO_STATE_MIRROR_H

struct pano_server;
struct pano_window;

void mirror_init(struct pano_server *server);
/* the window's state line, as the socket says it; sent on a change */
void mirror_window(struct pano_window *w, const char *line);
void mirror_window_gone(struct pano_window *w);

#endif
