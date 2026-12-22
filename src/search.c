/* Panorama: search (MOD+Space). See search.h.
 *
 * One field at the top; results as you type: open windows, apps (desktop
 * files), files under home, a calculator ("2*(3+4)"), and "> command" to
 * run a shell command (the indexes come from the panorama-index helper
 * process). Enter takes the first or the selected result;
 * Up/Down/Tab move; Esc closes. While open, every key comes here. */
#define _DEFAULT_SOURCE
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <wlr/util/log.h>
#include "search.h"
#include "a11y.h"
#include "ui.h"
#include "widget.h"
#include "tasks.h"
#include "config.h"
#include "helper.h"
#include "index_files.h"

/* ---- the indexes: built by the panorama-index helper, read here ---- */

struct app {
	char id[128], name[96], generic[96], keywords[256], exec[512], icon[256];
};
static struct app *apps;
static int napps, capps;
static uint64_t apps_asked_ms, files_asked_ms;
static char **files;
static int nfiles;
static struct helper *indexer;
static struct pano_server *srv;

static void field(char **p, char *out, size_t n) {
	char *t = strchr(*p, '\t');
	size_t len = t ? (size_t)(t - *p) : strlen(*p);
	snprintf(out, n, "%.*s", (int)len, *p);
	*p = t ? t + 1 : *p + len;
}

static void load_apps(void) {
	char path[1024], line[2048];
	index_path("apps", path, sizeof(path));
	FILE *f = fopen(path, "r");
	if (!f) return;
	napps = 0;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\n")] = 0;
		struct app a = {0};
		char *p = line;
		field(&p, a.id, sizeof(a.id)); field(&p, a.name, sizeof(a.name));
		field(&p, a.generic, sizeof(a.generic)); field(&p, a.keywords, sizeof(a.keywords));
		field(&p, a.exec, sizeof(a.exec)); field(&p, a.icon, sizeof(a.icon));
		if (!a.name[0] || !a.exec[0]) continue;
		if (napps == capps) {
			capps = capps ? capps * 2 : 256;
			apps = realloc(apps, capps * sizeof(*apps));
		}
		apps[napps++] = a;
	}
	fclose(f);
}

static void load_files(void) {
	char path[1024], line[1100];
	index_path("files", path, sizeof(path));
	FILE *f = fopen(path, "r");
	if (!f) return;
	for (int i = 0; i < nfiles; i++) free(files[i]);
	nfiles = 0;
	if (!files) files = calloc(INDEX_MAX_FILES, sizeof(char *));
	while (nfiles < INDEX_MAX_FILES && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\n")] = 0;
		if (line[0]) files[nfiles++] = strdup(line);
	}
	fclose(f);
}

static void update(struct pano_server *server);

static void on_index(const char *line, void *data) {
	int n;
	if (sscanf(line, "apps %d", &n) == 1 && n >= 0) { load_apps(); server_schedule_frame(srv); }
	else if (sscanf(line, "files %d", &n) == 1 && n >= 0) load_files();
	else return;
	if (search_active()) {
		update(srv);
		server_schedule_frame(srv);
	}
}

bool search_app(const char *id, const char **name, const char **exec, const char **icon) {
	for (int i = 0; i < napps; i++) {
		if (!strcmp(apps[i].id, id)) {
			*name = apps[i].name; *exec = apps[i].exec; *icon = apps[i].icon;
			return true;
		}
	}
	return false;
}

bool search_apps_ready(void) {
	return napps > 0;
}

static void on_index_state(bool up, void *data) {
	if (!up) return;
	/* fresh lists as soon as it runs (the bars want the apps too) */
	helper_send(indexer, "apps");
	helper_send(indexer, "files");
	apps_asked_ms = files_asked_ms = now_ms();
}

void search_init(struct pano_server *server) {
	srv = server;
	indexer = helper_start(wl_display_get_event_loop(server->wl_display), "panorama-index", on_index, on_index_state, NULL);
	/* last run's lists, if any, until the fresh ones come */
	load_apps();
	load_files();
}

