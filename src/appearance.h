/* Panorama: a theme's apps.* for the apps Panorama starts, and its own
 * pointer (IDEAS 105). See appearance.c. */
#ifndef PANO_APPEARANCE_H
#define PANO_APPEARANCE_H

struct pano_server;
/* after every theme load */
void appearance_apply(struct pano_server *server);

#endif
