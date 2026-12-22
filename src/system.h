/* Panorama: system status and actions for quick settings (75), the
 * monitor (77) and per-app stats (76). The probing is done by the
 * panorama-status helper process (src/helpers/status.c): a bug there
 * never takes the desktop down. What is missing is hidden. */
#ifndef PANO_SYSTEM_H
#define PANO_SYSTEM_H

#include <stdbool.h>
#include "panorama.h"

struct sys_status {
	bool net_ok; char net[128];          /* "Wi-Fi  home  72%" / "Wired  ..." / "Offline" */
	bool net_wifi;
	bool vol_ok; int vol; bool muted;     /* percent */
	bool bright_ok; int bright;
	bool bat_ok; int bat; char bat_state[32];
	int can_power;                        /* 1 poweroff, 2 reboot, 4 suspend, 8 hibernate (97) */
	bool up;                              /* the helper runs */
};

/* the monitor: the last MON_N seconds */
#define MON_N 120
struct sys_monitor {
	int n, head;                          /* samples, next slot */
	float cpu[MON_N], mem[MON_N], rx[MON_N], tx[MON_N], gpu[MON_N], vram[MON_N];
	double mem_total_mb, vram_total_mb, mem_used_mb, vram_used_mb;
	bool has_gpu;
};

enum sys_action {
	SYS_VOLUME_SET, SYS_VOLUME_STEP, SYS_MUTE,
	SYS_BRIGHT_SET, SYS_BRIGHT_STEP,
	SYS_NET_SETTINGS, SYS_AUDIO_SETTINGS,
	SYS_SUSPEND, SYS_REBOOT, SYS_POWEROFF, SYS_HIBERNATE,
};

void system_init(struct pano_server *server);
const struct sys_monitor *system_monitor(void);
/* ask for per-app stats; the answers land in the windows */
void system_ask_pids(const char *list);
void system_get(struct sys_status *out);
/* arg: a percent for _SET, a signed step for _STEP */
void system_action(enum sys_action a, int arg);
bool tool_exists(const char *name);

#endif
