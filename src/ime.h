/* Panorama: input methods (text-input-v3, input-method-v2). See ime.c. */
#ifndef PANO_IME_H
#define PANO_IME_H
#include <stdbool.h>
#include <stdint.h>
struct pano_server;
struct wlr_keyboard;
void ime_init(struct pano_server *server);
/* true: the input method has the key (it grabs the keyboard) */
bool ime_key(struct wlr_keyboard *kb, uint32_t time, uint32_t keycode, uint32_t state);
bool ime_modifiers(struct wlr_keyboard *kb);
/* the input method's candidate popups, if w has the text field in focus:
 * surfaces at window-surface coordinates (drawn with the window) */
struct pano_window;
struct timespec;
#include <wlr/types/wlr_compositor.h>
void ime_for_each_popup_surface(struct pano_window *w, wlr_surface_iterator_func_t it, void *data);
void ime_popups_frame_done(const struct timespec *now);
#endif