static void refresh_indexes(void) {
	if (now_ms() - apps_asked_ms > 30000) { helper_send(indexer, "apps"); apps_asked_ms = now_ms(); }
	if (now_ms() - files_asked_ms > 60000) { helper_send(indexer, "files"); files_asked_ms = now_ms(); }
}

/* ---- the calculator: + - * / % ^ ( ), decimals ---- */

static const char *cp;
static bool calc_ok;
static double expr(void);
static void ws(void) { while (*cp == ' ') cp++; }
static double atom(void) {
	ws();
	if (*cp == '(') { cp++; double v = expr(); ws(); if (*cp == ')') cp++; else calc_ok = false; return v; }
	if (*cp == '-') { cp++; return -atom(); }
	if (*cp == '+') { cp++; return atom(); }
	char *end;
	double v = strtod(cp, &end);
	if (end == cp) { calc_ok = false; return 0; }
	cp = end;
	return v;
}
static double power(void) {
	double b = atom();
	ws();
	if (*cp == '^') { cp++; return pow(b, power()); }
	return b;
}
static double term(void) {
	double v = power();
	for (;;) {
		ws();
		if (*cp == '*' || *cp == 'x') { cp++; v *= power(); }
		else if (*cp == '/') { cp++; v /= power(); }
		else if (*cp == '%') { cp++; v = fmod(v, power()); }
		else return v;
	}
}
static double expr(void) {
	double v = term();
	for (;;) {
		ws();
		if (*cp == '+') { cp++; v += term(); }
		else if (*cp == '-') { cp++; v -= term(); }
		else return v;
	}
}
static bool calculate(const char *s, double *out) {
	if (!strpbrk(s, "0123456789") || !strpbrk(s, "+-*/%^x(")) return false;
	for (const char *p = s; *p; p++) {
		if (!strchr("0123456789.+-*/%^x() eE", *p)) return false;
	}
	cp = s;
	calc_ok = true;
	*out = expr();
	ws();
	return calc_ok && *cp == 0 && isfinite(*out);
}

/* ---- results ---- */

enum kind { R_WINDOW, R_APP, R_FILE, R_CALC, R_CMD, R_HOWTO };
struct result {
	enum kind kind;
	int score;
	char label[160], detail[160], icon[256], cmd[1024];
	struct pano_window *win;
	struct wlr_box box;   /* where it was drawn: for the pointer */
};

#define MAX_RESULTS 9
static struct {
	bool open;
	char q[256];
	struct result r[MAX_RESULTS];
	int n, sel;
	struct wlr_box field;
} S;

static bool ci_prefix(const char *s, const char *p) { return strncasecmp(s, p, strlen(p)) == 0; }

/* how well q matches s: 0 none .. 100 exact */
static int match(const char *s, const char *q) {
	if (!*q || !*s) return 0;
	if (!strcasecmp(s, q)) return 100;
	if (ci_prefix(s, q)) return 80;
	for (const char *p = s; *p; p++) {
		if ((p == s || !isalnum((unsigned char)p[-1])) && ci_prefix(p, q)) return 60;
	}
	return strcasestr(s, q) ? 40 : 0;
}

static void add(struct result *r) {
	/* keep the best MAX_RESULTS, sorted */
	if (S.n == MAX_RESULTS && r->score <= S.r[S.n - 1].score) return;
	int i = S.n < MAX_RESULTS ? S.n++ : S.n - 1;
	while (i > 0 && S.r[i - 1].score < r->score) { S.r[i] = S.r[i - 1]; i--; }
	S.r[i] = *r;
}

static const char *win_name(struct pano_window *w) {
	return win_title(w) && *win_title(w) ? win_title(w)
		: win_app_id(w) ? win_app_id(w) : "window";
}

/* ---- how-to (feature-help-howto-ai): "? question", or a query that
 * starts with "how": the closest entries of data/howto.txt (Q, K, A
 * lines); Enter shows the answer. "? ..." ends with asking a local AI
 * model in a terminal (panorama-ask). ---- */

#define NHOW 96
static struct howto { char q[120], k[160], a[400]; } how[NHOW];
static int nhow = -1;

