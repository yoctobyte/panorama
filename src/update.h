/* Panorama: update in place, keeping the layout (IDEAS 100). See update.c. */
#ifndef PANO_UPDATE_H
#define PANO_UPDATE_H

#include <stdbool.h>
#include <stddef.h>

struct pano_server;
struct pano_window;

void update_init(struct pano_server *server, char **argv);
/* MOD+U / SIGUSR2: try the new build, save, close the apps, go over */
void update_request(struct pano_server *server);
/* at the very end of main: exec the new build when an update asked for it */
void update_exec(struct pano_server *server);
/* in the new build: start the saved apps (PANORAMA_RESTORE) */
bool update_restoring(void);
void update_restore(struct pano_server *server);
/* a new window: put it back where it was; true: placed */
bool update_place(struct pano_window *win);
/* an app's command line, quoted for sh */
bool proc_command(int pid, char *out, size_t n);

#endif
