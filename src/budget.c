/* Panorama: the GPU memory budget. See budget.h.
 *
 * The numbers are the whole GPU's (panorama-status: nvidia-smi or amdgpu
 * sysfs), not only ours: other programs count too, which is what matters
 * when memory runs out. Tile mode is what saves memory: the app reallocates
 * its buffers at tile size. A snapshot keeps the big buffers. One step per
 * tick, so the numbers can follow before the next. */
#include <stdlib.h>
#include <wlr/util/log.h>
#include "budget.h"
#include "system.h"

static double env_frac(const char *name, double def) {
	const char *v = getenv(name);
	double f = v ? atof(v) : 0;
	return f > 0 && f < 1 ? f : def;
}

static bool candidate(struct pano_server *server, struct pano_window *w) {
	return w->mapped && !w->budget_tile && w->render == RENDER_DEFAULT &&
		w != w->sh->focus && w != w->sh->fullscreen;
}

void budget_tick(struct pano_server *server) {
	static uint64_t last;
	uint64_t now = now_ms();
	if (now - last < 4000) return;
	last = now;
	const struct sys_monitor *m = system_monitor();
	if (!m->has_gpu || m->vram_total_mb <= 0 || server->cpu_render) return;
	double used = m->vram_used_mb / m->vram_total_mb;
	double high = env_frac("PANORAMA_VRAM_HIGH", 0.85), low = env_frac("PANORAMA_VRAM_LOW", 0.70);
	struct pano_window *w, *pick = NULL;
	if (used > high && server->default_render != RENDER_TILE) {
		wl_list_for_each(w, &server->windows, link) {
			if (candidate(server, w) && (!pick || w->used_ms < pick->used_ms)) pick = w;
		}
		if (!pick) return;
		pick->budget_tile = true;
		wlr_log(WLR_INFO, "budget: GPU memory %.0f%% > %.0f%%: %s goes to tile size", used * 100, high * 100,
			win_app_id(pick) ? win_app_id(pick) : "?");
	} else if (used < low) {
		wl_list_for_each(w, &server->windows, link) {
			if (w->budget_tile && (!pick || w->used_ms > pick->used_ms)) pick = w;
		}
		if (!pick) return;
		pick->budget_tile = false;
		wlr_log(WLR_INFO, "budget: GPU memory %.0f%% < %.0f%%: %s gets its full size back", used * 100, low * 100,
			win_app_id(pick) ? win_app_id(pick) : "?");
	} else {
		return;
	}
	shell_arrange(server);
}