static void howto_load(void) {
	if (nhow >= 0) return;
	nhow = 0;
	char p[PATH_MAX], line[512];
	const char *env = getenv("PANORAMA_HOWTO");
	FILE *f = env && *env ? fopen(env, "r") : NULL;
#ifdef PANO_THEMES_SRC
	if (!f) { snprintf(p, sizeof(p), "%s/../data/howto.txt", PANO_THEMES_SRC); f = fopen(p, "r"); }
#endif
	if (!f) f = fopen("/usr/share/panorama/howto.txt", "r");
	if (!f) return;
	struct howto cur = {0};
	while (fgets(line, sizeof(line), f) && nhow < NHOW) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "Q: ", 3)) { memset(&cur, 0, sizeof(cur)); snprintf(cur.q, sizeof(cur.q), "%s", line + 3); }
		else if (!strncmp(line, "K: ", 3)) snprintf(cur.k, sizeof(cur.k), "%s", line + 3);
		else if (!strncmp(line, "A: ", 3) && cur.q[0]) { snprintf(cur.a, sizeof(cur.a), "%s", line + 3); how[nhow++] = cur; }
	}
	fclose(f);
}

/* words of the question in the entry: 2 in its question, 1 in its keywords */
static int howto_score(const struct howto *h, const char *q) {
	static const char *const stop[] = { "how", "the", "can", "what", "does", "with", "and", "for", "you", "are", "this", "that", "my", NULL };
	char w[64];
	int s = 0;
	while (*q) {
		while (*q && !isalnum((unsigned char)*q)) q++;
		int n = 0;
		while (isalnum((unsigned char)*q)) { if (n < 63) w[n++] = (char)tolower((unsigned char)*q); q++; }
		w[n] = 0;
		if (n < 3) continue;
		bool skip = false;
		for (int i = 0; stop[i]; i++) if (!strcmp(w, stop[i])) skip = true;
		if (skip) continue;
		s += strcasestr(h->q, w) ? 2 : strcasestr(h->k, w) ? 1 : 0;
	}
	return s;
}


static void howto_results(const char *q, int base) {
	howto_load();
	int best = 0, sc[NHOW];
	for (int i = 0; i < nhow; i++) { sc[i] = howto_score(&how[i], q); if (sc[i] > best) best = sc[i]; }
	if (!best) return;
	for (int i = 0; i < nhow; i++) {
		if (!sc[i] || sc[i] * 2 < best) continue;
		struct result r = { .kind = R_HOWTO, .score = base + sc[i] * 10 };
		snprintf(r.label, sizeof(r.label), "%s", how[i].q);
		snprintf(r.detail, sizeof(r.detail), "%s", how[i].a);
		snprintf(r.cmd, sizeof(r.cmd), "%s", how[i].a);
		snprintf(r.icon, sizeof(r.icon), "help-faq");
		add(&r);
	}
}

