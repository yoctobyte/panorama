/* panorama-prio: Panorama's priority helper (a separate process: talking
 * to systemd is no work for the compositor).
 *
 * The app in front gets more CPU and disk time than the rest; apps out of
 * sight get less. Apps that Panorama starts run in their own systemd user
 * scope (panorama.slice/panorama-app-*.scope); this helper sets the
 * scope's CPUWeight and IOWeight. No root needed: the user's own manager
 * owns these scopes. Apps not in such a scope are left alone.
 *
 * Requests on stdin, one per line:
 *   prio <pid> front|visible|hidden
 *   gone <pid>
 * Answers on stdout (for the log): "set <unit> <weight>" or "skip <pid>".
 *
 * At start, memory (IDEAS 91): a runaway app must not freeze the desktop.
 * panorama.slice gets MemoryHigh (the apps together are slowed down and
 * reclaimed before the whole machine is) and systemd-oomd may kill an app
 * scope under pressure; apps also start with a higher oom_score_adj than
 * Panorama (spawn in main.c), so the kernel's last resort picks an app. */
#define _DEFAULT_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAXP 256
static struct { int pid; char unit[128]; int weight; } procs[MAXP];

static int weight_of(const char *level) {
	if (!strcmp(level, "front")) return 400;
	if (!strcmp(level, "visible")) return 100;
	return 25;   /* hidden, asleep */
}

/* its scope, if Panorama started it: the last part of its cgroup path */
static int unit_of(int pid, char *unit, size_t n) {
	char path[64], line[512];
	snprintf(path, sizeof(path), "/proc/%d/cgroup", pid);
	FILE *f = fopen(path, "r");
	if (!f) return 0;
	int ok = 0;
	while (fgets(line, sizeof(line), f)) {
		if (strncmp(line, "0::", 3) || !strstr(line, "/panorama.slice/")) continue;
		line[strcspn(line, "\n")] = 0;
		const char *last = strrchr(line, '/');
		if (last && strstr(last, ".scope")) {
			snprintf(unit, n, "%s", last + 1);
			ok = 1;
		}
	}
	fclose(f);
	return ok;
}

static void run_quiet(char *const argv[]) {
	pid_t pid = fork();
	if (pid == 0) {
		int null = open("/dev/null", 1);
		if (null >= 0) { dup2(null, 1); dup2(null, 2); }
		execvp(argv[0], argv);
		_exit(127);
	}
	int st = 1;
	if (pid > 0) waitpid(pid, &st, 0);
	printf("memory %s\n", WIFEXITED(st) && WEXITSTATUS(st) == 0 ? "limits set on panorama.slice" : "limits not set (no user manager?)");
}

static void set_weight(const char *unit, int w) {
	char cpu[32], io[32];
	snprintf(cpu, sizeof(cpu), "CPUWeight=%d", w);
	snprintf(io, sizeof(io), "IOWeight=%d", w);
	pid_t pid = fork();
	if (pid == 0) {
		int null = open("/dev/null", 1);
		if (null >= 0) { dup2(null, 1); dup2(null, 2); }
		execlp("systemctl", "systemctl", "--user", "set-property", "--runtime", unit, cpu, io, (char *)NULL);
		_exit(127);
	}
	if (pid > 0) waitpid(pid, NULL, 0);
}

/* One scope may hold several apps (started by one script): it gets the
 * weight of the best placed of them. */
static struct { char unit[128]; int weight; } units[MAXP];

static void unit_update(const char *unit) {
	int w = 0;
	for (int i = 0; i < MAXP; i++) {
		if (procs[i].pid && !strcmp(procs[i].unit, unit) && procs[i].weight > w) w = procs[i].weight;
	}
	int u, free_u = -1;
	for (u = 0; u < MAXP; u++) {
		if (units[u].unit[0] && !strcmp(units[u].unit, unit)) break;
		if (!units[u].unit[0] && free_u < 0) free_u = u;
	}
	if (u == MAXP) {
		if (!w || free_u < 0) return;
		u = free_u;
		snprintf(units[u].unit, sizeof(units[u].unit), "%s", unit);
		units[u].weight = 0;
	}
	if (!w) { units[u].unit[0] = 0; return; }   /* none left: forget it */
	if (w == units[u].weight) return;
	units[u].weight = w;
	set_weight(unit, w);
	printf("set %s %d\n", unit, w);
}

static int slot(int pid, int make) {
	int free_slot = -1;
	for (int i = 0; i < MAXP; i++) {
		if (procs[i].pid == pid) return i;
		if (!procs[i].pid && free_slot < 0) free_slot = i;
	}
	if (!make || free_slot < 0) return -1;
	procs[free_slot].pid = pid;
	procs[free_slot].unit[0] = 0;
	procs[free_slot].weight = 0;
	return free_slot;
}

int main(void) {
	signal(SIGPIPE, SIG_IGN);
	setvbuf(stdout, NULL, _IOLBF, 0);
	const char *high = getenv("PANORAMA_APPS_MEMORY");   /* e.g. 80%, 12G; "off" */
	if (!high || !*high) high = "90%";
	if (strcmp(high, "off")) {
		char mh[64];
		snprintf(mh, sizeof(mh), "MemoryHigh=%s", high);
		char *argv[] = { "systemctl", "--user", "set-property", "--runtime", "panorama.slice",
			mh, "ManagedOOMMemoryPressure=kill", NULL };
		run_quiet(argv);
	}
	char line[256];
	while (fgets(line, sizeof(line), stdin)) {
		int pid;
		char level[16];
		if (sscanf(line, "prio %d %15s", &pid, level) == 2 && pid > 1) {
			int i = slot(pid, 1);
			if (i < 0) continue;
			if (!procs[i].unit[0] && !unit_of(pid, procs[i].unit, sizeof(procs[i].unit))) {
				printf("skip %d\n", pid);
				procs[i].pid = 0;
				continue;
			}
			procs[i].weight = weight_of(level);
			unit_update(procs[i].unit);
		} else if (sscanf(line, "gone %d", &pid) == 1) {
			int i = slot(pid, 0);
			if (i >= 0) {
				char unit[128];
				snprintf(unit, sizeof(unit), "%s", procs[i].unit);
				procs[i].pid = 0;
				if (unit[0]) unit_update(unit);
			}
		}
	}
	return 0;
}
