/* Panorama: text beyond Latin. See shape.h. */
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "shape.h"
#include "fontpath.h"
#ifdef HAVE_HARFBUZZ
#include <hb.h>
#include <hb-ft.h>
#endif

bool shape_needed(const char *utf8) {
	/* U+0300 and up start with a lead byte of 0xCC or more */
	for (const unsigned char *p = (const unsigned char *)utf8; *p; p++)
		if (*p >= 0xcc) return true;
	return false;
}

/* the fallbacks, in order: script fonts first (they look right), then the
 * broad ones; each looked for once, when a code point first needs it */
static const char *const families[] = {
	"NotoSansArabic", "NotoNaskhArabic", "NotoSansHebrew", "NotoSansDevanagari",
	"NotoSansBengali", "NotoSansTamil", "NotoSansTelugu", "NotoSansGujarati",
	"NotoSansGurmukhi", "NotoSansKannada", "NotoSansMalayalam", "NotoSansThai",
	"NotoSansLao", "NotoSansKhmer", "NotoSansMyanmar", "NotoSansSinhala",
	"NotoSansEthiopic", "NotoSansGeorgian", "NotoSansArmenian", "NotoSansSymbols",
	"NotoSansSymbols2", "NotoSansMath", "NotoSansCJK", "NotoSansCJKsc", "DroidSansFallbackFull",
	"DejaVuSans", "FreeSans", "FreeSerif", "Unifont", NULL,
};
#define NF (sizeof(families) / sizeof(families[0]) - 1)
static FT_Face fb[NF];
static bool tried[NF];

static FT_Face fallback(FT_Library lib, unsigned cp) {
	for (unsigned i = 0; i < NF; i++) {
		if (!tried[i]) {
			tried[i] = true;
			char p[PATH_MAX];
			if (getenv("PANORAMA_NO_FALLBACK") || !font_find(families[i], NULL, p, sizeof(p)) ||
					FT_New_Face(lib, p, 0, &fb[i])) fb[i] = NULL;
		}
		if (fb[i] && FT_Get_Char_Index(fb[i], cp)) return fb[i];
	}
	return NULL;
}

static uint32_t next_cp(const unsigned char **p) {
	const unsigned char *s = *p;
	uint32_t c = *s++;
	int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
	if (extra) c &= 0x3f >> extra;
	while (extra-- && (*s & 0xc0) == 0x80) c = (c << 6) | (*s++ & 0x3f);
	*p = s;
	return c;
}

/* goes with whatever run it is in: spaces, ASCII punctuation, marks, joiners */
static bool neutral(uint32_t c) {
	return (c < 0x80 && !((c | 0x20) >= 'a' && (c | 0x20) <= 'z') && !(c >= '0' && c <= '9')) ||
		(c >= 0x300 && c < 0x370) || c == 0x200c || c == 0x200d || c == 0x640 ||
		(c >= 0x64b && c <= 0x65f) || (c >= 0xfe00 && c <= 0xfe0f);
}

static FT_Face face_for(FT_Face main, FT_Face cur, uint32_t c) {
	if (cur && neutral(c) && FT_Get_Char_Index(cur, c)) return cur;
	if (FT_Get_Char_Index(main, c)) return main;
	if (cur && FT_Get_Char_Index(cur, c)) return cur;
	FT_Face f = fallback(main->glyph->library, c);
	return f ? f : main;   /* nobody has it: the main face's box */
}

static int grow(struct shaped **g, int *cap, int need) {
	if (need <= *cap) return 1;
	int nc = *cap ? *cap * 2 : 32;
	while (nc < need) nc *= 2;
	struct shaped *ng = realloc(*g, (size_t)nc * sizeof(**g));
	if (!ng) return 0;
	*g = ng;
	*cap = nc;
	return 1;
}

/* one run [off, off+len) of utf8 in face f */
static void run(FT_Face f, int px, const char *utf8, int off, int len, struct shaped **g, int *n, int *cap) {
	FT_Set_Pixel_Sizes(f, 0, (FT_UInt)px);
#ifdef HAVE_HARFBUZZ
	hb_font_t *hf = hb_ft_font_create_referenced(f);
	if (hf) {
		hb_ft_font_set_load_flags(hf, FT_LOAD_TARGET_LIGHT);   /* as the glyphs are drawn */
		hb_buffer_t *b = hb_buffer_create();
		hb_buffer_add_utf8(b, utf8, -1, (unsigned)off, len);   /* the whole text as context */
		hb_buffer_guess_segment_properties(b);   /* script, language, direction */
		hb_shape(hf, b, NULL, 0);
		unsigned k = 0;
		hb_glyph_info_t *info = hb_buffer_get_glyph_infos(b, &k);
		hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(b, &k);
		if (grow(g, cap, *n + (int)k))
			for (unsigned i = 0; i < k; i++)
				(*g)[(*n)++] = (struct shaped){ f, info[i].codepoint, pos[i].x_offset, pos[i].y_offset, pos[i].x_advance };
		hb_buffer_destroy(b);
		hb_font_destroy(hf);
		return;
	}
#endif
	/* no harfbuzz: one glyph per code point, the font's own advances */
	const unsigned char *p = (const unsigned char *)utf8 + off, *e = p + len;
	while (p < e) {
		unsigned gi = FT_Get_Char_Index(f, next_cp(&p));
		if (FT_Load_Glyph(f, gi, FT_LOAD_TARGET_LIGHT) || !grow(g, cap, *n + 1)) continue;
		(*g)[(*n)++] = (struct shaped){ f, gi, 0, 0, (int)f->glyph->advance.x };
	}
}

int shape(FT_Face face, int px, const char *utf8, struct shaped **out) {
	struct shaped *g = NULL;
	int n = 0, cap = 0;
	const unsigned char *s = (const unsigned char *)utf8, *p = s;
	FT_Face cur = NULL;
	int start = 0;
	while (*p) {
		int at = (int)(p - s);
		FT_Face f = face_for(face, cur, next_cp(&p));
		if (f != cur) {
			if (cur) run(cur, px, utf8, start, at - start, &g, &n, &cap);
			cur = f;
			start = at;
		}
	}
	if (cur) run(cur, px, utf8, start, (int)(p - s) - start, &g, &n, &cap);
	FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
	*out = g;
	return n;
}
