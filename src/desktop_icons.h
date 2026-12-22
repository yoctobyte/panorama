/* Panorama: icons on the desktop (behaviour.desktop_icons). See
 * desktop_icons.c. */
#ifndef PANO_DESKTOP_ICONS_H
#define PANO_DESKTOP_ICONS_H

#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/pass.h>

struct pano_server;
struct pano_shell;

bool desktop_icons_on(void);
void desktop_icons_render(struct pano_shell *sh, struct wlr_render_pass *pass, double ox, double oy);
/* a press where no window is: true when it was an icon's */
bool desktop_icons_click(struct pano_server *server, double x, double y, uint32_t ms);

#endif
