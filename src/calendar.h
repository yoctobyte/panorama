/* Panorama: the calendar popup (behaviour.clock_click: calendar). See
 * calendar.c. */
#ifndef PANO_CALENDAR_H
#define PANO_CALENDAR_H

#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/pass.h>

struct pano_server;

bool calendar_open(void);
/* at x,y (the clock's edge facing the screen); below: it hangs down */
void calendar_toggle(struct pano_server *server, int x, int y, bool below);
void calendar_close(struct pano_server *server);
bool calendar_click(struct pano_server *server, double x, double y);
/* Escape closes; Left/Right change the month. true: taken */
bool calendar_key(struct pano_server *server, uint32_t sym);
void calendar_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);

#endif
