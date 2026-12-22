/* Panorama: search (MOD+Space): apps, open windows, files, a calculator,
 * and "> command". */
#ifndef PANO_SEARCH_H
#define PANO_SEARCH_H

#include <xkbcommon/xkbcommon.h>
#include <wlr/render/pass.h>
#include "panorama.h"

void search_init(struct pano_server *server);
bool search_active(void);
/* an app from the index, by desktop id; false if unknown */
bool search_app(const char *id, const char **name, const char **exec, const char **icon);
bool search_apps_ready(void);
void search_toggle(struct pano_server *server);
void search_close(struct pano_server *server);
/* A key while search is open (all keys go here then). */
void search_key(struct pano_server *server, xkb_keysym_t sym, const char *utf8, uint32_t mods);
bool search_click(struct pano_server *server, double x, double y);
void search_motion(struct pano_server *server, double x, double y);
void search_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);

#endif
