/* Panorama: where the font is, for the compositor and its apps. One font
 * file, no fontconfig: PANORAMA_FONT, then the usual paths of Debian/Ubuntu,
 * Arch and Alpine, then a search under /usr/share/fonts. PANORAMA_FONT=none:
 * no font (tests). */
#ifndef PANO_FONTPATH_H
#define PANO_FONTPATH_H
#include <stdbool.h>
#include <stddef.h>
bool font_path(char *out, size_t n, bool *searched);
/* A theme's font (IDEAS 105): want is a family ("W95FA", "Ubuntu") or a
 * file (absolute, or relative to theme_dir). Looked for in the theme's
 * folder (and its fonts/), ~/.local/share/fonts, ~/.fonts and the system
 * font folders, by file name: Family.ttf, Family-Regular.otf,
 * Family[wght].ttf. No fontconfig. False if not there. */
bool font_find(const char *want, const char *theme_dir, char *out, size_t n);
/* What to draw with: PANORAMA_FONT, else the theme's font, else font_path. */
bool font_for(const char *want, const char *theme_dir, char *out, size_t n, bool *searched);
/* what a family name may hold (it goes into a terminal's command line) */
#define FONT_FAMILY_CHARS "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_."

#endif
