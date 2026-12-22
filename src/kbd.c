/* Panorama: keyboard layouts. See kbd.h. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/util/log.h>
#include "kbd.h"

#define MAXL 4   /* xkb allows four groups */
static struct {
	bool read;
	int n, group;
	char layout[MAXL][64], variant[MAXL][64];
	char options[256];
	char name[MAXL][136];
	struct xkb_context *ctx;
	struct xkb_keymap *keymap;
} K;

/* "us", "de(nodeadkeys)", "us+alt-intl" (GNOME's spelling) */
static void add(const char *s) {
	if (K.n >= MAXL || !s || !*s) return;
	char l[64] = "", v[64] = "";
	const char *p = strpbrk(s, "(+");
	if (p) {
		snprintf(l, sizeof(l), "%.*s", (int)(p - s), s);
		snprintf(v, sizeof(v), "%s", p + 1);
		v[strcspn(v, ")")] = 0;
	} else {
		snprintf(l, sizeof(l), "%s", s);
	}
	for (char *c = l; *c; c++) if (*c == ' ') *c = 0;
	if (!l[0]) return;
	snprintf(K.layout[K.n], sizeof(K.layout[0]), "%s", l);
	snprintf(K.variant[K.n], sizeof(K.variant[0]), "%s", v);
	snprintf(K.name[K.n], sizeof(K.name[0]), v[0] ? "%s(%s)" : "%s", l, v);
	K.n++;
}

static void from_list(const char *list) {   /* "us, de(nodeadkeys)" */
	char buf[512];
	snprintf(buf, sizeof(buf), "%s", list);
	for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
		while (*t == ' ') t++;
		add(t);
	}
}

static bool from_config(void) {
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	char path[512];
	if (xdg && *xdg) snprintf(path, sizeof(path), "%s/panorama/config", xdg);
	else snprintf(path, sizeof(path), "%s/.config/panorama/config", home ? home : "");
	FILE *f = fopen(path, "r");
	if (!f) return false;
	char line[512];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *eq = strchr(line, '=');
		if (line[0] == '#' || !eq) continue;
		*eq = 0;
		char *k = line, *v = eq + 1;
		while (*k == ' ') k++;
		for (char *e = k + strlen(k); e > k && e[-1] == ' '; ) *--e = 0;
		while (*v == ' ') v++;
		if (!strcmp(k, "keyboard_layouts")) from_list(v);
		else if (!strcmp(k, "keyboard_options")) snprintf(K.options, sizeof(K.options), "%s", v);
	}
	fclose(f);
	return K.n > 0;
}

/* gsettings prints [('xkb', 'us'), ('xkb', 'us+alt-intl'), ('ibus', 'mozc')] */
static void from_gnome(void) {
	if (getenv("PANORAMA_NO_GNOME_KEYBOARD")) return;   /* tests */
	FILE *p = popen("gsettings get org.gnome.desktop.input-sources sources 2>/dev/null", "r");
	if (!p) return;
	char out[1024] = "";
	size_t n = fread(out, 1, sizeof(out) - 1, p);
	out[n] = 0;
	pclose(p);
	for (char *s = strstr(out, "('xkb', '"); s; s = strstr(s, "('xkb', '")) {
		s += 9;
		char *e = strchr(s, '\'');
		if (!e) break;
		*e = 0;
		add(s);
		s = e + 1;
	}
	if (K.n && !K.options[0]) {
		p = popen("gsettings get org.gnome.desktop.input-sources xkb-options 2>/dev/null", "r");
		if (!p) return;
		n = fread(out, 1, sizeof(out) - 1, p);
		out[n] = 0;
		pclose(p);
		/* ['caps:ctrl_modifier', 'compose:ralt'] */
		size_t o = 0;
		for (char *s = strchr(out, '\''); s; ) {
			char *e = strchr(s + 1, '\'');
			if (!e) break;
			o += (size_t)snprintf(K.options + o, sizeof(K.options) - o, "%s%.*s", o ? "," : "", (int)(e - s - 1), s + 1);
			if (o >= sizeof(K.options)) { K.options[0] = 0; break; }
			s = strchr(e + 1, '\'');
		}
	}
}

static void read_layouts(void) {
	if (K.read) return;
	K.read = true;
	K.ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	const char *envl = getenv("XKB_DEFAULT_LAYOUT");
	if (!from_config() && !(envl && *envl)) from_gnome();
	if (K.n) {
		char l[MAXL * 66] = "", v[MAXL * 66] = "";
		size_t lo = 0, vo = 0;
		for (int i = 0; i < K.n; i++) {
			lo += (size_t)snprintf(l + lo, sizeof(l) - lo, "%s%s", i ? "," : "", K.layout[i]);
			vo += (size_t)snprintf(v + vo, sizeof(v) - vo, "%s%s", i ? "," : "", K.variant[i]);
		}
		struct xkb_rule_names names = { .layout = l, .variant = v, .options = K.options[0] ? K.options : NULL };
		K.keymap = xkb_keymap_new_from_names(K.ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
		if (K.keymap) wlr_log(WLR_INFO, "keyboard: layouts %s variants %s options %s", l, v, K.options[0] ? K.options : "-");
		else {
			wlr_log(WLR_ERROR, "keyboard: layouts %s (%s) do not compile: the default instead", l, v);
			K.n = 0;
		}
	}
	if (!K.keymap) {   /* XKB_DEFAULT_* from the environment */
		K.keymap = xkb_keymap_new_from_names(K.ctx, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
		K.n = 0;
		if (K.keymap) {
			int g = (int)xkb_keymap_num_layouts(K.keymap);
			for (int i = 0; i < g && i < MAXL; i++) {
				const char *nm = xkb_keymap_layout_get_name(K.keymap, (xkb_layout_index_t)i);
				snprintf(K.name[i], sizeof(K.name[0]), "%s", nm ? nm : "?");
			}
			K.n = g < MAXL ? g : MAXL;
		}
	}
}

struct xkb_keymap *kbd_keymap(void) {
	read_layouts();
	return K.keymap ? xkb_keymap_ref(K.keymap) : NULL;
}

int kbd_group(void) { return K.group; }
int kbd_count(void) { read_layouts(); return K.n; }
const char *kbd_name(void) { read_layouts(); return K.n ? K.name[K.group] : "-"; }

void kbd_next(struct pano_server *server) {
	read_layouts();
	if (K.n < 2) { notice(server, "One keyboard layout: %s (keyboard_layouts in the config adds more)", kbd_name()); return; }
	K.group = (K.group + 1) % K.n;
	struct pano_keyboard *kb;
	wl_list_for_each(kb, &server->keyboards, link) {
		struct wlr_keyboard *k = kb->wlr_keyboard;
		if (k->keymap != K.keymap) continue;   /* a virtual keyboard's own keymap */
		wlr_keyboard_notify_modifiers(k, k->modifiers.depressed, k->modifiers.latched, k->modifiers.locked, (uint32_t)K.group);
	}
	notice(server, "Keyboard: %s", kbd_name());
	wlr_log(WLR_INFO, "keyboard: layout %d of %d: %s", K.group + 1, K.n, kbd_name());
	state_changed(server);
}
