/* panorama-index: Panorama's index helper (a separate process: walking
 * the home folder and parsing desktop files is no work for the
 * compositor).
 *
 * Requests on stdin: "apps", "files". Each writes its list to a file in
 * the runtime dir (written aside, then renamed) and answers
 * "apps <n>" / "files <n>". Formats, one entry per line:
 *   apps:  id \t name \t generic name \t keywords \t exec \t icon
 *   files: path
 * Tabs and newlines inside fields become spaces. */
#define _DEFAULT_SOURCE
#include <dirent.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../index_files.h"

struct app {
	char id[128], name[96], generic[96], keywords[256], exec[512], icon[256];
};
static struct app *apps;
static int napps, capps;

static void clean(char *s) {
	for (; *s; s++) if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' ';
}

static void read_app(const char *dir, const char *file) {
	char id[128];
	snprintf(id, sizeof(id), "%s", file);
	char *dot = strstr(id, ".desktop");
	if (!dot) return;
	*dot = 0;
	for (int i = 0; i < napps; i++) if (strcmp(apps[i].id, id) == 0) return;   /* first wins */
	char path[1024];
	snprintf(path, sizeof(path), "%s/%s", dir, file);
	FILE *f = fopen(path, "r");
	if (!f) return;
	struct app a = {0};
	snprintf(a.id, sizeof(a.id), "%s", id);
	bool in = false, app = false, hide = false, term = false;
	char line[1024];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] == '[') { in = strcmp(line, "[Desktop Entry]") == 0; continue; }
		if (!in) continue;
		char *v = strchr(line, '=');
		if (!v) continue;
		*v++ = 0;
		if (!strcmp(line, "Type")) app = !strcmp(v, "Application");
		else if (!strcmp(line, "Name")) snprintf(a.name, sizeof(a.name), "%s", v);
		else if (!strcmp(line, "GenericName")) snprintf(a.generic, sizeof(a.generic), "%s", v);
		else if (!strcmp(line, "Keywords")) snprintf(a.keywords, sizeof(a.keywords), "%s", v);
		else if (!strcmp(line, "Icon")) snprintf(a.icon, sizeof(a.icon), "%s", v);
		else if (!strcmp(line, "NoDisplay") || !strcmp(line, "Hidden")) hide |= !strcmp(v, "true");
		else if (!strcmp(line, "Terminal")) term = !strcmp(v, "true");
		else if (!strcmp(line, "Exec")) {
			char *o = a.exec; size_t left = sizeof(a.exec) - 1;
			for (char *p = v; *p && left; p++) {
				if (*p == '%' && p[1]) { p++; continue; }   /* field codes */
				*o++ = *p; left--;
			}
			*o = 0;
		}
	}
	fclose(f);
	if (!app || !a.name[0] || !a.exec[0]) return;
	if (hide) a.name[0] = 0;   /* keep the id so lower dirs cannot bring it back */
	if (term) {
		char e[512];
		snprintf(e, sizeof(e), "%s -e %s", getenv("PANORAMA_TERM") ? getenv("PANORAMA_TERM") : "foot", a.exec);
		snprintf(a.exec, sizeof(a.exec), "%s", e);
	}
	if (napps == capps) {
		capps = capps ? capps * 2 : 256;
		apps = realloc(apps, capps * sizeof(*apps));
	}
	apps[napps++] = a;
}

static int do_apps(const char *out) {
	napps = 0;
	const char *home = getenv("HOME");
	char dirs[6][512];
	int nd = 0;
	if (home) {
		snprintf(dirs[nd++], 512, "%s/.local/share/applications", home);
		snprintf(dirs[nd++], 512, "%s/.local/share/flatpak/exports/share/applications", home);
	}
	snprintf(dirs[nd++], 512, "/var/lib/flatpak/exports/share/applications");
	snprintf(dirs[nd++], 512, "/usr/local/share/applications");
	snprintf(dirs[nd++], 512, "/usr/share/applications");
	snprintf(dirs[nd++], 512, "/var/lib/snapd/desktop/applications");
	for (int d = 0; d < nd; d++) {
		DIR *dir = opendir(dirs[d]);
		if (!dir) continue;
		struct dirent *e;
		while ((e = readdir(dir))) {
			if (e->d_name[0] != '.') read_app(dirs[d], e->d_name);
		}
		closedir(dir);
	}
	char tmp[1100];
	snprintf(tmp, sizeof(tmp), "%s.%d", out, (int)getpid());
	FILE *f = fopen(tmp, "w");
	if (!f) return -1;
	int n = 0;
	for (int i = 0; i < napps; i++) {
		struct app *a = &apps[i];
		if (!a->name[0]) continue;
		clean(a->name); clean(a->generic); clean(a->keywords); clean(a->exec); clean(a->icon);
		fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\n", a->id, a->name, a->generic, a->keywords, a->exec, a->icon);
		n++;
	}
	if (fclose(f) != 0 || rename(tmp, out) != 0) { unlink(tmp); return -1; }
	return n;
}

/* Breadth first: the top levels are always in, however big the tree. */
static int do_files(const char *out) {
	const char *root = getenv("HOME");
	if (!root) return -1;
	char tmp[1100];
	snprintf(tmp, sizeof(tmp), "%s.%d", out, (int)getpid());
	FILE *f = fopen(tmp, "w");
	if (!f) return -1;
	int cap = 1024, head = 0, tail = 0, n = 0;
	struct { char *path; int depth; } *q = malloc(cap * sizeof(*q));
	q[tail].path = strdup(root); q[tail++].depth = 0;
	while (head < tail && n < INDEX_MAX_FILES) {
		char *dir = q[head].path;
		int depth = q[head++].depth;
		DIR *d = opendir(dir);
		struct dirent *e;
		while (d && (e = readdir(d)) && n < INDEX_MAX_FILES) {
			if (e->d_name[0] == '.' || !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "snap")) continue;
			if (strchr(e->d_name, '\n')) continue;
			char path[1024];
			if (snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= (int)sizeof(path)) continue;
			fprintf(f, "%s\n", path);
			n++;
			bool isdir = e->d_type == DT_DIR;
			if (e->d_type == DT_UNKNOWN) {
				struct stat st;
				isdir = lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
			}
			if (isdir && depth < 3) {
				if (tail == cap) { cap *= 2; q = realloc(q, cap * sizeof(*q)); }
				q[tail].path = strdup(path); q[tail++].depth = depth + 1;
			}
		}
		if (d) closedir(d);
		free(dir);
	}
	while (head < tail) free(q[head++].path);
	free(q);
	if (fclose(f) != 0 || rename(tmp, out) != 0) { unlink(tmp); return -1; }
	return n;
}

int main(void) {
	signal(SIGPIPE, SIG_DFL);
	char apps_path[1024], files_path[1024];
	index_path("apps", apps_path, sizeof(apps_path));
	index_path("files", files_path, sizeof(files_path));
	char line[256];
	while (fgets(line, sizeof(line), stdin)) {
		line[strcspn(line, "\n")] = 0;
		if (!strcmp(line, "apps")) printf("apps %d\n", do_apps(apps_path));
		else if (!strcmp(line, "files")) printf("files %d\n", do_files(files_path));
		fflush(stdout);
	}
	return 0;
}
