/* panorama-clock: the clock as an app of its own (IDEAS 86, 88). As a tile:
 * the time and the date, like the clock Panorama drew in a free cell. In
 * front (click it): the month, uptime and load, launchers for the time
 * things, and what comes up (feature-clock-time-services): the personal
 * agenda (~/.config/panorama/agenda), the next systemd timers (user and
 * system), cron jobs, running services and failed ones. The system part is
 * gathered by a child shell every 30 s while in front, into a file; drawing
 * never waits for it. It learns where it is from $PANORAMA_STATE. */
#define _GNU_SOURCE
#include <linux/input-event-codes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "client.h"

static char kbd_layout[96];   /* the keyboard layout shown, "" with one (on_line) */

#define FG theme_color("clock.title.fg")
#define DIM theme_color("clock.body.fg")
#define ACCENT theme_color("clock.panel.accent")

struct button { int x, y, w, h; const char *label, *hint, *cmd; bool off; };

static const struct button launchers[] = {
	{ 0, 0, 0, 0, "Year calendar", "cal -y", "cal -y 2>/dev/null || cal; printf '\\n(Enter closes) '; read x", false },
	{ 0, 0, 0, 0, "Timers and cron", "systemd timers, crontab",
		"systemctl --user list-timers --no-pager 2>/dev/null; systemctl list-timers --no-pager 2>/dev/null; "
		"echo; crontab -l 2>/dev/null || echo 'no crontab'; printf '\\n(Enter closes) '; read x", false },
	{ 0, 0, 0, 0, "Services", "what runs",
		"rc-status 2>/dev/null || systemctl --user list-units --type=service --no-pager; printf '\\n(Enter closes) '; read x", false },
	{ 0, 0, 0, 0, "System monitor", "htop", "htop 2>/dev/null || top", false },
	{ 0, 0, 0, 0, "Agenda", "~/.config/panorama/agenda", NULL, false },   /* cmd: agenda_cmd */
};
#define NB ((int)(sizeof(launchers) / sizeof(launchers[0])))
#define AGENDA (NB - 1)
static struct button btn[NB];

/* ---- the agenda: a plain file, one entry a line:
 *   2026-12-24 18:00 Dinner      (a date; the time may be left out)
 *   Mon 09:00 Stand-up           (every week; Mon .. Sun)
 *   daily 13:00 Walk
 *   # a comment                                                        ---- */

#define NA 64
static struct entry { time_t when; bool timed, daily; char text[96]; } ag[NA];
static int nag;
static char agenda_cmd[PATH_MAX + 64];

static void agenda_path(char *out, size_t n) {
	const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
	if (x && *x) snprintf(out, n, "%s/panorama/agenda", x);
	else snprintf(out, n, "%s/.config/panorama/agenda", h ? h : "");
}

static int by_when(const void *a, const void *b) {
	const struct entry *x = a, *y = b;
	return x->when < y->when ? -1 : x->when > y->when;
}

