/* panorama-status: Panorama's status helper (a separate process: a bug
 * here costs a "-" in the UI, never the desktop).
 *
 * Reads requests on stdin, writes lines on stdout:
 *   net <wifi 0|1> <text>       vol <pct> <muted 0|1>    bright <pct>
 *   bat <pct> <state>           power <mask: 1 poweroff, 2 reboot, 4 suspend, 8 hibernate>
 *   cpu <pct>   mem <used MB> <total MB>   netio <rx B/s> <tx B/s>
 *   gpu <util %> <used MB> <total MB>
 *   proc <pid> <cpu %> <rss MB>              (answer to "pids 1 2 3")
 * Requests: "pids <pid>...", "refresh".
 * Providers: nmcli, wpctl, brightnessctl, nvidia-smi when installed;
 * /proc and /sys. What is missing is not reported. */
#define _DEFAULT_SOURCE
#include <dirent.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static bool has_nmcli, has_wpctl, has_bright, has_systemctl, has_nvsmi;

static bool tool_exists(const char *name) {
	const char *path = getenv("PATH");
	char buf[4096];
	snprintf(buf, sizeof(buf), "%s", path ? path : "/usr/bin:/bin");
	for (char *save = NULL, *d = strtok_r(buf, ":", &save); d; d = strtok_r(NULL, ":", &save)) {
		char p[1024];
		snprintf(p, sizeof(p), "%s/%s", d, name);
		if (access(p, X_OK) == 0) return true;
	}
	return false;
}

static bool run_line(const char *cmd, char *out, size_t n) {
	FILE *f = popen(cmd, "r");
	if (!f) return false;
	bool ok = fgets(out, (int)n, f) != NULL;
	pclose(f);
	if (ok) out[strcspn(out, "\n")] = 0;
	return ok;
}

static uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* ---- quick settings (every 3 s) ---- */

static void probe_net(void) {
	if (!has_nmcli) return;
	FILE *f = popen("nmcli -t -f TYPE,STATE,CONNECTION dev 2>/dev/null", "r");
	if (!f) return;
	char line[256], type[32] = "", conn[128] = "";
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\n")] = 0;
		char *save = NULL;
		char *a = strtok_r(line, ":", &save), *b = strtok_r(NULL, ":", &save), *c = strtok_r(NULL, "", &save);
		if (!a || !b || strcmp(b, "connected") || !strcmp(a, "loopback") || !strcmp(a, "bridge")) continue;
		if (!type[0]) {
			snprintf(type, sizeof(type), "%s", a);
			snprintf(conn, sizeof(conn), "%s", c ? c : "");
		}
	}
	pclose(f);
	if (!type[0]) {
		printf("net 0 Offline\n");
	} else if (!strcmp(type, "wifi")) {
		char sig[256] = "";
		run_line("nmcli -t -f ACTIVE,SIGNAL dev wifi list --rescan no 2>/dev/null | grep '^yes' | head -1", sig, sizeof(sig));
		char *p = strchr(sig, ':');
		printf("net 1 Wi-Fi  %s%s%s%s\n", conn, p ? "  " : "", p ? p + 1 : "", p ? "%" : "");
	} else {
		printf("net 0 %s  %s\n", !strcmp(type, "ethernet") ? "Wired" : type, conn);
	}
}

static void probe_volume(void) {
	if (!has_wpctl) return;
	char line[128];
	double v;
	if (run_line("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null", line, sizeof(line)) &&
			sscanf(line, "Volume: %lf", &v) == 1) {
		printf("vol %d %d\n", (int)(v * 100 + 0.5), strstr(line, "MUTED") != NULL);
	}
}

static void probe_brightness(void) {
	if (!has_bright) return;
	char line[256];
	if (!run_line("brightnessctl -m -c backlight 2>/dev/null", line, sizeof(line))) return;
	char *p = line;
	for (int i = 0; i < 3 && p; i++) p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL;
	int pct;
	if (p && sscanf(p, "%d%%", &pct) == 1) printf("bright %d\n", pct);
}

static void probe_battery(void) {
	DIR *d = opendir("/sys/class/power_supply");
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char p[512], v[64] = "";
		snprintf(p, sizeof(p), "/sys/class/power_supply/%s/type", e->d_name);
		FILE *f = fopen(p, "r");
		if (!f) continue;
		bool bat = fgets(v, sizeof(v), f) && !strncmp(v, "Battery", 7);
		fclose(f);
		if (!bat) continue;
		int cap = -1;
		char state[32] = "";
		snprintf(p, sizeof(p), "/sys/class/power_supply/%s/capacity", e->d_name);
		if ((f = fopen(p, "r"))) { if (fscanf(f, "%d", &cap) != 1) cap = -1; fclose(f); }
		snprintf(p, sizeof(p), "/sys/class/power_supply/%s/status", e->d_name);
		if ((f = fopen(p, "r"))) { if (fgets(state, sizeof(state), f)) state[strcspn(state, "\n")] = 0; fclose(f); }
		if (cap >= 0) printf("bat %d %s\n", cap, state);
		break;
	}
	closedir(d);
}

