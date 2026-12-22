/* panorama-bus: Panorama's D-Bus helper (a separate process: the bus and
 * the apps on it are outside input; a bug here never takes the desktop).
 *
 * Owns, when free on the session bus:
 *  - org.freedesktop.Notifications (the notification server, spec 1.2)
 *  - org.kde.StatusNotifierWatcher (the tray), and is its host
 *  - org.freedesktop.impl.portal.desktop.panorama: the settings portal's
 *    backend (org.freedesktop.impl.portal.Settings: the theme's colour
 *    scheme, accent, icon, GTK and cursor themes, fonts), only when it
 *    owns the notifications too (not nested: the host's portal stays)
 * Nested in another desktop these are usually taken: then it says so.
 *
 * To the compositor (one per line, fields tab-separated, cleaned):
 *   names <notifications: 1 own | 0 taken> <tray: 1 | 0>
 *   notify <id> <expire ms> <urgency 0-2> \t app \t icon \t summary \t body \t default action key
 *   unnotify <id>
 *   tray <id> \t status \t title \t icon name \t pixmap key (an icon cache entry, or empty) \t menu: 1 | 0
 *   untray <id>
 *   menuitem <tray id> \t <item id> \t <depth> \t <flags: e enabled, s separator, t toggle, c checked, u submenu> \t label
 *   menuend <tray id>     (after its items: the menu is complete; none: empty)
 *   sleep 1 | sleep 0     (logind: going to sleep / back; feature-hotplug-lid)
 * From the compositor:
 *   expired <id>      (its own timeout ran out)
 *   dismiss <id>      (closed by the user)        invoke <id> <key>
 *   activate <id> <x> <y>                          secondary <id> <x> <y>
 *   menu <id> <x> <y>     (its dbusmenu, IDEAS 78; no menu: SecondaryActivate)
 *   menuclick <id> <item id>
 *   setting \t <namespace> \t <key> \t <s | u | i | c> \t <value>   (c: "r g b", 0..1)
 *   settings-done     (after a theme's settings: changes are signalled)
 *   sleep-ok          (ready to sleep: the lock is up, or none: the delay goes) */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <poll.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <time.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <unistd.h>
#include "../icon_cache.h"

static sd_bus *bus;
static char cache_dir[PATH_MAX_ICON];

static void clean(char *s) {
	for (; *s; s++) if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' ';
}

static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void out(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fflush(stdout);
}

/* Pixels (premultiplied ARGB, host order) into the icon cache under key,
 * at every size key the compositor may ask for. False: not written. */
static bool cache_pixels(const char *key, int w, int h, const uint32_t *px) {
	char path[PATH_MAX_ICON], tmp[PATH_MAX_ICON + 16];
	icon_cache_path(cache_dir, key, 48, path, sizeof(path));
	snprintf(tmp, sizeof(tmp), "%s.%d", path, (int)getpid());
	FILE *f = fopen(tmp, "wb");
	if (!f) return false;
	uint32_t hdr[3];
	memcpy(&hdr[0], "PIC1", 4);
	hdr[1] = w; hdr[2] = h;
	fwrite(hdr, 4, 3, f);
	fwrite(px, 4, (size_t)w * h, f);
	if (fclose(f) != 0 || rename(tmp, path) != 0) { unlink(tmp); return false; }
	const int sizes[] = { 96, 192, 256 };
	for (int i = 0; i < 3; i++) {
		char p2[PATH_MAX_ICON];
		icon_cache_path(cache_dir, key, sizes[i], p2, sizeof(p2));
		unlink(p2);
		if (link(path, p2) != 0) { /* no hard links: the compositor shows the letter */ }
	}
	return true;
}

/* ---- notifications ---- */

/* hint image-data (iiibiiay): RGB(A) rows; into the icon cache (79) */
static int note_pics;
static bool read_image_data(sd_bus_message *m, char *key, size_t n) {
	int32_t w, h, stride, bits, ch;
	int alpha;
	const void *data;
	size_t len;
	if (sd_bus_message_enter_container(m, 'r', "iiibiiay") <= 0) return false;
	bool ok = sd_bus_message_read(m, "iiibii", &w, &h, &stride, &alpha, &bits, &ch) >= 0 &&
		sd_bus_message_read_array(m, 'y', &data, &len) >= 0 &&
		w > 0 && h > 0 && w <= 1024 && h <= 1024 && bits == 8 && (ch == 3 || ch == 4) &&
		stride >= w * ch && len >= (size_t)stride * (h - 1) + (size_t)w * ch;
	sd_bus_message_exit_container(m);
	if (!ok) return false;
	uint32_t *px = malloc((size_t)w * h * 4);
	if (!px) return false;
	for (int y = 0; y < h; y++) {
		const uint8_t *row = (const uint8_t *)data + (size_t)y * stride;
		for (int x = 0; x < w; x++) {
			const uint8_t *p = row + x * ch;
			uint32_t a = ch == 4 && alpha ? p[3] : 255;
			px[y * w + x] = a << 24 | (p[0] * a / 255) << 16 | (p[1] * a / 255) << 8 | (p[2] * a / 255);
		}
	}
	snprintf(key, n, "note:%d:%d", (int)getpid(), ++note_pics);
	ok = cache_pixels(key, w, h, px);
	free(px);
	return ok;
}