static void update(struct pano_server *server) {
	S.n = 0;
	S.sel = 0;
	const char *q = S.q;
	while (*q == ' ') q++;
	struct pano_window *w;
	if (*q == '?') {
		const char *c = q + 1;
		while (*c == ' ') c++;
		howto_results(c, 500);
		char ask[PATH_MAX], esc[600];
		size_t k = 0;
		for (const char *p = c; *p && k < sizeof(esc) - 5; p++) {
			if (*p == '\'') { memcpy(esc + k, "'\\''", 4); k += 4; }
			else esc[k++] = *p;
		}
		esc[k] = 0;
		if (*c && own_app_path("panorama-ask", ask, sizeof(ask))) {
			struct result r = { .kind = R_CMD, .score = 1 };
			snprintf(r.label, sizeof(r.label), "Ask the local AI:  %s", c);
			snprintf(r.detail, sizeof(r.detail), "in a terminal (a local model if one runs here; else how to set one up)");
			snprintf(r.cmd, sizeof(r.cmd), "%s -e sh -c '\"%s\" \"$0\"; printf \"\\n(Enter closes) \"; read x' '%s'",
				server->term ? server->term : "foot", ask, esc);
			snprintf(r.icon, sizeof(r.icon), "help-browser");
			add(&r);
		}
		if (!S.n) {
			struct result r = { .kind = R_CALC, .score = 0 };
			snprintf(r.label, sizeof(r.label), "? how do I ...");
			snprintf(r.detail, sizeof(r.detail), "ask about Panorama: lock, full screen, theme, volume ...");
			snprintf(r.cmd, sizeof(r.cmd), "? how do I ");
			add(&r);
		}
		return;
	}
	if (!strncasecmp(q, "how", 3) && (q[3] == ' ' || !q[3])) howto_results(q, 40);
	if (*q == '>') {
		const char *c = q + 1;
		while (*c == ' ') c++;
		struct result r = { .kind = R_CMD, .score = 1000 };
		snprintf(r.label, sizeof(r.label), "Run:  %s", *c ? c : "...");
		snprintf(r.detail, sizeof(r.detail), "shell command");
		snprintf(r.cmd, sizeof(r.cmd), "%s", c);
		snprintf(r.icon, sizeof(r.icon), "utilities-terminal");
		add(&r);
		return;
	}
	double v;
	if (calculate(q, &v)) {
		struct result r = { .kind = R_CALC, .score = 1000 };
		snprintf(r.label, sizeof(r.label), "= %.12g", v);
		snprintf(r.detail, sizeof(r.detail), "Enter: put the result in the field");
		snprintf(r.cmd, sizeof(r.cmd), "%.12g", v);
		snprintf(r.icon, sizeof(r.icon), "accessories-calculator");
		add(&r);
	}
	/* open windows: with no query, all of them, most recent first (a task list) */
	wl_list_for_each(w, &server->windows, link) {
		if (!w->mapped) continue;
		const char *id = win_app_id(w) ? win_app_id(w) : "";
		int m = *q ? fmax(match(win_name(w), q), match(id, q)) : 50;
		if (!m) continue;
		struct result r = { .kind = R_WINDOW, .score = m + 15, .win = w };
		if (!*q) r.score = 100 + (int)fmin(800, w->last);
		snprintf(r.label, sizeof(r.label), "%s", win_name(w));
		snprintf(r.detail, sizeof(r.detail), "open window%s  ·  %s", w->k == 0 ? ", hidden" : "", tasks_summary(w));
		snprintf(r.icon, sizeof(r.icon), "%s", id);
		add(&r);
	}
	if (!*q) return;
	for (int i = 0; i < napps; i++) {
		struct app *a = &apps[i];
		if (!a->name[0]) continue;
		int m = match(a->name, q);
		m = fmax(m, match(a->id, q) - 10);
		if (a->generic[0]) m = fmax(m, match(a->generic, q) - 20);
		if (a->keywords[0] && strcasestr(a->keywords, q)) m = fmax(m, 25);
		if (!m) continue;
		struct result r = { .kind = R_APP, .score = m };
		snprintf(r.label, sizeof(r.label), "%s", a->name);
		snprintf(r.detail, sizeof(r.detail), "%s", a->generic[0] ? a->generic : "app");
		snprintf(r.icon, sizeof(r.icon), "%s", a->icon);
		snprintf(r.cmd, sizeof(r.cmd), "%s", a->exec);
		add(&r);
	}
	if (strlen(q) >= 2) {
		const char *home = getenv("HOME");
		size_t hl = home ? strlen(home) : 0;
		for (int i = 0; i < nfiles; i++) {
			const char *base = strrchr(files[i], '/');
			base = base ? base + 1 : files[i];
			int m = match(base, q);
			if (!m) continue;
			int depth = 0;
			for (const char *p = files[i] + hl; *p; p++) depth += *p == '/';
			struct result r = { .kind = R_FILE, .score = m - 25 - depth * 2 };
			snprintf(r.label, sizeof(r.label), "%s", base);
			snprintf(r.detail, sizeof(r.detail), "~%s", files[i] + hl);
			snprintf(r.icon, sizeof(r.icon), "text-x-generic");
			snprintf(r.cmd, sizeof(r.cmd), "%s", files[i]);
			add(&r);
		}
	}
}

bool search_active(void) { return S.open; }

void search_close(struct pano_server *server) {
	S.open = false;
	server_schedule_frame(server);
}