/* the entries from today on for a week, read again when the file changes */
static void agenda_load(time_t now) {
	static time_t mtime, day;
	char p[PATH_MAX], line[256];
	agenda_path(p, sizeof(p));
	struct stat st;
	struct tm t0;
	localtime_r(&now, &t0);
	t0.tm_hour = t0.tm_min = t0.tm_sec = 0;
	t0.tm_isdst = -1;
	time_t today = mktime(&t0);
	if (stat(p, &st) != 0) { nag = 0; mtime = 0; return; }
	if (st.st_mtime == mtime && today == day) return;
	mtime = st.st_mtime;
	day = today;
	nag = 0;
	FILE *f = fopen(p, "r");
	if (!f) return;
	static const char *const wd[] = { "sun", "mon", "tue", "wed", "thu", "fri", "sat" };
	while (fgets(line, sizeof(line), f) && nag < NA) {
		line[strcspn(line, "\r\n")] = 0;
		char w1[16] = "", w2[16] = "";
		int used = 0;
		if (line[0] == '#' || sscanf(line, "%15s%n", w1, &used) != 1) continue;
		const char *rest = line + used;
		int hh = -1, mm = 0, u2 = 0;
		if (sscanf(rest, " %15s%n", w2, &u2) == 1 && sscanf(w2, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh < 24 && mm >= 0 && mm < 60) rest += u2;
		else hh = -1;
		while (*rest == ' ') rest++;
		int y, mo, d, dow = -1;
		bool daily = !strcasecmp(w1, "daily");
		for (int i = 0; i < 7; i++) if (!strncasecmp(w1, wd[i], 3)) dow = i;
		for (int k = 0; k < 7 && nag < NA; k++) {   /* the week ahead */
			struct tm t = t0;
			t.tm_mday += k;
			t.tm_isdst = -1;
			mktime(&t);
			bool match;
			if (sscanf(w1, "%d-%d-%d", &y, &mo, &d) == 3) match = t.tm_year + 1900 == y && t.tm_mon + 1 == mo && t.tm_mday == d;
			else match = daily || t.tm_wday == dow;
			if (!match) continue;
			t.tm_hour = hh >= 0 ? hh : 0;
			t.tm_min = hh >= 0 ? mm : 0;
			t.tm_isdst = -1;
			struct entry *e = &ag[nag];
			e->when = mktime(&t);
			e->timed = hh >= 0;
			if (e->timed && e->when + 3600 < now) continue;   /* over (an hour ago) */
			snprintf(e->text, sizeof(e->text), "%s", rest);
			e->daily = daily;
			nag++;
			if (dow >= 0 || daily) break;   /* a repeating one: only its next time */
		}
	}
	fclose(f);
	qsort(ag, (size_t)nag, sizeof(ag[0]), by_when);
}

/* an agenda entry on day d of the shown month (a dot in the calendar) */
static bool agenda_on(const struct tm *now, int d) {
	for (int i = 0; i < nag; i++) {
		struct tm t;
		localtime_r(&ag[i].when, &t);
		if (!ag[i].daily && t.tm_year == now->tm_year && t.tm_mon == now->tm_mon && t.tm_mday == d) return true;
	}
	return false;
}

/* ---- timers, cron, services: a child shell writes them to a file ---- */

#define INFO_S 30
static const char gather[] =
	"tm() { awk -v w=$1 '{u=\"\"; for(i=1;i<=NF;i++) if($i ~ /\\.timer$/){u=$i;break}"
	" if(u != \"\" && $2 ~ /^[0-9][0-9][0-9][0-9]-/) print \"T\\t\" $2 \" \" $3 \"\\t\" u \"\\t\" w}'; }\n"
	"printf 'S\\t%s\\t%s\\n' \"$(systemctl --user list-units --type=service --state=running --no-legend --plain 2>/dev/null | wc -l)\""
	" \"$(systemctl list-units --type=service --state=running --no-legend --plain 2>/dev/null | wc -l)\"\n"
	"{ systemctl --user --failed --no-legend --plain 2>/dev/null; systemctl --failed --no-legend --plain 2>/dev/null; }"
	" | awk '$1 ~ /\\./ {print \"F\\t\" $1}' | head -n 4\n"
	"{ systemctl --user list-timers --no-pager --no-legend 2>/dev/null | tm user;"
	"  systemctl list-timers --no-pager --no-legend 2>/dev/null | tm system; } | sort | head -n 4\n"
	"crontab -l 2>/dev/null | grep -v '^[[:space:]]*#' | grep -v '^[[:space:]]*$' | grep -v '^[A-Za-z_]*=' | head -n 4 | sed 's/^/C\t/'\n";

static char info_file[PATH_MAX];

static void info_refresh(void) {
	static time_t last;
	time_t now = time(NULL);
	if (last && now - last < INFO_S) return;
	last = now;
	if (getenv("PANORAMA_CLOCK_INFO")) { snprintf(info_file, sizeof(info_file), "%s", getenv("PANORAMA_CLOCK_INFO")); return; }   /* tests */
	const char *rt = getenv("XDG_RUNTIME_DIR");
	snprintf(info_file, sizeof(info_file), "%s/panorama-clock-%d", rt && *rt ? rt : "/tmp", (int)getpid());
	if (fork() == 0) {   /* SIGCHLD is ignored: no zombie */
		char tmp[PATH_MAX + 8], cmd[sizeof(gather) + 2 * PATH_MAX + 64];
		snprintf(tmp, sizeof(tmp), "%s.new", info_file);
		snprintf(cmd, sizeof(cmd), "{\n%s} > '%s' 2>/dev/null && mv -f '%s' '%s'", gather, tmp, tmp, info_file);
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
}

/* the "Coming up" list under the launchers */
static void coming_up(struct app *a, time_t now, int x, int y, int w, int bottom, double u) {
	int px = (int)(24 * u), row = (int)(36 * u);
	char s[256], when[48];
	app_text(a, x, y, (int)(34 * u), DIM, "Coming up", 0);
	y += (int)(60 * u);
	struct tm tn;
	localtime_r(&now, &tn);
	int shown = 0;
	for (int i = 0; i < nag && i < 5 && y + row <= bottom; i++) {
		struct tm t;
		localtime_r(&ag[i].when, &t);
		int days = (int)((ag[i].when - now + (tn.tm_hour * 3600 + tn.tm_min * 60 + tn.tm_sec)) / 86400);
		char day[24];
		if (days <= 0) snprintf(day, sizeof(day), "today");
		else if (days == 1) snprintf(day, sizeof(day), "tomorrow");
		else strftime(day, sizeof(day), "%a %e", &t);
		if (ag[i].timed) { char hm[8]; strftime(hm, sizeof(hm), "%H:%M", &t); snprintf(when, sizeof(when), "%s %s", day, hm); }
		else snprintf(when, sizeof(when), "%s", day);
		app_fill(a, x, y + px / 4, (int)(6 * u), px, ACCENT);
		app_text(a, x + (int)(18 * u), y, px, theme_color("clock.button.hint"), when, 0);
		app_text(a, x + (int)(240 * u), y, px, FG, ag[i].text, w - (int)(240 * u));
		y += row;
		shown++;
	}
	if (!shown) {
		app_text(a, x, y, px, theme_color("clock.button.hint"), "Nothing in the agenda this week (the Agenda button adds some)", w);
		y += row;
	}
	y += row / 3;
	FILE *f = info_file[0] ? fopen(info_file, "r") : NULL;
	if (!f) {
		if (y + row <= bottom) app_text(a, x, y, px, theme_color("clock.button.hint"), "timers and services: looking ...", w);
		return;
	}
	char line[512];
	int crons = 0;
	while (fgets(line, sizeof(line), f) && y + row <= bottom) {
		line[strcspn(line, "\r\n")] = 0;
		char *f1 = strchr(line, '\t');
		if (!f1) continue;
		*f1++ = 0;
		if (!strcmp(line, "T")) {   /* T date time, unit, user|system */
			char *f2 = strchr(f1, '\t'), *f3 = f2 ? strchr(f2 + 1, '\t') : NULL;
			if (!f2) continue;
			*f2++ = 0;
			if (f3) *f3 = 0;
			struct tm t = {0};
			char *end = strptime(f1, "%Y-%m-%d %H:%M:%S", &t);
			if (!end) continue;
			t.tm_isdst = -1;
			time_t tt = mktime(&t);
			long left = (long)(tt - now);
			if (left < 0) left = 0;
			if (left < 3600) snprintf(when, sizeof(when), "in %ld min", (left + 59) / 60);
			else if (left < 86400) snprintf(when, sizeof(when), "in %ld h %02ld", left / 3600, left % 3600 / 60);
			else strftime(when, sizeof(when), "%a %H:%M", &t);
			char *dot = strstr(f2, ".timer");
			if (dot) *dot = 0;
			snprintf(s, sizeof(s), "%s%s", f2, f3 && !strcmp(f3 + 1, "user") ? "  (yours)" : "");
			app_text(a, x + (int)(18 * u), y, px, theme_color("clock.button.hint"), when, 0);
			app_text(a, x + (int)(240 * u), y, px, DIM, s, w - (int)(240 * u));
			y += row;
		} else if (!strcmp(line, "C")) {
			if (!crons++) { app_text(a, x + (int)(18 * u), y, px, theme_color("clock.button.hint"), "cron", 0); }
			app_text(a, x + (int)(240 * u), y, px, DIM, f1, w - (int)(240 * u));
			y += row;
		} else if (!strcmp(line, "S")) {
			char *f2 = strchr(f1, '\t');
			if (f2) *f2++ = 0;
			snprintf(s, sizeof(s), "%s of yours, %s of the system running", f1, f2 ? f2 : "?");
			app_text(a, x + (int)(18 * u), y, px, theme_color("clock.button.hint"), "services", 0);
			app_text(a, x + (int)(240 * u), y, px, DIM, s, w - (int)(240 * u));
			y += row;
		} else if (!strcmp(line, "F")) {
			app_text(a, x + (int)(18 * u), y, px, theme_color("clock.weekend.fg"), "failed", 0);
			app_text(a, x + (int)(240 * u), y, px, FG, f1, w - (int)(240 * u));
			y += row;
		}
	}
	fclose(f);
}

static void small_view(struct app *a, struct tm *tm) {
	char hm[16], sec[8], date[64];
	strftime(hm, sizeof(hm), "%H:%M", tm);
	strftime(sec, sizeof(sec), "%S", tm);
	strftime(date, sizeof(date), "%A %e %B", tm);
	double fs = a->h / 9.0;
	int x = (int)(fs * 1.2), y = (int)(a->h * 0.18);
	int wd = app_text(a, x, y, (int)(fs * 3.4), FG, hm, 0);
	app_text(a, x + wd + (int)(fs * 0.2), y + (int)(fs * 1.9), (int)(fs * 1.2), theme_color("clock.seconds.fg"), sec, 0);
	app_text(a, x, y + (int)(fs * 3.6), (int)(fs * 0.95), theme_color("clock.date.fg"), date, 0);
	app_text(a, x, y + (int)(fs * 5.2), (int)(fs * 0.62), theme_color("clock.meta.fg"), "click: calendar and time tools", 0);
}

static void month(struct app *a, struct tm *now, int x, int y, int px) {
	char title[64];
	strftime(title, sizeof(title), "%B %Y", now);
	app_text(a, x, y, (int)(px * 1.2), FG, title, 0);
	y += px * 2;
	static const char *const wd[] = { "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" };
	int cw = px * 2.4;
	for (int i = 0; i < 7; i++) app_text(a, x + i * cw, y, px, i >= 5 ? theme_color("clock.weekend.fg") : DIM, wd[i], 0);
	y += (int)(px * 1.7);
	struct tm first = *now;
	first.tm_mday = 1;
	mktime(&first);
	int col = (first.tm_wday + 6) % 7;   /* Monday first */
	struct tm last = *now;
	last.tm_mon++; last.tm_mday = 0;
	mktime(&last);
	for (int d = 1; d <= last.tm_mday; d++) {
		char s[4];
		snprintf(s, sizeof(s), "%d", d);
		if (d == now->tm_mday) app_fill(a, x + col * cw - px / 3, y - px / 6, (int)(px * 1.9), (int)(px * 1.45), ACCENT);
		app_text(a, x + col * cw, y, px, d == now->tm_mday ? theme_color("clock.today.fg") : FG, s, 0);
		if (agenda_on(now, d)) app_fill(a, x + col * cw + px / 3, y + (int)(px * 1.2), px / 4 + 1, px / 4 + 1, ACCENT);
		if (++col == 7) { col = 0; y += (int)(px * 1.7); }
	}
}

static void big_view(struct app *a, struct tm *tm) {
	char hm[16], sec[8], date[64], up[128];
	strftime(hm, sizeof(hm), "%H:%M", tm);
	strftime(sec, sizeof(sec), "%S", tm);
	strftime(date, sizeof(date), "%A %e %B %Y", tm);
	double u = a->h / 1080.0;
	int m = (int)(70 * u);
	int wd = app_text(a, m, m, (int)(190 * u), FG, hm, 0);
	app_text(a, m + wd + (int)(16 * u), m + (int)(105 * u), (int)(64 * u), theme_color("clock.seconds.fg"), sec, 0);
	app_text(a, m, m + (int)(250 * u), (int)(46 * u), theme_color("clock.date.fg"), date, 0);
	/* uptime and load */
	double upt = 0, l1 = 0, l5 = 0;
	FILE *f = fopen("/proc/uptime", "r");
	if (f) { if (fscanf(f, "%lf", &upt) != 1) upt = 0; fclose(f); }
	f = fopen("/proc/loadavg", "r");
	if (f) { if (fscanf(f, "%lf %lf", &l1, &l5) != 2) l1 = l5 = 0; fclose(f); }
	int days = (int)(upt / 86400), hours = (int)(upt / 3600) % 24, mins = (int)(upt / 60) % 60;
	snprintf(up, sizeof(up), "up %s%d%s%d:%02d  ·  load %.2f %.2f", days ? "" : "", days, days ? " d " : "", hours, mins, l1, l5);
	if (!days) snprintf(up, sizeof(up), "up %d:%02d  ·  load %.2f %.2f", hours, mins, l1, l5);
	if (kbd_layout[0]) snprintf(up + strlen(up), sizeof(up) - strlen(up), "  ·  keyboard %s", kbd_layout);
	app_text(a, m, m + (int)(320 * u), (int)(30 * u), DIM, up, 0);
	month(a, tm, m, m + (int)(420 * u), (int)(30 * u));
	/* the launchers, right */
	int bx = a->w / 2 + (int)(40 * u), by = m, bw = a->w - bx - m, bh = (int)(84 * u);
	app_text(a, bx, by, (int)(34 * u), DIM, "Time things", 0);
	by += (int)(70 * u);
	for (int i = 0; i < NB; i++) {
		btn[i] = launchers[i];
		btn[i].x = bx; btn[i].y = by; btn[i].w = bw; btn[i].h = bh - (int)(14 * u);
		app_widget(a, "clock", WK_BUTTON, btn[i].off ? W_DISABLED : W_NORMAL, bx, by, bw, btn[i].h);
		app_fill(a, bx, by, (int)(6 * u), btn[i].h, btn[i].off ? theme_color("clock.button.disabled.border") : ACCENT);
		app_text(a, bx + (int)(30 * u), by + (int)(8 * u), (int)(30 * u), wcolor("clock", WK_BUTTON, btn[i].off ? W_DISABLED : W_NORMAL, WP_FG), btn[i].label, bw - (int)(40 * u));
		app_text(a, bx + (int)(30 * u), by + (int)(42 * u), (int)(22 * u), theme_color("clock.button.hint"), btn[i].hint, bw - (int)(40 * u));
		by += bh;
	}
	coming_up(a, time(NULL), bx, by + (int)(20 * u), bw, a->h - m, u);
}

/* the keyboard layout in use, when there are several (feature-keyboard-layouts):
 * the state API's "keyboard layout=de index=2 of=2" line */
static void on_line(struct app *a, const char *line) {
	if (strncmp(line, "keyboard ", 9)) return;
	const char *l = strstr(line, "layout="), *o = strstr(line, " of=");
	char now[96] = "";
	if (l && o && atoi(o + 4) > 1) {
		l += 7;
		snprintf(now, sizeof(now), "%.*s", (int)strcspn(l, " "), l);
	}
	if (strcmp(now, kbd_layout)) { snprintf(kbd_layout, sizeof(kbd_layout), "%s", now); app_redraw(a); }
}

static void draw(struct app *a) {
	app_widget(a, "clock", WK_PANEL, W_NORMAL, 0, 0, a->w, a->h);
	time_t t = time(NULL);
	struct tm tm;
	localtime_r(&t, &tm);
	memset(btn, 0, sizeof(btn));
	agenda_load(t);
	if (app_front(a)) { info_refresh(); big_view(a, &tm); }
	else small_view(a, &tm);
}

static void click(struct app *a, int x, int y, int button) {
	if (button != BTN_LEFT) return;
	for (int i = 0; i < NB; i++) {
		struct button *b = &btn[i];
		if (i == AGENDA && b->w && x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) {
			char p[PATH_MAX];
			agenda_path(p, sizeof(p));
			char *slash = strrchr(p, '/');
			if (slash) { *slash = 0; snprintf(agenda_cmd, sizeof(agenda_cmd), "mkdir -p '%s'", p); *slash = '/'; }
			char cmd[sizeof(agenda_cmd) + PATH_MAX * 2 + 200];
			/* a first file says how it works */
			snprintf(cmd, sizeof(cmd), "%s; [ -e '%s' ] || printf '# one entry a line: 2026-12-24 18:00 Dinner | Mon 09:00 Stand-up | daily 13:00 Walk\\n' > '%s'; ${EDITOR:-nano} '%s' || vi '%s'",
				agenda_cmd, p, p, p, p);
			app_launch_in_terminal(cmd);
			return;
		}
		if (b->w && !b->off && b->cmd && x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) {
			app_launch_in_terminal(b->cmd);
			return;
		}
	}
}

int main(void) {
	static const struct app_ops ops = { .draw = draw, .click = click, .tick_ms = 1000, .line = on_line };
	int st = app_run("panorama-clock", "Clock", &ops, NULL);
	if (info_file[0] && !getenv("PANORAMA_CLOCK_INFO")) unlink(info_file);
	return st;
}