static uint32_t next_id = 1;

static int m_get_capabilities(sd_bus_message *m, void *ud, sd_bus_error *err) {
	sd_bus_message *reply;
	int r = sd_bus_message_new_method_return(m, &reply);
	if (r < 0) return r;
	const char *caps[] = { "body", "actions", "icon-static", "persistence", NULL };
	sd_bus_message_append_strv(reply, (char **)caps);
	r = sd_bus_send(NULL, reply, NULL);
	sd_bus_message_unref(reply);
	return r;
}

static int m_server_info(sd_bus_message *m, void *ud, sd_bus_error *err) {
	return sd_bus_reply_method_return(m, "ssss", "Panorama", "Panorama", "0.1", "1.2");
}

static int m_notify(sd_bus_message *m, void *ud, sd_bus_error *err) {
	const char *app, *icon, *summary, *body;
	uint32_t replaces;
	int32_t expire;
	int r = sd_bus_message_read(m, "susss", &app, &replaces, &icon, &summary, &body);
	if (r < 0) return r;
	char **actions = NULL;
	r = sd_bus_message_read_strv(m, &actions);
	if (r < 0) return r;
	/* hints: only urgency (a{sv}, key "urgency", byte) */
	int urgency = 1;
	char hint_icon[512] = "", hint_entry[256] = "", hint_pix[64] = "";
	r = sd_bus_message_enter_container(m, 'a', "{sv}");
	if (r < 0) goto fail;
	while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
		const char *key;
		sd_bus_message_read(m, "s", &key);
		if (!strcmp(key, "urgency") && sd_bus_message_peek_type(m, NULL, NULL) >= 0) {
			uint8_t u;
			if (sd_bus_message_enter_container(m, 'v', "y") > 0) {
				if (sd_bus_message_read(m, "y", &u) >= 0) urgency = u > 2 ? 2 : u;
				sd_bus_message_exit_container(m);
			} else {
				sd_bus_message_skip(m, "v");
			}
		} else if ((!strcmp(key, "image-data") || !strcmp(key, "image_data") || !strcmp(key, "icon_data")) &&
				sd_bus_message_enter_container(m, 'v', "(iiibiiay)") > 0) {
			if (!read_image_data(m, hint_pix, sizeof(hint_pix))) hint_pix[0] = 0;
			sd_bus_message_exit_container(m);
		} else if ((!strcmp(key, "image-path") || !strcmp(key, "image_path") || !strcmp(key, "desktop-entry")) &&
				sd_bus_message_enter_container(m, 'v', "s") > 0) {
			const char *v;
			if (sd_bus_message_read(m, "s", &v) >= 0) {
				/* file:// URIs become paths; image-path beats desktop-entry */
				if (!strncmp(v, "file://", 7)) v += 7;
				if (key[0] == 'i') snprintf(hint_icon, sizeof(hint_icon), "%s", v);
				else snprintf(hint_entry, sizeof(hint_entry), "%s", v);
			}
			sd_bus_message_exit_container(m);
		} else {
			sd_bus_message_skip(m, "v");
		}
		sd_bus_message_exit_container(m);
	}
	sd_bus_message_exit_container(m);
	/* the spec's order: image-data, image-path, the app icon (then the desktop entry) */
	if (hint_pix[0]) icon = hint_pix;
	else if (hint_icon[0]) icon = hint_icon;
	else if (!icon[0]) icon = hint_entry;
	r = sd_bus_message_read(m, "i", &expire);
	if (r < 0) goto fail;
	uint32_t id = replaces ? replaces : next_id++;
	char a[128], ic[256], s[256], b[1024], def[64] = "";
	snprintf(a, sizeof(a), "%s", app); snprintf(ic, sizeof(ic), "%s", icon);
	snprintf(s, sizeof(s), "%s", summary); snprintf(b, sizeof(b), "%s", body);
	for (int i = 0; actions && actions[i] && actions[i + 1]; i += 2) {
		if (!strcmp(actions[i], "default") || !def[0]) snprintf(def, sizeof(def), "%s", actions[i]);
	}
	clean(a); clean(ic); clean(s); clean(b); clean(def);
	for (char *p = def; *p; p++) if (*p == ' ') *p = '_';
	out("notify %u %d %d\t%s\t%s\t%s\t%s\t%s\n", id, expire, urgency, a, ic, s, b, def);
	if (actions) { for (int i = 0; actions[i]; i++) free(actions[i]); free(actions); }
	return sd_bus_reply_method_return(m, "u", id);