void search_toggle(struct pano_server *server) {
	if (S.open) {
		search_close(server);
		return;
	}
	S.open = true;
	S.q[0] = 0;
	refresh_indexes();
	update(server);
	server_schedule_frame(server);
}

static bool window_alive(struct pano_server *server, struct pano_window *win) {
	struct pano_window *w;
	wl_list_for_each(w, &server->windows, link) if (w == win && w->mapped) return true;
	return false;
}

static void activate(struct pano_server *server, int i) {
	if (i < 0 || i >= S.n) return;
	struct result *r = &S.r[i];
	char cmd[1200];
	switch (r->kind) {
	case R_CALC:
		snprintf(S.q, sizeof(S.q), "%s", r->cmd);
		update(server);
		server_schedule_frame(server);
		return;
	case R_WINDOW:
		if (!window_alive(server, r->win)) break;
		if (server->shell->in_overview) shell_toggle_overview(server, r->win);
		else {
			if (r->win->k == 0) r->win->k = 1;
			shell_promote(r->win);
		}
		break;
	case R_APP: case R_CMD:
		if (r->cmd[0]) launch(server, r->cmd);
		break;
	case R_HOWTO:
		notice(server, "%s", r->cmd);   /* the answer, for a while */
		wlr_log(WLR_INFO, "how-to: %s", r->label);
		break;
	case R_FILE: {
		config_open_cmd(r->cmd, cmd, sizeof(cmd));
		launch(server, cmd);
		break;
	}
	}
	search_close(server);
}

void search_key(struct pano_server *server, xkb_keysym_t sym, const char *utf8, uint32_t mods) {
	switch (sym) {
	case XKB_KEY_Escape:
		search_close(server);
		return;
	case XKB_KEY_Return: case XKB_KEY_KP_Enter:
		activate(server, S.sel);
		return;
	case XKB_KEY_Down: case XKB_KEY_Tab:
		if (S.n) { S.sel = (S.sel + 1) % S.n; a11y_say(S.r[S.sel].label); }
		break;
	case XKB_KEY_Up: case XKB_KEY_ISO_Left_Tab:
		if (S.n) { S.sel = (S.sel + S.n - 1) % S.n; a11y_say(S.r[S.sel].label); }
		break;
	case XKB_KEY_BackSpace: {
		size_t l = strlen(S.q);
		if (mods & WLR_MODIFIER_CTRL) {
			while (l && S.q[l - 1] == ' ') l--;
			while (l && S.q[l - 1] != ' ') l--;
		} else {
			while (l && ((unsigned char)S.q[l - 1] & 0xc0) == 0x80) l--;   /* a whole UTF-8 character */
			if (l) l--;
		}
		S.q[l] = 0;
		update(server);
		break;
	}
	default:
		if (mods & (WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO)) {
			if ((mods & WLR_MODIFIER_CTRL) && sym == XKB_KEY_u) { S.q[0] = 0; update(server); }
			break;
		}
		if (utf8 && (unsigned char)utf8[0] >= 0x20 && utf8[0] != 0x7f && strlen(S.q) + strlen(utf8) < sizeof(S.q) - 1) {
			strcat(S.q, utf8);
			update(server);
		}
	}
	server_schedule_frame(server);
}

bool search_click(struct pano_server *server, double x, double y) {
	if (!S.open) return false;
	for (int i = 0; i < S.n; i++) {
		struct wlr_box b = S.r[i].box;
		if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) {
			activate(server, i);
			return true;
		}
	}
	if (!(x >= S.field.x && x < S.field.x + S.field.width && y >= S.field.y && y < S.field.y + S.field.height)) {
		search_close(server);
	}
	return true;
}

void search_motion(struct pano_server *server, double x, double y) {
	if (!S.open) return;
	for (int i = 0; i < S.n; i++) {
		struct wlr_box b = S.r[i].box;
		if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height && S.sel != i) {
			S.sel = i;
			server_schedule_frame(server);
		}
	}
}

