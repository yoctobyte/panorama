/* Panorama: the screen lock (feature-users): ext-session-lock-v1, so any
 * Wayland locker works (swaylock, gtklock, waylock, hyprlock). While
 * locked nothing but the locker's surfaces is drawn or gets input; if the
 * locker dies the screen stays locked (a plain screen that says so, and
 * MOD+L starts a locker again). Lock: MOD+L, the power popup, the start
 * menu. Switch user: locks first, then asks the display manager (GDM's
 * CreateTransientDisplay, LightDM's dm-tool) for its greeter. */
#ifndef PANO_LOCK_H
#define PANO_LOCK_H
#include <stdbool.h>
#include <stdint.h>
#include <wlr/render/pass.h>
#include "panorama.h"

void lock_init(struct pano_server *server);
bool lock_active(void);
/* start a locker; then (may be NULL): a command run once the screen is locked */
void lock_start(struct pano_server *server, const char *then);
/* a locker is installed / a display manager can switch users */
bool lock_available(void);
const char *lock_switch_cmd(void);
void lock_switch_user(struct pano_server *server);
/* while locked: draw this output's lock surface (or the plain screen); true if locked */
bool lock_render(struct pano_server *server, struct wlr_render_pass *pass, struct wlr_output *output, double ox, double oy);
void lock_frame_done(struct wlr_output *output, struct timespec *now, bool committed);
void lock_output_changed(struct wlr_output *output, bool gone);
/* while locked: the pointer and the keys go to the lock surface; true if locked */
bool lock_pointer(struct pano_server *server, uint32_t time);
bool lock_keyboard_focus(struct pano_server *server);
#endif
