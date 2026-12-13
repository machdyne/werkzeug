/*
 * Werkzeug Toolbelt: the menu (tb_menu.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "tb_menu.h"

static void say(struct tb_menu *m, const char *s) { if (m->out) m->out(m->ctx, s); }

static int ieq(const char *a, const char *b) {
	while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
	return *a == 0 && *b == 0;
}

/* a file name without its extension equals name? */
static int ieq_stem(const char *file, const char *name) {
	const char *dot = strrchr(file, '.');
	size_t n = dot ? (size_t)(dot - file) : strlen(file);
	if (strlen(name) != n) return 0;
	for (size_t i = 0; i < n; i++)
		if (tolower((unsigned char)file[i]) != tolower((unsigned char)name[i])) return 0;
	return 1;
}

int tb_menu_find(const struct tb_menu *m, const char *name) {
	for (int i = 0; i < m->napps; i++)
		if (ieq(m->apps[i].file, name) || ieq_stem(m->apps[i].file, name)) return i;
	for (int i = 0; i < m->napps; i++)
		if (ieq(m->apps[i].name, name)) return i;
	return -1;
}

static int first_ok(const struct tb_menu *m) {
	for (int i = 0; i < m->napps; i++) if (m->apps[i].ok) return i;
	return -1;
}

static void settle(struct tb_menu *m) {
	if (m->deflt < 0 || m->deflt >= m->napps || !m->apps[m->deflt].ok) m->deflt = first_ok(m);
	if (m->shown < 0 || m->shown >= m->napps || !m->apps[m->shown].ok) m->shown = m->deflt;
	if (m->shown < 0) m->held = 1;         /* nothing to start */
}

void tb_menu_init(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt,
                  uint32_t timeout_ms, int held, const char *header,
                  void (*out)(void *ctx, const char *s), void *ctx) {
	memset(m, 0, sizeof *m);
	m->apps = apps;
	m->napps = napps;
	m->deflt = deflt;
	m->shown = deflt;
	m->timeout_ms = m->left_ms = timeout_ms;
	m->held = held;
	m->header = header;
	m->out = out;
	m->ctx = ctx;
	m->last_s = -1;
	settle(m);
}

void tb_menu_apps(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt) {
	m->apps = apps;
	m->napps = napps;
	m->deflt = deflt;
	m->shown = deflt;
	m->held = 1;
	settle(m);
}

void tb_menu_hold(struct tb_menu *m) {
	if (!m->held) {
		m->held = 1;
		say(m, "\r\ncountdown stopped (h: help)\r\n> ");
	}
}

void tb_menu_draw(struct tb_menu *m) {
	char s[160];
	say(m, "\r\n");
	if (m->header) { say(m, m->header); say(m, "\r\n"); }
	if (!m->napps) say(m, "  no apps: copy .uf2 files into apps/ on the drive, then r\r\n");
	for (int i = 0; i < m->napps; i++) {
		const struct tb_app *a = &m->apps[i];
		if (a->ok)
			snprintf(s, sizeof s, "%c %2d  %-28.28s %-20.20s %5lu KB\r\n",
			         i == m->deflt ? '*' : ' ', i + 1, a->name, a->file,
			         (unsigned long)((a->size + 1023) / 1024));
		else
			snprintf(s, sizeof s, "  %2d  %-28.28s %s\r\n", i + 1, a->file,
			         a->why ? a->why : "cannot run");
		say(m, s);
	}
	if (m->held) say(m, "> ");
	m->last_s = -1;
}

static void countdown_line(struct tb_menu *m) {
	int s = (int)((m->left_ms + 999) / 1000);
	if (s == m->last_s) return;
	m->last_s = s;
	char buf[120];
	snprintf(buf, sizeof buf, "\rstarting %s in %d s  (any key stops; h: help) ",
	         m->apps[m->shown].name, s);
	say(m, buf);
}

enum tb_action tb_menu_tick(struct tb_menu *m, uint32_t ms) {
	if (m->held || m->shown < 0) return TB_ACT_NONE;
	if (ms >= m->left_ms) {
		m->left_ms = 0;
		m->index = m->shown;
		m->set_default = 0;
		say(m, "\r\n");
		return TB_ACT_START;
	}
	m->left_ms -= ms;
	countdown_line(m);
	return TB_ACT_NONE;
}

void tb_menu_terminal(struct tb_menu *m) {
	if (!m->held) m->left_ms = m->timeout_ms;   /* show the whole countdown */
	tb_menu_draw(m);
}

void tb_menu_drive_write(struct tb_menu *m) {
	if (!m->held) {
		m->held = 1;
		say(m, "\r\nthe drive was written: countdown stopped (r: read apps/ again)\r\n> ");
	}
}

void tb_menu_button_down(struct tb_menu *m) {
	if (!m->held) {
		m->left_ms = m->timeout_ms < 3000 ? 3000 : m->timeout_ms;
		m->last_s = -1;
	}
}

