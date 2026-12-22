/* Panorama: where the index helper leaves its lists. Shared by
 * src/search.c and src/helpers/index.c. */
#ifndef PANO_INDEX_FILES_H
#define PANO_INDEX_FILES_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define INDEX_MAX_FILES 30000

static inline void index_path(const char *what, char *out, size_t n) {
	const char *run = getenv("XDG_RUNTIME_DIR");
	if (run && *run) snprintf(out, n, "%s/panorama-index-%s", run, what);
	else snprintf(out, n, "/tmp/panorama-index-%s-%d", what, (int)getuid());
}

#endif
