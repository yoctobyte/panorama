/* Panorama: text, KISS. freetype glyphs into a texture; a small cache. */
#ifndef PANO_TEXT_H
#define PANO_TEXT_H

#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/wlr_renderer.h>

bool text_init(struct wlr_renderer *renderer);
/* a new renderer (GPU reset): drop every cached texture */
void text_set_renderer(struct wlr_renderer *renderer);
void text_set_font(const char *want, const char *theme_dir);

/* A texture with the text in color (0xAARRGGBB), height px pixels.
 * Owned by the cache: valid until the next text_frame_end(). */
struct wlr_texture *text_get(const char *utf8, int px, uint32_t argb);

/* Width of the text in pixels, without drawing it. */
int text_width(const char *utf8, int px);

/* Call once per frame: drops cached text not used for a while. */
void text_frame_end(void);

#endif
