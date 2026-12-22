# Text shaping with harfbuzz

Created: 2026-11-28
Ideas: -
Blocked-by: -
Owner: -
Summary: Only if a label ever needs shaping (scripts beyond Latin).

From TODO.md.

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 built (src/shape.c, used by text.c and the apps' client.c): text with a code point from U+0300 on goes through it, plain Latin keeps the old path and pixels. Font fallback by runs (Noto script fonts, Noto CJK, DejaVu, FreeSans, Unifont; found by file name through font_find, loaded once when first needed; PANORAMA_NO_FALLBACK=1 turns it off), each run shaped by harfbuzz (optional at build time: -DHAVE_HARFBUZZ when pkg-config finds it). Seen: Arabic joined right to left, Devanagari conjuncts, CJK, on the win95 taskbar. Not done: bidi reordering across runs (mixed Arabic and Latin in one label keeps logical order). tests/shape.sh.
