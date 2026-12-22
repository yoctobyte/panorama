/* Panorama: helper processes (TECH: no monolith).
 *
 * What gathers data (status probes, /proc, icon files, the file index)
 * runs in its own small process, talking to the compositor in text lines
 * over a socket. A crash or hang there costs a "-" in the UI, never the
 * desktop: the helper is restarted with a growing pause (1 s .. 30 s). */
#ifndef PANO_HELPER_H
#define PANO_HELPER_H

#include <stdbool.h>
#include <wayland-server-core.h>

struct helper;
typedef void (*helper_line_fn)(const char *line, void *data);
typedef void (*helper_state_fn)(bool up, void *data);

/* name: the binary, looked for next to panorama, then in PATH */
struct helper *helper_start(struct wl_event_loop *loop, const char *name,
	helper_line_fn on_line, helper_state_fn on_state, void *data);
/* a line to the helper (newline added); dropped if it is down or busy
 * (then false) */
bool helper_send(struct helper *h, const char *line);
bool helper_up(struct helper *h);

#endif
