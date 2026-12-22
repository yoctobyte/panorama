/* panorama-theme: check, dump and explain themes (IDEAS 105).
 *   panorama-theme check NAME|DIR   problems and wishes; exit 1 on errors
 *   panorama-theme wants NAME|DIR   only the wishes Panorama cannot do yet
 *   panorama-theme dump NAME|DIR    every value in effect, as YAML
 *   panorama-theme schema           every key, its default and role
 *   panorama-theme list             the themes found */
#define _DEFAULT_SOURCE
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../theme.h"

static int errors, shown;
static const char *only;

static void print(int level, const char *text, void *data) {
	static const char *const tag[] = { "info ", "warn ", "ERROR", "wish " };
	if (only && level != THEME_WISH) return;
	if (level == THEME_ERROR) errors++;
	shown++;
	printf("%s %s\n", tag[level], text);
}

static void list_dir(const char *dir) {
	DIR *d = opendir(dir);
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char p[4096];
		snprintf(p, sizeof(p), "%s/%s/theme.yaml", dir, e->d_name);
		if (access(p, R_OK) == 0) printf("%-16s %s/%s\n", e->d_name, dir, e->d_name);
	}
	closedir(d);
}

int main(int argc, char **argv) {
	const char *cmd = argc > 1 ? argv[1] : "", *name = argc > 2 ? argv[2] : "panorama";
	if (!strcmp(cmd, "schema")) { theme_schema(stdout); return 0; }
	if (!strcmp(cmd, "list")) {
		char p[4096];
		const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
		if (xdg && *xdg) snprintf(p, sizeof(p), "%s/panorama/themes", xdg);
		else snprintf(p, sizeof(p), "%s/.config/panorama/themes", home ? home : "");
		list_dir(p);
		char exe[4096];
		ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
		if (n > 0) { exe[n] = 0; char *s = strrchr(exe, '/'); if (s) { strcpy(s, "/themes"); list_dir(exe); } }
#ifdef PANO_THEMES_SRC
		list_dir(PANO_THEMES_SRC);
#endif
		return 0;
	}
	if (strcmp(cmd, "check") && strcmp(cmd, "dump") && strcmp(cmd, "wants")) {
		fprintf(stderr, "usage: panorama-theme check|wants|dump NAME|DIR, schema, list\n");
		return 2;
	}
	bool ok = theme_load(name);
	if (!strcmp(cmd, "dump")) { theme_dump(stdout); return ok ? 0 : 1; }
	if (!strcmp(cmd, "wants")) only = "wish";
	theme_issues(print, NULL);
	if (!strcmp(cmd, "check"))
		printf("%s: %s (%s), %d wish%s Panorama cannot do yet\n", errors || !ok ? "not ok" : "ok", theme_name(),
			*theme_dir() ? theme_dir() : "built-in", theme_wish_count(), theme_wish_count() == 1 ? "" : "es");
	return errors || !ok ? 1 : 0;
}