/* ---- the monitor (every second) ---- */

static unsigned long long cpu_total0, cpu_idle0, rx0, tx0;
static uint64_t net_ms0;

static void sample_cpu_mem_net(void) {
	FILE *f = fopen("/proc/stat", "r");
	if (f) {
		unsigned long long v[10] = {0};
		if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) >= 4) {
			unsigned long long total = 0, idle = v[3] + v[4];
			for (int i = 0; i < 8; i++) total += v[i];
			if (cpu_total0 && total > cpu_total0) {
				printf("cpu %.1f\n", 100.0 * (1.0 - (double)(idle - cpu_idle0) / (double)(total - cpu_total0)));
			}
			cpu_total0 = total;
			cpu_idle0 = idle;
		}
		fclose(f);
	}
	if ((f = fopen("/proc/meminfo", "r"))) {
		char k[64];
		unsigned long long val, total = 0, avail = 0;
		while (fscanf(f, "%63s %llu %*s", k, &val) == 2) {
			if (!strcmp(k, "MemTotal:")) total = val;
			if (!strcmp(k, "MemAvailable:")) avail = val;
		}
		fclose(f);
		if (total) printf("mem %llu %llu\n", (total - avail) / 1024, total / 1024);
	}
	if ((f = fopen("/proc/net/dev", "r"))) {
		char line[512];
		unsigned long long rx = 0, tx = 0;
		while (fgets(line, sizeof(line), f)) {
			char *c = strchr(line, ':');
			if (!c) continue;
			*c = 0;
			char *name = line;
			while (*name == ' ') name++;
			if (!strcmp(name, "lo")) continue;
			unsigned long long r, t;
			if (sscanf(c + 1, "%llu %*u %*u %*u %*u %*u %*u %*u %llu", &r, &t) == 2) { rx += r; tx += t; }
		}
		fclose(f);
		uint64_t ms = now_ms();
		if (net_ms0 && ms > net_ms0 && rx >= rx0 && tx >= tx0) {
			double s = (ms - net_ms0) / 1000.0;
			printf("netio %.0f %.0f\n", (rx - rx0) / s, (tx - tx0) / s);
		}
		rx0 = rx; tx0 = tx; net_ms0 = ms;
	}
}

static void sample_gpu(void) {
	if (has_nvsmi) {
		char line[256];
		int util, used, total;
		if (run_line("nvidia-smi --query-gpu=utilization.gpu,memory.used,memory.total --format=csv,noheader,nounits 2>/dev/null",
				line, sizeof(line)) && sscanf(line, "%d, %d, %d", &util, &used, &total) == 3) {
			printf("gpu %d %d %d\n", util, used, total);
		}
		return;
	}
	/* amdgpu and friends */
	DIR *d = opendir("/sys/class/drm");
	struct dirent *e;
	while (d && (e = readdir(d))) {
		if (strncmp(e->d_name, "card", 4) || strchr(e->d_name, '-')) continue;
		char p[512];
		int util = -1;
		unsigned long long used = 0, total = 0;
		snprintf(p, sizeof(p), "/sys/class/drm/%s/device/gpu_busy_percent", e->d_name);
		FILE *f = fopen(p, "r");
		if (!f) continue;
		if (fscanf(f, "%d", &util) != 1) util = -1;
		fclose(f);
		snprintf(p, sizeof(p), "/sys/class/drm/%s/device/mem_info_vram_used", e->d_name);
		if ((f = fopen(p, "r"))) { if (fscanf(f, "%llu", &used) != 1) used = 0; fclose(f); }
		snprintf(p, sizeof(p), "/sys/class/drm/%s/device/mem_info_vram_total", e->d_name);
		if ((f = fopen(p, "r"))) { if (fscanf(f, "%llu", &total) != 1) total = 0; fclose(f); }
		if (util >= 0) printf("gpu %d %llu %llu\n", util, used >> 20, total >> 20);
		break;
	}
	if (d) closedir(d);
}

/* ---- per-app process trees ---- */

struct proc { int pid, ppid; unsigned long long ticks; long rss; };
#define MAX_TRACK 256
static struct { int pid; unsigned long long ticks; uint64_t ms; } prev[MAX_TRACK];
static int nprev;

static int read_procs(struct proc **out) {
	int cap = 1024, n = 0;
	struct proc *ps = malloc(cap * sizeof(*ps));
	DIR *d = opendir("/proc");
	struct dirent *e;
	while (d && (e = readdir(d))) {
		if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
		char path[64], buf[1024];
		snprintf(path, sizeof(path), "/proc/%s/stat", e->d_name);
		FILE *f = fopen(path, "r");
		if (!f) continue;
		size_t len = fread(buf, 1, sizeof(buf) - 1, f);
		fclose(f);
		buf[len] = 0;
		char *rp = strrchr(buf, ')');
		if (!rp) continue;
		struct proc p = { .pid = atoi(e->d_name) };
		unsigned long ut = 0, st = 0;
		long rss = 0;
		if (sscanf(rp + 2, "%*c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu %*d %*d %*d %*d %*d %*d %*u %*u %ld",
				&p.ppid, &ut, &st, &rss) != 4) continue;
		p.ticks = ut + st;
		p.rss = rss;
		if (n == cap) { cap *= 2; ps = realloc(ps, cap * sizeof(*ps)); }
		ps[n++] = p;
	}
	if (d) closedir(d);
	*out = ps;
	return n;
}

