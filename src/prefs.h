/* Panorama: an app's size and place, remembered (17, 21). See prefs.c. */
#ifndef PANO_PREFS_H
#define PANO_PREFS_H
#include <stdbool.h>
#include <wlr/util/box.h>
#include "panorama.h"
void prefs_learn(const char *app_id, struct pano_rect r, struct wlr_box sb);
void prefs_pin(const char *app_id, bool on, struct pano_rect r, struct wlr_box sb);
bool prefs_pinned(const char *app_id);
bool prefs_get(const char *app_id, struct wlr_box sb, struct pano_rect *out);
/* the window's free place, learnt (free layout only) */
void prefs_learn_window(struct pano_window *w);
#endif