void search_render(struct pano_server *server, struct wlr_render_pass *pass, double ox, double oy) {
	if (!S.open) return;
	struct wlr_box sb;
	if (!screen_box(server, &sb)) return;
	double u = sb.height / 1080.0;
	int w = (int)fmax(560 * u, fmin(sb.width * 0.42, 900 * u));
	int x = sb.x + (sb.width - w) / 2, y = sb.y + (int)lround(sb.height * 0.12);
	/* the rows' sizes: search.row.height, icon_size, text_size, pad_x when themed */
	int fh = (int)lround(64 * u), rh = wmetric("search", WK_ROW, WP_HEIGHT, u, (int)lround(54 * u));
	int pad = wmetric("search", WK_ROW, WP_PAD_X, u, (int)lround(18 * u));
	int h = fh + (S.n ? S.n * rh + pad : 0);
	/* a shade over the screen, then the panel */
	ui_rect(pass, sb, ox, oy, theme_color("search.scrim"));
	ui_widget(pass, (struct wlr_box){ x, y, w, h }, ox, oy, u, "search", WK_PANEL, W_NORMAL);
	ui_rect(pass, (struct wlr_box){ x, y + fh - (int)lround(2 * u), w, (int)fmax(1, lround(2 * u)) }, ox, oy, theme_color("search.field.accent"));
	ui_widget(pass, (struct wlr_box){ x, y, w, fh }, ox, oy, u, "search", WK_FIELD, W_FOCUSED);
	S.field = (struct wlr_box){ x, y, w, h };
	int px = (int)lround(28 * u);
	int tx = x + pad, ty = y + (fh - (int)lround(px * 1.35)) / 2;
	int tw = S.q[0] ? ui_text(pass, S.q, px, theme_color("search.field.fg"), tx, ty, ox, oy, w - 2 * pad, false)
		: (ui_text(pass, "Search apps, windows, files  ·  = sums  ·  > commands", px, theme_color("search.field.fg_dim"), tx, ty, ox, oy, w - 2 * pad, false), 0);
	ui_rect(pass, (struct wlr_box){ tx + tw + 2, ty + (int)lround(4 * u), (int)fmax(2, lround(2 * u)), (int)lround(px * 1.2) },
		ox, oy, theme_color("search.field.accent"));   /* the caret */
	int ry = y + fh + pad / 2;
	int ic = wmetric("search", WK_ROW, WP_ICON_SIZE, u, (int)lround(36 * u));
	int lpx = wmetric("search", WK_ROW, WP_TEXT_SIZE, u, (int)lround(22 * u));
	int dpx = lpx == (int)lround(22 * u) ? (int)lround(15 * u) : lpx * 15 / 22;   /* the detail line: in proportion */
	/* the label and detail lines: today's places, or stacked in the middle of a themed row */
	int ly = (int)lround(6 * u), dy = (int)lround(32 * u);
	if (rh != (int)lround(54 * u) || lpx != (int)lround(22 * u)) {
		int both = lpx * 135 / 100 + dpx * 135 / 100;
		ly = (rh - both) / 2;
		dy = ly + lpx * 135 / 100;
	}
	for (int i = 0; i < S.n; i++, ry += rh) {
		struct result *r = &S.r[i];
		r->box = (struct wlr_box){ x, ry, w, rh };
		ui_widget(pass, (struct wlr_box){ x + pad / 2, ry, w - pad, rh }, ox, oy, u, "search", WK_ROW, i == S.sel ? W_ACTIVE : W_NORMAL);
		ui_icon(pass, r->icon, r->label, (struct wlr_box){ x + pad, ry + (rh - ic) / 2, ic, ic }, ox, oy, 1);
		int lx = x + pad * 2 + ic;
		int lw = ui_text(pass, r->label, lpx, wcolor("search", WK_ROW, i == S.sel ? W_ACTIVE : W_NORMAL, WP_FG), lx, ry + ly, ox, oy,
			(int)(w * 0.55), false);
		(void)lw;
		ui_text(pass, r->detail, dpx, wcolor("search", WK_ROW, i == S.sel ? W_ACTIVE : W_NORMAL, WP_FG_DIM), lx, ry + dy, ox, oy,
			w - (lx - x) - pad, false);
	}
}
