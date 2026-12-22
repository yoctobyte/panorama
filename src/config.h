/* Panorama: settings (IDEAS 73, 80). ~/.config/panorama/config, lines of
 * "key = value"; the settings tile (MOD+,) cycles each through the
 * options found on this machine and saves at once. */
#ifndef PANO_CONFIG_H
#define PANO_CONFIG_H

#include <stdbool.h>
#include <wlr/render/pass.h>
#include "panorama.h"

enum setting {
	SET_TERMINAL, SET_FILES, SET_NETWORK, SET_AUDIO, SET_MONITOR,
	SET_RENDER, SET_HELP_START, SET_MONITOR_START, SET_UNPACK,
	SET_LAYOUT, SET_AUTO_LEVEL, SET_CLOCK_APP, SET_THEME, SET_CANVAS,
	SET_BIG_BLOCKS, SET_CHILDREN, SET_WORKSPACES, SET_LOCK_SUSPEND, SET_COUNT,
};

void config_init(struct pano_server *server);
const char *config_get(enum setting s);
/* the known terminals, in order of preference; NULL past the end */
const char *config_terminal(int i);
bool config_yes(enum setting s);
/* the user chose it (in the file), rather than the default */
bool config_given(enum setting s);
/* a command for a file or folder, quoted for the shell */
void config_open_cmd(const char *path, char *out, size_t n);
/* start the app chosen for a setting (terminal apps in the terminal) */
void config_run(enum setting s);

void settings_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
bool settings_click(struct pano_server *server, double x, double y);

#endif
