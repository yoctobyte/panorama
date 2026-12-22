/* shape.c with a Latin-only main font: Arabic and Devanagari come from
 * fallback fonts; Arabic letters join (lam alef: one ligature); Latin
 * needs none of it. Prints ok/FAIL lines. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/shape.h"
int main(int argc, char **argv) {
	FT_Library ft; FT_Face face;
	if (argc < 2 || FT_Init_FreeType(&ft) || FT_New_Face(ft, argv[1], 0, &face)) { puts("skip shape: no font"); return 0; }
	FT_Set_Pixel_Sizes(face, 0, 20);
	int fail = 0, n;
	struct shaped *g;
	if (shape_needed("Panorama window") || !shape_needed("e\xcc\x81") || !shape_needed("\xd8\xb3")) { puts("FAIL shape_needed"); fail = 1; }
	else puts("ok   only text beyond Latin takes this path");
	/* "Hi नमस्ते": Latin from the main font, Devanagari from another */
	n = shape(face, 20, "Hi \xe0\xa4\xa8\xe0\xa4\xae\xe0\xa4\xb8\xe0\xa5\x8d\xe0\xa4\xa4\xe0\xa5\x87", &g);
	int other = 0, boxes = 0;
	for (int i = 0; i < n; i++) { if (g[i].face != face) other++; if (!g[i].gi) boxes++; }
	if (n > 3 && g[0].face == face && other && !boxes) puts("ok   fallback: Devanagari from another font, Latin from the main one, no boxes");
	else { printf("FAIL fallback: %d glyphs, %d from others, %d boxes\n", n, other, boxes); fail = 1; }
	free(g);
#ifdef HAVE_HARFBUZZ
	FT_Face ar = NULL;
	n = shape(face, 20, "\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85", &g);   /* salaam */
	if (n > 0) ar = g[n - 1].face;
	unsigned iso = ar ? FT_Get_Char_Index(ar, 0x0633) : 0;
	unsigned last = n > 0 ? g[n - 1].gi : 0;   /* right to left: seen is drawn last */
	free(g);
	if (ar && ar != face && last && last != iso) puts("ok   Arabic: a fallback font; seen joined, right to left");
	else { printf("FAIL Arabic joining: %d glyphs, last %u, isolated %u\n", n, last, iso); fail = 1; }
	n = shape(face, 20, "\xd9\x84\xd8\xa7", &g);   /* lam alef */
	free(g);
	if (n == 1) puts("ok   Arabic: lam alef is one ligature");
	else { printf("FAIL lam alef: %d glyphs\n", n); fail = 1; }
#else
	puts("skip shaping checks: built without harfbuzz");
#endif
	return fail;
}
