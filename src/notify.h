/* Panorama: notifications (IDEAS 78) and the tray (79), each a grid tile
 * like the clock. The D-Bus side is the panorama-bus helper process. */
#ifndef PANO_NOTIFY_H
#define PANO_NOTIFY_H

#include <stdbool.h>
#include <wlr/render/pass.h>
#include "panorama.h"

void notify_init(struct pano_server *server);
void notify_tick(struct pano_server *server);
void notify_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
bool notify_click(struct pano_server *server, double x, double y, bool secondary);
/* for the east bar: how many notifications are waiting */
int notify_count(void);
/* the notifications app (98), or the built-in tile without it; autom: a
 * notification came in */
void notify_open(struct pano_server *server, bool autom);
bool notify_note(int i, unsigned *id, int *urgency, long *wall, const char **app, const char **summary,
	const char **body, bool *has_default, const char **icon);
/* dismiss <id> | invoke <id> | clear */
void notify_command(const char *verb, unsigned id);
/* the settings portal's values: "setting\tns\tkey\ttype\tvalue" lines
 * (panorama-bus serves them when it owns the session's names) */
void notify_settings(const char *block);
/* whether our notification server runs (not nested under another desktop) */
bool notify_own(void);
/* the tray, for the east bar */
int notify_tray_count(void);
void notify_tray_item(int i, const char **icon, const char **label, bool *attention);
/* a click on tray item i (a dock's tray): activate, or its menu */
void notify_tray_activate(struct pano_server *server, int i, double x, double y, bool secondary);
/* a tray icon's own menu (78): asked for by a right click, drawn on top */
void notify_menu_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy);
bool notify_menu_open(void);
void notify_menu_close(void);

#endif
