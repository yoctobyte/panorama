/* Panorama: accessibility (feature-accessibility, IDEAS 111).
 * MOD+Alt+S starts or stops the screen reader (Orca), as in GNOME. Apps
 * reach it through at-spi themselves; Panorama's own parts (notices, the
 * search selection, the bars by keyboard) are spoken through
 * speech-dispatcher (spd-say) while a screen reader runs. */
#ifndef PANO_A11Y_H
#define PANO_A11Y_H

#include <stdbool.h>
#include "panorama.h"

void a11y_init(void);
/* a screen reader runs (ours or one started elsewhere) */
bool a11y_reader(void);
void a11y_toggle_reader(struct pano_server *server);
/* say it, when a screen reader runs; the newest cuts the one before */
void a11y_say(const char *text);
/* GNOME's high contrast is on (org.gnome.desktop.a11y.interface) */
bool a11y_high_contrast(void);

#endif
