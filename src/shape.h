/* Panorama: text beyond Latin (feature-harfbuzz). Two things such text
 * needs, and plain Latin does not:
 *  - font fallback: a code point the face lacks is drawn with the first
 *    font that has it (Noto's script fonts, DejaVu, FreeSans, ...; found
 *    by file name like the theme's font, no fontconfig), in runs;
 *  - shaping (harfbuzz, when built with it): Arabic joining, Indic
 *    clusters, combining marks, right to left within a run.
 * Plain Latin keeps the simple per-character path (and its pixels): the
 * callers ask shape_needed() first. Runs are laid out in logical order (no
 * bidi reordering across runs). */
#ifndef PANO_SHAPE_H
#define PANO_SHAPE_H
#include <stdbool.h>
#include <ft2build.h>
#include FT_FREETYPE_H

struct shaped {
	FT_Face face;     /* the face to load it from (set to the size asked) */
	unsigned gi;      /* glyph index in that face */
	int dx, dy;       /* offset from the pen, 26.6 (dy: up) */
	int adv;          /* pen advance, 26.6 */
};

/* any code point from U+0300 (combining marks) on */
bool shape_needed(const char *utf8);
/* the glyphs of utf8 at px; *out is malloc'ed; the count */
int shape(FT_Face face, int px, const char *utf8, struct shaped **out);
#endif