fail:
	if (actions) { for (int i = 0; actions[i]; i++) free(actions[i]); free(actions); }
	return r;
}

static void closed(uint32_t id, uint32_t reason) {
	sd_bus_emit_signal(bus, "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
		"NotificationClosed", "uu", id, reason);
}

static int m_close(sd_bus_message *m, void *ud, sd_bus_error *err) {
	uint32_t id;
	int r = sd_bus_message_read(m, "u", &id);
	if (r < 0) return r;
	out("unnotify %u\n", id);
	closed(id, 3);   /* closed by a call to CloseNotification */
	return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable notif_vtable[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("GetCapabilities", "", "as", m_get_capabilities, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("Notify", "susssasa{sv}i", "u", m_notify, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("CloseNotification", "u", "", m_close, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("GetServerInformation", "", "ssss", m_server_info, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_SIGNAL("NotificationClosed", "uu", 0),
	SD_BUS_SIGNAL("ActionInvoked", "us", 0),
	SD_BUS_VTABLE_END,
};

/* ---- the tray: StatusNotifierWatcher + host ---- */

#define MAX_ITEMS 64
struct item {
	bool used;
	int id;
	char service[256];   /* as registered */
	char bus_name[256], path[256];
	char status[32], title[128], icon[256], pixkey[64];
	char menu[256];      /* com.canonical.dbusmenu object path, or empty */
	int ver;
	sd_bus_slot *match;
};
static struct item items[MAX_ITEMS];
static int next_item = 1;

static void report(struct item *it) {
	char t[128], ic[256];
	snprintf(t, sizeof(t), "%s", it->title); snprintf(ic, sizeof(ic), "%s", it->icon);
	clean(t); clean(ic);
	out("tray %d\t%s\t%s\t%s\t%s\t%d\n", it->id, it->status[0] ? it->status : "Active", t, ic, it->pixkey, it->menu[0] != 0);
}

/* IconPixmap a(iiay), ARGB32 in network order: the largest into the icon cache */
static void read_pixmap(sd_bus_message *m, struct item *it) {
	if (sd_bus_message_enter_container(m, 'a', "(iiay)") <= 0) return;
	int bw = 0, bh = 0;
	uint8_t *best = NULL;
	while (sd_bus_message_enter_container(m, 'r', "iiay") > 0) {
		int32_t w, h;
		const void *data;
		size_t len;
		if (sd_bus_message_read(m, "ii", &w, &h) >= 0 &&
				sd_bus_message_read_array(m, 'y', &data, &len) >= 0 &&
				w > 0 && h > 0 && w <= 512 && h <= 512 && len >= (size_t)w * h * 4 && w * h > bw * bh) {
			free(best);
			best = malloc((size_t)w * h * 4);
			memcpy(best, data, (size_t)w * h * 4);
			bw = w; bh = h;
		}
		sd_bus_message_exit_container(m);
	}
	sd_bus_message_exit_container(m);
	if (!best) return;
	snprintf(it->pixkey, sizeof(it->pixkey), "tray:%d:%d", it->id, ++it->ver);
	uint32_t *px = malloc((size_t)bw * bh * 4);
	for (int i = 0; px && i < bw * bh; i++) {
		uint8_t *p = best + i * 4;   /* A R G B, network order */
		uint32_t a = p[0];
		px[i] = a << 24 | (p[1] * a / 255) << 16 | (p[2] * a / 255) << 8 | (p[3] * a / 255);
	}
	if (!px || !cache_pixels(it->pixkey, bw, bh, px)) it->pixkey[0] = 0;
	free(px);
	free(best);
}

static int got_props(sd_bus_message *m, void *ud, sd_bus_error *err) {
	struct item *it = ud;
	if (!it->used || sd_bus_message_is_method_error(m, NULL)) return 0;
	if (sd_bus_message_enter_container(m, 'a', "{sv}") <= 0) return 0;
	while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
		const char *key;
		sd_bus_message_read(m, "s", &key);
		const char *s;
		if ((!strcmp(key, "Title") || !strcmp(key, "IconName") || !strcmp(key, "Status")) &&
				sd_bus_message_enter_container(m, 'v', "s") > 0) {
			if (sd_bus_message_read(m, "s", &s) >= 0) {
				char *dst = !strcmp(key, "Title") ? it->title : !strcmp(key, "IconName") ? it->icon : it->status;
				size_t n = !strcmp(key, "Title") ? sizeof(it->title) : !strcmp(key, "IconName") ? sizeof(it->icon) : sizeof(it->status);
				snprintf(dst, n, "%s", s);
			}
			sd_bus_message_exit_container(m);
		} else if (!strcmp(key, "Menu") && sd_bus_message_enter_container(m, 'v', "o") > 0) {
			if (sd_bus_message_read(m, "o", &s) >= 0 && strcmp(s, "/")) snprintf(it->menu, sizeof(it->menu), "%s", s);
			sd_bus_message_exit_container(m);
		} else if (!strcmp(key, "IconPixmap") && sd_bus_message_enter_container(m, 'v', "a(iiay)") > 0) {
			read_pixmap(m, it);
			sd_bus_message_exit_container(m);
		} else {
			sd_bus_message_skip(m, "v");
		}
		sd_bus_message_exit_container(m);
	}
	report(it);
	return 0;
}

static void fetch(struct item *it) {
	sd_bus_call_method_async(bus, NULL, it->bus_name, it->path, "org.freedesktop.DBus.Properties", "GetAll",
		got_props, it, "s", "org.kde.StatusNotifierItem");
}

static int item_signal(sd_bus_message *m, void *ud, sd_bus_error *err) {
	fetch(ud);   /* NewIcon, NewTitle, NewStatus, ...: fetch again */
	return 0;
}

static void emit_items_changed(void) {
	sd_bus_emit_properties_changed(bus, "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
		"RegisteredStatusNotifierItems", NULL);
}

static void drop(struct item *it) {
	out("untray %d\n", it->id);
	sd_bus_emit_signal(bus, "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
		"StatusNotifierItemUnregistered", "s", it->service);
	sd_bus_slot_unref(it->match);
	memset(it, 0, sizeof(*it));
	emit_items_changed();
}

static int m_register_item(sd_bus_message *m, void *ud, sd_bus_error *err) {
	const char *service;
	int r = sd_bus_message_read(m, "s", &service);
	if (r < 0) return r;
	const char *sender = sd_bus_message_get_sender(m);
	struct item *it = NULL;
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (items[i].used && !strcmp(items[i].service, service) && sender && !strcmp(items[i].bus_name, service[0] == '/' ? sender : service)) {
			return sd_bus_reply_method_return(m, "");   /* again: fine */
		}
		if (!items[i].used && !it) it = &items[i];
	}
	if (!it) return sd_bus_reply_method_return(m, "");
	memset(it, 0, sizeof(*it));
	it->used = true;
	it->id = next_item++;
	snprintf(it->service, sizeof(it->service), "%s", service);
	if (service[0] == '/') {
		snprintf(it->bus_name, sizeof(it->bus_name), "%s", sender ? sender : "");
		snprintf(it->path, sizeof(it->path), "%s", service);
	} else {
		snprintf(it->bus_name, sizeof(it->bus_name), "%s", service);
		snprintf(it->path, sizeof(it->path), "/StatusNotifierItem");
	}
	sd_bus_match_signal_async(bus, &it->match, it->bus_name, it->path, "org.kde.StatusNotifierItem", NULL,
		item_signal, NULL, it);
	fetch(it);
	sd_bus_emit_signal(bus, "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
		"StatusNotifierItemRegistered", "s", service);
	emit_items_changed();
	return sd_bus_reply_method_return(m, "");
}

static int m_register_host(sd_bus_message *m, void *ud, sd_bus_error *err) {
	return sd_bus_reply_method_return(m, "");
}

static int p_items(sd_bus *b, const char *path, const char *iface, const char *prop,
		sd_bus_message *reply, void *ud, sd_bus_error *err) {
	int r = sd_bus_message_open_container(reply, 'a', "s");
	if (r < 0) return r;
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (items[i].used) sd_bus_message_append(reply, "s", items[i].service);
	}
	return sd_bus_message_close_container(reply);
}

static int p_true(sd_bus *b, const char *path, const char *iface, const char *prop,
		sd_bus_message *reply, void *ud, sd_bus_error *err) {
	return sd_bus_message_append(reply, "b", 1);
}

static int p_version(sd_bus *b, const char *path, const char *iface, const char *prop,
		sd_bus_message *reply, void *ud, sd_bus_error *err) {
	return sd_bus_message_append(reply, "i", 0);
}

static const sd_bus_vtable watcher_vtable[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("RegisterStatusNotifierItem", "s", "", m_register_item, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("RegisterStatusNotifierHost", "s", "", m_register_host, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_PROPERTY("RegisteredStatusNotifierItems", "as", p_items, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_PROPERTY("IsStatusNotifierHostRegistered", "b", p_true, 0, SD_BUS_VTABLE_PROPERTY_CONST),
	SD_BUS_PROPERTY("ProtocolVersion", "i", p_version, 0, SD_BUS_VTABLE_PROPERTY_CONST),
	SD_BUS_SIGNAL("StatusNotifierItemRegistered", "s", 0),
	SD_BUS_SIGNAL("StatusNotifierItemUnregistered", "s", 0),
	SD_BUS_SIGNAL("StatusNotifierHostRegistered", "", 0),
	SD_BUS_VTABLE_END,
};

/* an app left the bus: its items go */
static int name_owner_changed(sd_bus_message *m, void *ud, sd_bus_error *err) {
	const char *name, *old, *new_owner;
	if (sd_bus_message_read(m, "sss", &name, &old, &new_owner) < 0 || new_owner[0]) return 0;
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (items[i].used && (!strcmp(items[i].bus_name, name) || !strcmp(items[i].bus_name, old))) drop(&items[i]);
	}
	return 0;
}

/* ---- tray menus: com.canonical.dbusmenu (IDEAS 78) ---- */

/* one (ia{sv}av) node: its own line (not the root), then its children */
static int menu_lines;
static void menu_node(sd_bus_message *m, struct item *it, int depth) {
	if (sd_bus_message_enter_container(m, 'r', "ia{sv}av") <= 0) return;
	int32_t id;
	sd_bus_message_read(m, "i", &id);
	char label[160] = "", type[32] = "", toggle[32] = "", kids[32] = "";
	int enabled = 1, visible = 1, state = 0;
	if (sd_bus_message_enter_container(m, 'a', "{sv}") > 0) {
		while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
			const char *k, *v;
			sd_bus_message_read(m, "s", &k);
			char *dst = !strcmp(k, "label") ? label : !strcmp(k, "type") ? type :
				!strcmp(k, "toggle-type") ? toggle : !strcmp(k, "children-display") ? kids : NULL;
			if (dst && sd_bus_message_enter_container(m, 'v', "s") > 0) {
				if (sd_bus_message_read(m, "s", &v) >= 0) snprintf(dst, 32 + (dst == label) * 128, "%s", v);
				sd_bus_message_exit_container(m);
			} else if ((!strcmp(k, "enabled") || !strcmp(k, "visible")) && sd_bus_message_enter_container(m, 'v', "b") > 0) {
				int b = 1;
				sd_bus_message_read(m, "b", &b);
				if (k[0] == 'e') enabled = b; else visible = b;
				sd_bus_message_exit_container(m);
			} else if (!strcmp(k, "toggle-state") && sd_bus_message_enter_container(m, 'v', "i") > 0) {
				int32_t st = 0;
				sd_bus_message_read(m, "i", &st);
				state = st == 1;
				sd_bus_message_exit_container(m);
			} else {
				sd_bus_message_skip(m, "v");
			}
			sd_bus_message_exit_container(m);
		}
		sd_bus_message_exit_container(m);
	}
	if (depth > 0 && visible && menu_lines < 60) {
		/* "_Open" is a mnemonic for Open; "__" a real underscore */
		char clean_l[160];
		size_t k = 0;
		for (const char *c = label; *c && k + 1 < sizeof(clean_l); c++) {
			if (*c == '_' && c[1] != '_') continue;
			if (*c == '_') c++;
			clean_l[k++] = *c;
		}
		clean_l[k] = 0;
		clean(clean_l);
		char flags[8];
		int f = 0;
		if (enabled) flags[f++] = 'e';
		if (!strcmp(type, "separator")) flags[f++] = 's';
		if (toggle[0]) flags[f++] = 't';
		if (state) flags[f++] = 'c';
		if (!strcmp(kids, "submenu")) flags[f++] = 'u';
		flags[f] = 0;
		out("menuitem %d\t%d\t%d\t%s\t%s\n", it->id, id, depth - 1, flags[0] ? flags : "-", clean_l);
		menu_lines++;
	}
	if (sd_bus_message_enter_container(m, 'a', "v") > 0) {
		while (sd_bus_message_enter_container(m, 'v', "(ia{sv}av)") > 0) {
			if (depth < 3) menu_node(m, it, depth + 1);
			else sd_bus_message_skip(m, "(ia{sv}av)");
			sd_bus_message_exit_container(m);
		}
		sd_bus_message_exit_container(m);
	}
	sd_bus_message_exit_container(m);
}

static int got_layout(sd_bus_message *m, void *ud, sd_bus_error *err) {
	struct item *it = ud;
	if (!it->used) return 0;
	menu_lines = 0;
	uint32_t rev;
	if (!sd_bus_message_is_method_error(m, NULL) && sd_bus_message_read(m, "u", &rev) >= 0) menu_node(m, it, 0);
	out("menuend %d\n", it->id);
	return 0;
}

static void menu_open(struct item *it) {
	/* AboutToShow lets the app fill the menu now; the layout follows */
	sd_bus_call_method_async(bus, NULL, it->bus_name, it->menu, "com.canonical.dbusmenu", "AboutToShow",
		NULL, NULL, "i", 0);
	const char *none[] = { NULL };
	sd_bus_message *req = NULL;
	if (sd_bus_message_new_method_call(bus, &req, it->bus_name, it->menu, "com.canonical.dbusmenu", "GetLayout") < 0) return;
	sd_bus_message_append(req, "ii", 0, -1);
	sd_bus_message_append_strv(req, (char **)none);
	sd_bus_call_async(bus, NULL, req, got_layout, it, 0);
	sd_bus_message_unref(req);
}

static void menu_click(struct item *it, int item_id) {
	sd_bus_call_method_async(bus, NULL, it->bus_name, it->menu, "com.canonical.dbusmenu", "Event",
		NULL, NULL, "isvu", item_id, "clicked", "i", 0, (uint32_t)time(NULL));
}

/* ---- the settings portal (org.freedesktop.impl.portal.Settings) ---- */

#define MAX_SET 24
static struct setting {
	char ns[64], key[64], type, val[160];
	bool used;
} settings[MAX_SET], pending[MAX_SET];
static int npending;
static bool portal_on;

static int append_value(sd_bus_message *m, const struct setting *s) {
	switch (s->type) {
	case 'u': return sd_bus_message_append(m, "v", "u", (uint32_t)strtoul(s->val, NULL, 10));
	case 'i': return sd_bus_message_append(m, "v", "i", (int32_t)strtol(s->val, NULL, 10));
	case 'c': {
		double r = 0, g = 0, b = 0;
		sscanf(s->val, "%lf %lf %lf", &r, &g, &b);
		return sd_bus_message_append(m, "v", "(ddd)", r, g, b);
	}
	default: return sd_bus_message_append(m, "v", "s", s->val);
	}
}

/* a namespace asked for: exact, or "prefix.*" */
static bool ns_match(const char *want, const char *ns) {
	size_t n = strlen(want);
	if (n >= 2 && !strcmp(want + n - 2, ".*")) return !strncmp(ns, want, n - 1) || !strncmp(ns, want, n - 2);
	return !strcmp(want, ns);
}

static int m_read_all(sd_bus_message *m, void *ud, sd_bus_error *err) {
	char **want = NULL;
	int r = sd_bus_message_read_strv(m, &want);
	if (r < 0) return r;
	sd_bus_message *reply = NULL;
	r = sd_bus_message_new_method_return(m, &reply);
	if (r < 0) { for (char **w = want; w && *w; w++) free(*w); free(want); return r; }
	sd_bus_message_open_container(reply, 'a', "{sa{sv}}");
	bool done[MAX_SET] = { false };
	for (int i = 0; i < MAX_SET; i++) {
		if (!settings[i].used || done[i]) continue;
		bool ok = !want || !want[0] || (want[0] && !want[0][0] && !want[1]);
		for (char **w = want; !ok && w && *w; w++) ok = ns_match(*w, settings[i].ns);
		if (!ok) continue;
		sd_bus_message_open_container(reply, 'e', "sa{sv}");
		sd_bus_message_append(reply, "s", settings[i].ns);
		sd_bus_message_open_container(reply, 'a', "{sv}");
		for (int j = i; j < MAX_SET; j++) {
			if (!settings[j].used || strcmp(settings[j].ns, settings[i].ns)) continue;
			done[j] = true;
			sd_bus_message_open_container(reply, 'e', "sv");
			sd_bus_message_append(reply, "s", settings[j].key);
			append_value(reply, &settings[j]);
			sd_bus_message_close_container(reply);
		}
		sd_bus_message_close_container(reply);
		sd_bus_message_close_container(reply);
	}
	sd_bus_message_close_container(reply);
	for (char **w = want; w && *w; w++) free(*w);
	free(want);
	r = sd_bus_send(NULL, reply, NULL);
	sd_bus_message_unref(reply);
	return r;
}

static int m_read(sd_bus_message *m, void *ud, sd_bus_error *err) {
	const char *ns, *key;
	int r = sd_bus_message_read(m, "ss", &ns, &key);
	if (r < 0) return r;
	for (int i = 0; i < MAX_SET; i++) {
		if (!settings[i].used || strcmp(settings[i].ns, ns) || strcmp(settings[i].key, key)) continue;
		sd_bus_message *reply = NULL;
		r = sd_bus_message_new_method_return(m, &reply);
		if (r < 0) return r;
		append_value(reply, &settings[i]);
		r = sd_bus_send(NULL, reply, NULL);
		sd_bus_message_unref(reply);
		return r;
	}
	return sd_bus_error_set(err, "org.freedesktop.portal.Error.NotFound", "Requested setting not found");
}

static int p_settings_version(sd_bus *b, const char *path, const char *iface, const char *prop, sd_bus_message *reply, void *ud, sd_bus_error *err) {
	return sd_bus_message_append(reply, "u", (uint32_t)1);
}

static const sd_bus_vtable settings_vtable[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("ReadAll", "as", "a{sa{sv}}", m_read_all, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("Read", "ss", "v", m_read, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_SIGNAL("SettingChanged", "ssv", 0),
	SD_BUS_PROPERTY("version", "u", p_settings_version, 0, SD_BUS_VTABLE_PROPERTY_CONST),
	SD_BUS_VTABLE_END
};

static void setting_changed(const struct setting *s) {
	if (!portal_on) return;
	sd_bus_message *sig = NULL;
	if (sd_bus_message_new_signal(bus, &sig, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Settings", "SettingChanged") < 0) return;
	sd_bus_message_append(sig, "ss", s->ns, s->key);
	append_value(sig, s);
	sd_bus_send(NULL, sig, NULL);
	sd_bus_message_unref(sig);
}

/* a theme's whole set: what changed is signalled, what went is dropped */
static void settings_done(void) {
	for (int i = 0; i < npending; i++) {
		struct setting *p = &pending[i], *old = NULL;
		for (int j = 0; j < MAX_SET; j++)
			if (settings[j].used && !strcmp(settings[j].ns, p->ns) && !strcmp(settings[j].key, p->key)) old = &settings[j];
		p->used = true;
		if (!old || old->type != p->type || strcmp(old->val, p->val)) setting_changed(p);
	}
	memset(settings, 0, sizeof(settings));
	memcpy(settings, pending, sizeof(pending[0]) * (size_t)npending);
	npending = 0;
	memset(pending, 0, sizeof(pending));
}

static void setting_line(char *line) {
	char *f[5], *save = NULL;
	int n = 0;
	for (char *t = strtok_r(line, "\t", &save); t && n < 5; t = strtok_r(NULL, "\t", &save)) f[n++] = t;
	if (n < 4 || npending >= MAX_SET) return;
	struct setting *s = &pending[npending++];
	snprintf(s->ns, sizeof(s->ns), "%s", f[1]);
	snprintf(s->key, sizeof(s->key), "%s", f[2]);
	s->type = f[3][0];
	snprintf(s->val, sizeof(s->val), "%s", n > 4 ? f[4] : "");
}

/* ---- requests from the compositor ---- */

static struct item *item_by_id(int id) {
	for (int i = 0; i < MAX_ITEMS; i++) if (items[i].used && items[i].id == id) return &items[i];
	return NULL;
}

static void release(void);   /* the sleep inhibitor (below) */

static void request(char *line) {
	if (!strcmp(line, "sleep-ok")) { release(); return; }
	unsigned id;
	int iid, x, y;
	char key[64];
	if (!strncmp(line, "setting\t", 8)) {
		setting_line(line);
	} else if (!strcmp(line, "settings-done")) {
		settings_done();
	} else if (sscanf(line, "expired %u", &id) == 1) {
		closed(id, 1);
	} else if (sscanf(line, "dismiss %u", &id) == 1) {
		closed(id, 2);   /* dismissed by the user */
	} else if (sscanf(line, "invoke %u %63s", &id, key) == 2) {
		sd_bus_emit_signal(bus, "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
			"ActionInvoked", "us", id, key);
		closed(id, 2);
	} else if (sscanf(line, "menu %d %d %d", &iid, &x, &y) == 3) {
		struct item *it = item_by_id(iid);
		if (it && it->menu[0]) menu_open(it);
		else if (it) {
			sd_bus_call_method_async(bus, NULL, it->bus_name, it->path, "org.kde.StatusNotifierItem",
				"SecondaryActivate", NULL, NULL, "ii", x, y);
			out("menuend %d\n", it->id);
		}
	} else if (sscanf(line, "menuclick %d %d", &iid, &x) == 2) {
		struct item *it = item_by_id(iid);
		if (it && it->menu[0]) menu_click(it, x);
	} else if (sscanf(line, "activate %d %d %d", &iid, &x, &y) == 3 || sscanf(line, "secondary %d %d %d", &iid, &x, &y) == 3) {
		struct item *it = item_by_id(iid);
		if (it) {
			sd_bus_call_method_async(bus, NULL, it->bus_name, it->path, "org.kde.StatusNotifierItem",
				line[0] == 'a' ? "Activate" : "SecondaryActivate", NULL, NULL, "ii", x, y);
		}
	}
}

/* ---- logind (system bus): suspend. A delay inhibitor (at most logind's
 * InhibitDelayMaxSec, 5 s by default) gives the compositor the time to
 * lock the screen before the machine sleeps; it is let go on "sleep-ok"
 * or after 2 s, and taken again after the resume. ---- */
static sd_bus *sys;
static int inhibit_fd = -1;
static uint64_t release_at;   /* when to let go at the latest (monotonic us; 0: not waiting) */

static uint64_t now_us(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000 + (uint64_t)ts.tv_nsec / 1000;
}

static void inhibit(void) {
	if (!sys || inhibit_fd >= 0) return;
	sd_bus_message *reply = NULL;
	sd_bus_error err = SD_BUS_ERROR_NULL;
	if (sd_bus_call_method(sys, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager",
			"Inhibit", &err, &reply, "ssss", "sleep", "Panorama", "Lock the screen first", "delay") >= 0) {
		int fd;
		if (sd_bus_message_read(reply, "h", &fd) >= 0) inhibit_fd = fcntl(fd, F_DUPFD_CLOEXEC, 3);
	} else {
		fprintf(stderr, "panorama-bus: no sleep inhibitor: %s\n", err.message ? err.message : "?");
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
}

static void release(void) {
	if (inhibit_fd >= 0) close(inhibit_fd);
	inhibit_fd = -1;
	release_at = 0;
}

static int prepare_for_sleep(sd_bus_message *m, void *ud, sd_bus_error *err) {
	int going = 0;
	if (sd_bus_message_read(m, "b", &going) < 0) return 0;
	out("sleep %d\n", going ? 1 : 0);
	if (going) release_at = now_us() + 2000000;
	else inhibit();
	return 0;
}

int main(void) {
	signal(SIGPIPE, SIG_DFL);
	icon_cache_dir(cache_dir, sizeof(cache_dir));
	int r = sd_bus_open_user(&bus);
	if (r < 0) {
		out("names 0 0\n");
		fprintf(stderr, "panorama-bus: no session bus: %s\n", strerror(-r));
		/* nothing to do: wait for the compositor to go (no restart storm) */
		char c;
		while (read(0, &c, 1) > 0) {}
		return 0;
	}
	sd_bus_add_object_vtable(bus, NULL, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", notif_vtable, NULL);
	sd_bus_add_object_vtable(bus, NULL, "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher", watcher_vtable, NULL);
	bool own_n = sd_bus_request_name(bus, "org.freedesktop.Notifications", 0) >= 0;
	bool own_t = sd_bus_request_name(bus, "org.kde.StatusNotifierWatcher", 0) >= 0;
	if (own_t) {
		sd_bus_match_signal(bus, NULL, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
			"NameOwnerChanged", name_owner_changed, NULL);
		sd_bus_emit_signal(bus, "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher", "StatusNotifierHostRegistered", "");
	}
	if (own_n) {
		sd_bus_add_object_vtable(bus, NULL, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Settings", settings_vtable, NULL);
		portal_on = sd_bus_request_name(bus, "org.freedesktop.impl.portal.desktop.panorama", 0) >= 0;
	}
	out("names %d %d\n", own_n, own_t);
	if (!getenv("PANORAMA_NO_LOGIND") && sd_bus_open_system(&sys) >= 0) {
		sd_bus_match_signal(sys, NULL, "org.freedesktop.login1", "/org/freedesktop/login1",
			"org.freedesktop.login1.Manager", "PrepareForSleep", prepare_for_sleep, NULL);
		inhibit();
	}
	char buf[4096];
	size_t len = 0;
	for (;;) {
		while ((r = sd_bus_process(bus, NULL)) > 0) {}
		if (r < 0) return 1;
		if (sys) {
			int rs;
			while ((rs = sd_bus_process(sys, NULL)) > 0) {}
			if (rs < 0) { sys = sd_bus_flush_close_unref(sys); release(); }
		}
		if (release_at && now_us() >= release_at) release();   /* no answer in time: sleep anyway */
		struct pollfd p[3] = {
			{ .fd = 0, .events = POLLIN },
			{ .fd = sd_bus_get_fd(bus), .events = (short)sd_bus_get_events(bus) },
			{ .fd = sys ? sd_bus_get_fd(sys) : -1, .events = sys ? (short)sd_bus_get_events(sys) : 0 },
		};
		uint64_t usec;
		int timeout = -1;
		if (sd_bus_get_timeout(bus, &usec) >= 0 && usec != UINT64_MAX) {
			struct timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			uint64_t now = (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
			timeout = usec > now ? (int)((usec - now + 999) / 1000) : 0;
		}
		if (release_at) {
			uint64_t n = now_us();
			int t = release_at > n ? (int)((release_at - n + 999) / 1000) : 0;
			if (timeout < 0 || t < timeout) timeout = t;
		}
		if (poll(p, 3, timeout) < 0 && errno != EINTR) return 1;
		if (p[0].revents & (POLLIN | POLLHUP)) {
			if (len >= sizeof(buf) - 1) len = 0;
			ssize_t n = read(0, buf + len, sizeof(buf) - 1 - len);
			if (n <= 0) return 0;   /* the compositor is gone */
			len += n;
			buf[len] = 0;
			char *start = buf, *nl;
			while ((nl = strchr(start, '\n'))) {
				*nl = 0;
				request(start);
				start = nl + 1;
			}
			len = strlen(start);
			memmove(buf, start, len);
		}
	}
}
