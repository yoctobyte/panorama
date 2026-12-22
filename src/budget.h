/* Panorama: the GPU memory budget (IDEAS 71). */
#ifndef PANO_BUDGET_H
#define PANO_BUDGET_H

#include "panorama.h"

/* Every few seconds: past the budget, the least used app (following the
 * default render mode) is told its tile size, so it gives back memory;
 * well under it, they get their full size back, most recently used first. */
void budget_tick(struct pano_server *server);

#endif
