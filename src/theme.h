/* Panorama: themes (IDEAS 105, docs/THEMING.md).
 *
 * A theme is a folder with theme.yaml (a YAML subset: nested maps, lists,
 * quoted or plain scalars, comments). Every value has a key in the schema
 * (theme.c, `panorama-theme schema`); what a theme leaves out comes from
 * the theme it inherits and in the end from the built-in "panorama"
 * theme, which is today's look.
 *
 * Component keys fall back to their role: "menu.surface" not set by the
 * theme -> the theme's "color.surface" -> the built-in "menu.surface". So a
 * theme can restyle everything with a handful of roles, and still tune one
 * component.
 *
 * A theme may also ask for behaviour (behaviour.*) and places (skin.*)
 * Panorama does not have yet: those are recorded as wishes, reported
 * (`panorama-theme wants`), and Panorama does what it does today.
 *
 * Pure C, no wlroots: the compositor, the apps and panorama-theme share it. */
#ifndef PANO_THEME_H
#define PANO_THEME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Load by name (searched, see theme.c) or by folder path. On failure the
 * built-in theme stays and false is returned (an issue says why). */
bool theme_load(const char *name_or_dir);
const char *theme_name(void);
const char *theme_dir(void);          /* "" for the built-in theme */
/* bumps on every load: drawing code can cache on it */
unsigned theme_generation(void);

/* values; key as in the schema, e.g. "menu.surface", "size.text" */
uint32_t theme_color(const char *key);              /* ARGB */
double theme_size(const char *key);                 /* px at 1080 lines */
double theme_num(const char *key);
const char *theme_str(const char *key);             /* never NULL */
bool theme_is(const char *key, const char *value);
/* lists: count and items (e.g. frame.buttons) */
int theme_list_count(const char *key);
/* item i of a list of colours (icon.fallback_palette); false: none or not a colour */
bool theme_list_color(const char *key, int i, uint32_t *out);
const char *theme_list_item(const char *key, int i, char *buf, int n);

/* the key is in the schema (a widget key with a state the widget lacks
 * is not); the theme decides it (itself, or a key it follows) */
bool theme_known(const char *key);
bool theme_has(const char *key);

/* paints: a colour, a gradient (a list of two colours) or an image */
enum paint_kind { PAINT_SOLID, PAINT_GRADIENT, PAINT_IMAGE };
struct theme_paint {
	enum paint_kind kind;
	uint32_t a, b;            /* solid: a; gradient: a -> b */
	bool vertical;            /* gradient top -> bottom (else left -> right) */
	char image[512];          /* a full path */
};
struct theme_paint theme_paint(const char *key);
/* an image key (a widget's .image): the full path, "" when not set */
const char *theme_image(const char *key, char *buf, size_t n);
/* installed here (apps.*): a GTK theme ("Name" or "Name:variant"), a
 * cursor theme, an icon theme; "" is not */
bool theme_gtk_installed(const char *name);
bool theme_cursor_installed(const char *name);
bool theme_icons_installed(const char *name);

/* behaviour (IDEAS 105, decision 2): the value in effect. A wish the
 * theme made that Panorama cannot do yet gives today's value. */
const char *theme_behaviour(const char *key);

/* places (skin): where a component lives */
enum container { CONT_EDGE, CONT_DOCK, CONT_POPUP, CONT_TILE, CONT_APP, CONT_NONE };
enum side { SIDE_NONE, SIDE_NORTH, SIDE_SOUTH, SIDE_EAST, SIDE_WEST, SIDE_CENTRE };
struct place {
	enum container container;
	enum side side;
	char part[24];            /* top | bottom | left | right | middle | "" */
	double size;              /* a dock's thickness, px at 1080; 0: default */
	char host[32];            /* in another component (taskbar, topbar); "" */
};
/* the place in effect (a wish not supported yet: today's place) */
struct place theme_place(const char *component);

/* issues and wishes found while loading: level 0 info, 1 warning
 * (unknown key, not supported yet), 2 error (bad value, parse error) */
enum { THEME_INFO, THEME_WARN, THEME_ERROR, THEME_WISH };
typedef void (*theme_issue_fn)(int level, const char *text, void *data);
int theme_issues(theme_issue_fn fn, void *data);   /* returns the count */
int theme_wish_count(void);

/* for panorama-theme: every resolved value, the schema with docs */
void theme_dump(FILE *f);
void theme_schema(FILE *f);
/* the WCAG contrast ratio of two colours (1..21) */
double theme_contrast(uint32_t fg, uint32_t bg);

/* the folders theme_load reads (for live reload): count, i-th */
int theme_source_count(void);
const char *theme_source(int i);

#endif
