/* Panorama's own apps (clock, help: IDEAS 86): a tiny Wayland client.
 * One window, drawn on the CPU into shared memory, freetype text, clicks;
 * and the grid state ($PANORAMA_STATE, IDEAS 89), so an app knows whether
 * it is in front or a tile and lays itself out for that. No toolkit: small,
 * and pxx can build it. The drawing is plain pixels, so another backend (X)
 * can come later without touching the apps. */
#ifndef PANO_APP_CLIENT_H
#define PANO_APP_CLIENT_H

#include <stdbool.h>
#include <stdint.h>
#include "../widget.h"

struct app {
	/* the buffer to draw into, ARGB, w x h (the size Panorama asked for) */
	uint32_t *px;
	int w, h;
	/* where Panorama shows it (from the state API; "" until known) */
	char state[16];         /* front | tile | shared | maximized | fullscreen | window | hidden */
	int tile_w, tile_h;     /* its size on screen */
	bool focus;
	const char *modkey;     /* "Super" or "Alt" */
	void *data;
};

struct app_ops {
	void (*draw)(struct app *a);
	void (*click)(struct app *a, int x, int y, int button);   /* buffer coordinates */
	int tick_ms;            /* redraw at least this often; 0: only on change */
	const char *watch;      /* the state request; NULL: "watch self" */
	void (*line)(struct app *a, const char *line);   /* other state lines (notes, gone ...) */
};

/* runs until the window is closed; returns the exit status */
int app_run(const char *app_id, const char *title, const struct app_ops *ops, void *data);
void app_redraw(struct app *a);
/* a line to the state API (on the watching connection) */
void app_send(const char *line);
void app_quit(void);
bool app_front(const struct app *a);   /* in front, maximized or full screen: the big view */

/* Shared theme widgets on this app's pixel buffer. */
struct canvas *app_canvas(struct app *a, struct canvas *c);
void app_widget(struct app *a, const char *comp, enum widget_kind kind, enum wstate state,
	int x, int y, int w, int h);

/* drawing (clipped to the buffer) */
void app_fill(struct app *a, int x, int y, int w, int h, uint32_t argb);
/* text with its top at y; returns the width; max_w > 0 clips */
int app_text(struct app *a, int x, int y, int px, uint32_t argb, const char *s, int max_w);
int app_text_width(const char *s, int px);

/* start a program (sh -c), detached; a terminal program in the user's terminal */
void app_launch(const char *cmd);
void app_launch_in_terminal(const char *cmd);

#endif
