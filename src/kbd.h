/* Panorama: keyboard layouts (feature-keyboard-layouts, IDEAS 110).
 * The layouts: "keyboard_layouts = us,de(nodeadkeys)" (and
 * "keyboard_options = caps:ctrl_modifier") in ~/.config/panorama/config;
 * else GNOME's input sources (org.gnome.desktop.input-sources, its xkb
 * ones); else XKB_DEFAULT_* from the environment, as before. All are
 * groups of one keymap, so every keyboard (and Xwayland) switches at
 * once: MOD+Shift+Space. */
#ifndef PANO_KBD_H
#define PANO_KBD_H

#include <stdbool.h>
#include <xkbcommon/xkbcommon.h>
#include "panorama.h"

/* the keymap for a new keyboard (a reference: unref it) and the group it starts in */
struct xkb_keymap *kbd_keymap(void);
int kbd_group(void);
/* the next layout on every keyboard; a notice says which */
void kbd_next(struct pano_server *server);
/* the current layout's name ("us", "us(alt-intl)"), and how many */
const char *kbd_name(void);
int kbd_count(void);

#endif
