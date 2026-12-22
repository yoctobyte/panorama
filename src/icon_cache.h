/* Panorama: where the icon helper leaves pixels for the compositor.
 * Shared by src/icon.c and src/helpers/icons.c. */
#ifndef PANO_ICON_CACHE_H
#define PANO_ICON_CACHE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_MAX_ICON 1024

static inline void icon_cache_dir(char *out, size_t n) {
	const char *run = getenv("XDG_RUNTIME_DIR");
	if (run && *run) snprintf(out, n, "%s/panorama-icons", run);
	else snprintf(out, n, "/tmp/panorama-icons-%d", (int)getuid());
	mkdir(out, 0700);
}

/* the name to ask for: in a theme's icon theme (IDEAS 105) when it names
 * one; paths and pictures (note:..) as they are */
static inline const char *icon_key(const char *name, const char *icon_theme, char *buf, size_t n) {
	if (!icon_theme || !*icon_theme || strchr(icon_theme, '/') || strchr(icon_theme, ' ') ||
			name[0] == '/' || strchr(name, '/') || strchr(name, ':')) return name;
	snprintf(buf, n, "%s/%s", icon_theme, name);
	return buf;
}

static inline void icon_cache_path(const char *dir, const char *name, int px, char *out, size_t n) {
	uint64_t h = 1469598103934665603ull;
	for (const unsigned char *p = (const unsigned char *)name; *p; p++) h = (h ^ *p) * 1099511628211ull;
	snprintf(out, n, "%s/%016llx-%d.raw", dir, (unsigned long long)h, px);
}

#endif
