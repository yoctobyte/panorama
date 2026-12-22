/* Panorama: the monitor tile (IDEAS 77, MOD+I): CPU, memory, GPU and
 * network over the last two minutes. A grid cell like the clock; the
 * numbers come from the panorama-status helper. */
#include <math.h>
#include <stdio.h>
#include "monitor.h"
#include "system.h"
#include "ui.h"
#include "config.h"

static void graph(struct wlr_render_pass *pass, struct wlr_box b, const float *ring, const struct sys_monitor *m,
		double max, uint32_t color, double ox, double oy) {
	ui_rect(pass, b, ox, oy, theme_color("monitor.graph.bg"));
	int n = m->n < MON_N ? m->n : MON_N;
	if (n == 0) return;
	double bw = (double)b.width / MON_N;
	for (int i = 0; i < n; i++) {
		int slot = (m->head - i + MON_N) % MON_N;
		double v = ring[slot] / max;
		v = v < 0 ? 0 : v > 1 ? 1 : v;
		int h = (int)lround(v * b.height);
		if (h <= 0) continue;
		int x = b.x + b.width - (int)lround((i + 1) * bw);
		ui_rect(pass, (struct wlr_box){ x, b.y + b.height - h, (int)ceil(bw), h }, ox, oy, color);
	}
}

static const char *rate(double bps, char *buf, size_t n) {
	if (bps >= 1e6) snprintf(buf, n, "%.1f MB/s", bps / 1e6);
	else if (bps >= 1e3) snprintf(buf, n, "%.0f kB/s", bps / 1e3);
	else snprintf(buf, n, "%.0f B/s", bps);
	return buf;
}

bool monitor_click(struct pano_server *server, double x, double y) {
	struct pano_tile *t = &server->shell->tiles[TILE_MONITOR];
	if (!t->shown || !(x >= t->rect.x && x < t->rect.x + t->rect.w && y >= t->rect.y && y < t->rect.y + t->rect.h)) return false;
	config_run(SET_MONITOR);   /* the full task manager */
	return true;
}

void monitor_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	struct pano_tile *t = &server->shell->tiles[TILE_MONITOR];
	if (!t->shown) return;
	struct pano_rect r = t->rect;
	struct wlr_box b = { (int)lround(r.x), (int)lround(r.y), (int)lround(r.w), (int)lround(r.h) };
	ui_widget(pass, b, ox, oy, r.h / 1080.0, "monitor", WK_PANEL, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ b.x, b.y, b.width, (int)fmax(2, r.h / 180) }, ox, oy, theme_color("monitor.panel.accent"));
	const struct sys_monitor *m = system_monitor();
	struct sys_status st;
	system_get(&st);
	double pad = r.h * 0.05;
	int px = (int)fmax(9, r.h / 22);
	int x = (int)lround(r.x + pad), y = (int)lround(r.y + pad);
	ui_text(pass, "Monitor", (int)lround(px * 1.5), theme_color("monitor.title.fg"), x, y, ox, oy, 0, false);
	if (!st.up || m->n == 0) {
		ui_text(pass, "-  (the status helper is not running)", px, theme_color("monitor.empty.fg"), x, y + px * 3, ox, oy, b.width - 2 * (int)pad, false);
		return;
	}
	int now = m->head;
	struct row { const char *name; const float *ring; double max; uint32_t color; char val[64]; } rows[4];
	int nr = 0;
	char a[32], c[32];
	rows[nr] = (struct row){ "CPU", m->cpu, 100, theme_color("monitor.panel.accent"), "" };
	snprintf(rows[nr++].val, 64, "%.0f%%", m->cpu[now]);
	rows[nr] = (struct row){ "Memory", m->mem, 100, theme_color("monitor.graph.memory"), "" };
	snprintf(rows[nr++].val, 64, "%.1f / %.0f GB", m->mem_used_mb / 1024, m->mem_total_mb / 1024);
	if (m->has_gpu) {
		rows[nr] = (struct row){ "GPU", m->gpu, 100, theme_color("monitor.graph.gpu"), "" };
		snprintf(rows[nr++].val, 64, "%.0f%%  ·  %.1f / %.0f GB", m->gpu[now], m->vram_used_mb / 1024, m->vram_total_mb / 1024);
	}
	/* network: scaled to the busiest second shown */
	double peak = 1;
	for (int i = 0; i < m->n; i++) peak = fmax(peak, fmax(m->rx[i], m->tx[i]));
	rows[nr] = (struct row){ "Network", m->rx, peak, theme_color("monitor.graph.network"), "" };
	snprintf(rows[nr++].val, 64, "down %s  ·  up %s", rate(m->rx[now], a, sizeof(a)), rate(m->tx[now], c, sizeof(c)));
	double top = y + px * 2.6, rowh = (r.y + r.h - pad - top) / nr;
	for (int i = 0; i < nr; i++) {
		int ry = (int)lround(top + i * rowh);
		ui_text(pass, rows[i].name, px, theme_color("monitor.row.fg"), x, ry, ox, oy, 0, false);
		int vw = ui_text(pass, rows[i].val, px, theme_color("monitor.row.fg_dim"), x + (int)(px * 5.5), ry, ox, oy, b.width - 2 * (int)pad - (int)(px * 5.5), false);
		(void)vw;
		struct wlr_box gb = { x, ry + (int)lround(px * 1.5), b.width - 2 * (int)pad, (int)lround(rowh - px * 1.9) };
		if (gb.height > 2) graph(pass, gb, rows[i].ring, m, rows[i].max, rows[i].color, ox, oy);
	}
}
