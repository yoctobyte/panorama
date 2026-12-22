/* Panorama: the theme in the compositor (105). See theme_live.c. */
#ifndef PANO_THEME_LIVE_H
#define PANO_THEME_LIVE_H

struct pano_server;
void theme_start(struct pano_server *server);
void theme_switch(struct pano_server *server, const char *name);

#endif
