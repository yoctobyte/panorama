#define _DEFAULT_SOURCE   /* d_type */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "fontpath.h"

/* the first file under dir whose name ends in tail (depth-limited) */
static bool find_font(const char *dir, const char *tail, char *out, size_t n, int depth) {
	DIR *d = depth < 4 ? opendir(dir) : NULL;
	if (!d) return false;
	struct dirent *e;
	bool ok = false;
	size_t tl = strlen(tail);
	while (!ok && (e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char p[PATH_MAX];
		snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
		size_t l = strlen(e->d_name);
		if (l > tl && !strcmp(e->d_name + l - tl, tail) && access(p, R_OK) == 0) {
			snprintf(out, n, "%s", p);
			ok = true;
		} else if (e->d_type == DT_DIR || e->d_type == DT_UNKNOWN) {
			ok = find_font(p, tail, out, n, depth + 1);
		}
	}
	closedir(d);
	return ok;
}

bool font_path(char *out, size_t n, bool *searched) {
	const char *want = getenv("PANORAMA_FONT");
	if (searched) *searched = false;
	if (want && !strcmp(want, "none")) return false;
	const char *paths[] = {
		want,
		"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
		"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
		"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
		"/usr/share/fonts/TTF/DejaVuSans.ttf",
		"/usr/share/fonts/noto/NotoSans-Regular.ttf",        /* Alpine */
		"/usr/share/fonts/dejavu/DejaVuSans.ttf",
		"/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
	};
	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
		if (paths[i] && *paths[i] && access(paths[i], R_OK) == 0) {
			snprintf(out, n, "%s", paths[i]);
			return true;
		}
	}
	if (searched) *searched = true;
	return find_font("/usr/share/fonts", "Sans-Regular.ttf", out, n, 0) ||
		find_font("/usr/share/fonts", ".ttf", out, n, 0);
}

/* lower case letters and digits only, up to a '[' (variable fonts) */
static void norm(const char *in, char *out, size_t n) {
	size_t k = 0;
	for (; *in && *in != '[' && k + 1 < n; in++)
		if (isalnum((unsigned char)*in)) out[k++] = (char)tolower((unsigned char)*in);
	out[k] = 0;
}

static int score(const char *file, const char *fam) {
	const char *dot = strrchr(file, '.');
	if (!dot || (strcasecmp(dot, ".ttf") && strcasecmp(dot, ".otf") && strcasecmp(dot, ".ttc"))) return 0;
	char base[256], b[256];
	snprintf(base, sizeof(base), "%.*s", (int)(dot - file), file);
	norm(base, b, sizeof(b));
	size_t fl = strlen(fam);
	if (strncmp(b, fam, fl)) return 0;
	const char *rest = b + fl;
	if (!*rest || !strcmp(rest, "regular")) return 3;
	if (!strcmp(rest, "r") || !strcmp(rest, "book") || !strcmp(rest, "normal")) return 2;
	return 0;
}

static void best_in(const char *dir, const char *fam, char *out, size_t n, int *best, int depth) {
	DIR *d = depth < 4 && *best < 3 ? opendir(dir) : NULL;
	if (!d) return;
	struct dirent *e;
	while (*best < 3 && (e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char p[PATH_MAX];
		snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
		if (e->d_type == DT_DIR || (e->d_type == DT_UNKNOWN && !strchr(e->d_name, '.'))) {
			best_in(p, fam, out, n, best, depth + 1);
			continue;
		}
		int sc = score(e->d_name, fam);
		if (sc > *best && access(p, R_OK) == 0) {
			*best = sc;
			snprintf(out, n, "%s", p);
		}
	}
	closedir(d);
}

bool font_find(const char *want, const char *theme_dir, char *out, size_t n) {
	if (!want || !*want) return false;
	char p[PATH_MAX];
	if (strchr(want, '/')) {
		if (want[0] == '/') snprintf(p, sizeof(p), "%s", want);
		else if (theme_dir && *theme_dir) snprintf(p, sizeof(p), "%s/%s", theme_dir, want);
		else return false;
		if (access(p, R_OK)) return false;
		snprintf(out, n, "%s", p);
		return true;
	}
	char fam[128];
	norm(want, fam, sizeof(fam));
	if (!*fam) return false;
	const char *home = getenv("HOME"), *xdg = getenv("XDG_DATA_HOME");
	char dirs[6][PATH_MAX];
	int nd = 0;
	if (theme_dir && *theme_dir) snprintf(dirs[nd++], PATH_MAX, "%s", theme_dir);
	if (xdg && *xdg) snprintf(dirs[nd++], PATH_MAX, "%s/fonts", xdg);
	else if (home && *home) snprintf(dirs[nd++], PATH_MAX, "%s/.local/share/fonts", home);
	if (home && *home) snprintf(dirs[nd++], PATH_MAX, "%s/.fonts", home);
	snprintf(dirs[nd++], PATH_MAX, "/usr/local/share/fonts");
	snprintf(dirs[nd++], PATH_MAX, "/usr/share/fonts");
	int best = 0;
	for (int i = 0; i < nd && best < 3; i++) best_in(dirs[i], fam, out, n, &best, 0);
	return best > 0;
}

bool font_for(const char *want, const char *theme_dir, char *out, size_t n, bool *searched) {
	const char *env = getenv("PANORAMA_FONT");
	if (searched) *searched = false;
	if (env && *env) return font_path(out, n, searched);
	if (font_find(want, theme_dir, out, n)) return true;
	return font_path(out, n, searched);
}