enum tb_action tb_menu_button(struct tb_menu *m, int long_press) {
	if (m->shown < 0) return TB_ACT_NONE;
	if (long_press) {
		m->index = m->shown;
		m->set_default = 1;
		say(m, "\r\nbutton: start and make default\r\n");
		return TB_ACT_START;
	}
	/* short: the next app that can run, and the countdown again */
	for (int k = 1; k <= m->napps; k++) {
		int i = (m->shown + k) % m->napps;
		if (m->apps[i].ok) { m->shown = i; break; }
	}
	m->blink = m->shown + 1;
	if (m->held) {
		m->held = 0;   /* the button picks: the countdown runs again */
		say(m, "\r\n");
	}
	m->left_ms = m->timeout_ms;
	m->last_s = -1;
	return TB_ACT_NONE;
}

static const char help[] =
	"\r\n  Enter         start the app shown (*: the default)\r\n"
	"  3             start app 3\r\n"
	"  start NAME    start an app by name\r\n"
	"  d 3, d NAME   make it the default\r\n"
	"  l             the list again\r\n"
	"  r             read apps/ again (after copying files)\r\n"
	"  i             information\r\n"
	"  b             the RP2040 bootloader (its own USB drive)\r\n"
	"  BOOT button   next app; held 2 s: start it and make it the default\r\n"
	"  RESET twice   this menu, held open\r\n";

static int app_arg(struct tb_menu *m, const char *arg) {
	char *end;
	long n = strtol(arg, &end, 10);
	int i = (*arg && !*end) ? (int)n - 1 : tb_menu_find(m, arg);
	if (i < 0 || i >= m->napps) { say(m, "no such app\r\n"); return -1; }
	if (!m->apps[i].ok) {
		say(m, m->apps[i].file); say(m, ": ");
		say(m, m->apps[i].why ? m->apps[i].why : "cannot run");
		say(m, "\r\n");
		return -1;
	}
	return i;
}

static enum tb_action command(struct tb_menu *m, char *cmd) {
	while (*cmd == ' ') cmd++;
	char *e = cmd + strlen(cmd);
	while (e > cmd && e[-1] == ' ') *--e = 0;
	char *arg = strchr(cmd, ' ');
	if (arg) { *arg++ = 0; while (*arg == ' ') arg++; } else arg = cmd + strlen(cmd);
	int i;

	if (!*cmd) {
		if (m->shown < 0) { say(m, "nothing to start\r\n"); return TB_ACT_NONE; }
		m->index = m->shown; m->set_default = 0;
		return TB_ACT_START;
	}
	if (isdigit((unsigned char)*cmd) && !*arg) {
		if ((i = app_arg(m, cmd)) < 0) return TB_ACT_NONE;
		m->index = i; m->set_default = 0;
		return TB_ACT_START;
	}
	if (ieq(cmd, "start") || ieq(cmd, "s")) {
		if ((i = app_arg(m, arg)) < 0) return TB_ACT_NONE;
		m->index = i; m->set_default = 0;
		return TB_ACT_START;
	}
	if (ieq(cmd, "default") || ieq(cmd, "d")) {
		if ((i = app_arg(m, arg)) < 0) return TB_ACT_NONE;
		m->index = i;
		m->deflt = m->shown = i;
		return TB_ACT_DEFAULT;
	}
	if (ieq(cmd, "list") || ieq(cmd, "l")) { tb_menu_draw(m); return TB_ACT_NONE; }
	if (ieq(cmd, "rescan") || ieq(cmd, "r")) return TB_ACT_RESCAN;
	if (ieq(cmd, "info") || ieq(cmd, "i")) return TB_ACT_INFO;
	if (ieq(cmd, "bootloader") || ieq(cmd, "b")) return TB_ACT_BOOTLOADER;
	if (ieq(cmd, "help") || ieq(cmd, "h") || ieq(cmd, "?")) { say(m, help); return TB_ACT_NONE; }
	say(m, "unknown command (h: help)\r\n");
	return TB_ACT_NONE;
}

enum tb_action tb_menu_key(struct tb_menu *m, char c) {
	if (!m->held) {
		m->held = 1;
		say(m, "\r\ncountdown stopped (h: help)\r\n> ");
		if (c == '\r' || c == '\n') {          /* the stopping key itself */
			m->nline = 0;
			m->line[0] = (char)c;           /* so the LF of a CR LF is not an Enter */
			return TB_ACT_NONE;
		}
	}
	if (c == '\r' || c == '\n') {
		if (c == '\n' && m->nline == 0 && m->line[0] == '\r') return TB_ACT_NONE;
		m->line[m->nline] = 0;
		say(m, "\r\n");
		char cmd[sizeof m->line];
		strcpy(cmd, m->line);
		m->nline = 0;
		m->line[0] = (char)c;   /* remembers a CR, so a following LF is not a second Enter */
		enum tb_action a = command(m, cmd);
		if (a == TB_ACT_NONE || a == TB_ACT_DEFAULT) say(m, "> ");
		return a;
	}
	if (c == 8 || c == 127) {
		if (m->nline) { m->nline--; say(m, "\b \b"); }
		return TB_ACT_NONE;
	}
	if (c >= 32 && c < 127 && m->nline < (int)sizeof m->line - 1) {
		char s[2] = { c, 0 };
		m->line[m->nline++] = c;
		m->line[m->nline] = 0;
		say(m, s);
	}
	return TB_ACT_NONE;
}