static void answer_pids(char *list) {
	int want[MAX_TRACK], nw = 0;
	for (char *save = NULL, *t = strtok_r(list, " ", &save); t && nw < MAX_TRACK; t = strtok_r(NULL, " ", &save)) {
		int p = atoi(t);
		if (p > 1) want[nw++] = p;
	}
	if (!nw) return;
	struct proc *ps;
	int n = read_procs(&ps);
	double clk = (double)sysconf(_SC_CLK_TCK);
	long page_kb = sysconf(_SC_PAGESIZE) / 1024;
	uint64_t ms = now_ms();
	for (int w = 0; w < nw; w++) {
		unsigned long long ticks = 0;
		long rss = 0;
		/* every process whose ancestors include the app */
		for (int i = 0; i < n; i++) {
			int p = i;
			for (int depth = 0; p >= 0 && depth < 32; depth++) {
				if (ps[p].pid == want[w]) { ticks += ps[i].ticks; rss += ps[i].rss; break; }
				if (ps[p].ppid <= 1) break;
				int q = -1;
				for (int j = 0; j < n; j++) if (ps[j].pid == ps[p].ppid) { q = j; break; }
				p = q;
			}
		}
		double cpu = 0;
		int k;
		for (k = 0; k < nprev && prev[k].pid != want[w]; k++) {}
		if (k < nprev && ms > prev[k].ms && ticks >= prev[k].ticks) {
			cpu = (ticks - prev[k].ticks) / clk / ((ms - prev[k].ms) / 1000.0) * 100.0;
		}
		if (k == nprev && nprev < MAX_TRACK) nprev++;
		if (k < MAX_TRACK) { prev[k].pid = want[w]; prev[k].ticks = ticks; prev[k].ms = ms; }
		printf("proc %d %.1f %.0f\n", want[w], cpu, rss * page_kb / 1024.0);
	}
	free(ps);
}

/* what the power buttons can do here (97): panorama-power, next to us */
static int power_mask(void) {
	char self[4096], cmd[4200], out[256] = "";
	ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
	if (n <= 0) return has_systemctl ? 3 : 0;
	self[n] = 0;
	char *slash = strrchr(self, '/');
	if (slash) *slash = 0;
	snprintf(cmd, sizeof(cmd), "'%s/panorama-power' check 2>/dev/null || panorama-power check 2>/dev/null", self);
	FILE *f = popen(cmd, "r");
	if (!f) return 0;
	if (!fgets(out, sizeof(out), f)) out[0] = 0;
	pclose(f);
	int m = 0;
	if (strstr(out, "poweroff")) m |= 1;
	if (strstr(out, "reboot")) m |= 2;
	if (strstr(out, "suspend")) m |= 4;
	if (strstr(out, "hibernate")) m |= 8;
	return m;
}

int main(void) {
	signal(SIGCHLD, SIG_DFL);   /* inherited SIG_IGN would break pclose */
	signal(SIGPIPE, SIG_DFL);   /* the compositor gone: we go too */
	setvbuf(stdout, NULL, _IOFBF, 1 << 16);
	has_nmcli = tool_exists("nmcli");
	has_wpctl = tool_exists("wpctl");
	has_bright = tool_exists("brightnessctl");
	has_systemctl = tool_exists("systemctl");
	has_nvsmi = tool_exists("nvidia-smi");
	printf("power %d\n", power_mask());
	uint64_t t_settings = 0, t_monitor = 0, t_gpu = 0;
	char line[8192];
	size_t len = 0;
	for (;;) {
		uint64_t now = now_ms();
		if (now - t_monitor >= 1000) { sample_cpu_mem_net(); t_monitor = now; }
		if (now - t_gpu >= 2000) { sample_gpu(); t_gpu = now; }
		if (now - t_settings >= 3000) {
			probe_net(); probe_volume(); probe_brightness(); probe_battery();
			t_settings = now;
		}
		fflush(stdout);
		struct pollfd pfd = { .fd = 0, .events = POLLIN };
		if (poll(&pfd, 1, 250) > 0) {
			if (len >= sizeof(line) - 1) len = 0;
			ssize_t n = read(0, line + len, sizeof(line) - 1 - len);
			if (n <= 0) return 0;   /* the compositor is gone */
			len += n;
			line[len] = 0;
			char *start = line, *nl;
			while ((nl = strchr(start, '\n'))) {
				*nl = 0;
				if (!strncmp(start, "pids", 4)) answer_pids(start + 4);
				else if (!strcmp(start, "refresh")) t_settings = 0;
				start = nl + 1;
			}
			len = strlen(start);
			memmove(line, start, len);
		}
	}
}
