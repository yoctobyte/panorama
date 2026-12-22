/* Panorama: accessibility. See a11y.h. */
#define _DEFAULT_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wlr/util/log.h>
#include "a11y.h"
#include "system.h"

static struct {
	uint64_t checked;    /* when we last looked for a reader */
	bool running;
} A;

static uint64_t ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

/* run argv without a shell, output to nowhere. wait: its exit status;
 * else it is handed to init (a double fork, as spawn() does: no zombies) */
static int run(char *const argv[], bool wait) {
	pid_t pid = fork();
	if (pid == 0) {
		setsid();
		int null = open("/dev/null", O_RDWR);
		if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
		signal(SIGCHLD, SIG_DFL);
		if (!wait && fork() != 0) _exit(0);
		execvp(argv[0], argv);
		_exit(127);
	}
	if (pid <= 0) return 1;
	int st = 0;
	waitpid(pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

void a11y_init(void) {
	/* apps find at-spi on the session bus; nothing may have turned it off */
	unsetenv("NO_AT_BRIDGE");
	const char *g = getenv("GTK_A11Y");
	if (g && !strcmp(g, "none")) unsetenv("GTK_A11Y");
}

static bool reader_running(void) {
	if (A.checked && ms() - A.checked < 2000) return A.running;
	A.checked = ms();
	char *argv[] = { "pgrep", "-x", "-u", NULL, "orca", NULL };
	char uid[16];
	snprintf(uid, sizeof(uid), "%d", (int)getuid());
	argv[3] = uid;
	A.running = run(argv, true) == 0;
	return A.running;
}

bool a11y_reader(void) {
	if (getenv("PANORAMA_A11Y_SAY")) return true;   /* tests: speak without a reader */
	return reader_running();
}

void a11y_toggle_reader(struct pano_server *server) {
	if (a11y_reader()) {
		char uid[16];
		snprintf(uid, sizeof(uid), "%d", (int)getuid());
		char *argv[] = { "pkill", "-x", "-u", uid, "orca", NULL };
		run(argv, true);
		A.running = false;
		A.checked = ms();
		/* Qt apps started from now on: no need to keep at-spi on for them */
		unsetenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON");
		notice(server, "Screen reader off");
		wlr_log(WLR_INFO, "a11y: screen reader off");
		return;
	}
	if (!tool_exists("orca")) {
		notice(server, "No screen reader installed (Orca: sudo apt install orca)");
		return;
	}
	setenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON", "1", 1);   /* Qt apps talk to at-spi too */
	char *argv[] = { "orca", "--replace", NULL };
	run(argv, false);
	A.running = true;
	A.checked = ms();
	notice(server, "Screen reader on (MOD+Alt+S turns it off)");
	wlr_log(WLR_INFO, "a11y: screen reader on (orca)");
}

void a11y_say(const char *text) {
	if (!text || !*text || !a11y_reader()) return;
	const char *out = getenv("PANORAMA_A11Y_SAY");   /* tests: a file instead of a voice */
	if (out && *out) {
		FILE *f = fopen(out, "a");
		if (f) { fprintf(f, "%s\n", text); fclose(f); }
		return;
	}
	if (!tool_exists("spd-say")) return;
	char *argv[] = { "spd-say", "-C", NULL };   /* the one before stops */
	run(argv, true);
	char *say[] = { "spd-say", "--", (char *)text, NULL };
	run(say, false);
}

bool a11y_high_contrast(void) {
	if (getenv("PANORAMA_NO_GNOME_A11Y")) return false;
	FILE *p = popen("gsettings get org.gnome.desktop.a11y.interface high-contrast 2>/dev/null", "r");
	if (!p) return false;
	char out[32] = "";
	if (!fgets(out, sizeof(out), p)) out[0] = 0;
	pclose(p);
	return !strncmp(out, "true", 4);
}
