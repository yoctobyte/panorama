/* Panorama: app icons (PNG and SVG), KISS. */
#ifndef PANO_ICON_H
#define PANO_ICON_H

#include <wlr/render/wlr_renderer.h>

struct pano_server;
void icon_init(struct pano_server *server);
/* a new renderer (GPU reset): drop the textures; they load again */
void icon_set_renderer(struct wlr_renderer *renderer);
/* The icon by theme name or absolute path, about px square; NULL if none
 * (the caller draws a letter on a colour). Cached, misses too. */
/* an app asked (the state API: icon <px> <key>, the key as icon_key
 * makes it): fetch it; the state's `icons generation=N` line changes when
 * one an app asked for is there (or known missing) */
void icon_fetch(const char *key, int px);
unsigned icon_app_generation(void);
struct wlr_texture *icon_get(const char *name, int px);

#endif
