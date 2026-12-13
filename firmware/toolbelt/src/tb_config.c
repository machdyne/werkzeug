/*
 * Werkzeug Toolbelt: CONFIG.TXT (tb_config.h).
 */

#include <string.h>
#include <ctype.h>
#include "tb_config.h"

const char tb_config_template[] =
	"# Werkzeug Toolbelt settings. Lines starting with # are comments.\r\n"
	"\r\n"
	"# seconds the menu shows before the default app starts; 0: start at once\r\n"
	"# (then press RESET twice quickly for the menu)\r\n"
	"timeout = 8\r\n"
	"\r\n"
	"# the app started after the timeout: a file in apps/ (none: the first)\r\n"
	"# default = dirtyJtag.uf2\r\n"
	"\r\n"
	"# menu: this drive appears while the menu is held open (a key, the BOOT\r\n"
	"# button); always: also during the countdown; off: never\r\n"
	"drive = menu\r\n"
	"\r\n"
	"# the BOOT button picks apps during the menu: on or off\r\n"
	"button = on\r\n"
	"\r\n"
	"# save an app's own flash data when another app starts, and put it back\r\n"
	"keep-data = on\r\n"
	"\r\n"
	"# an app's data area, if its image does not declare it:\r\n"
	"# data.someapp.uf2 = 0x0C0000 256K\r\n";

void tb_config_defaults(struct tb_config *c) {
	memset(c, 0, sizeof *c);
	c->timeout_s = TB_CONFIG_DEFAULT_TIMEOUT;
	c->drive = TB_DRIVE_MENU;
	c->button = 1;
	c->keep_data = 1;
}

static int ieq(const char *a, const char *b) {
	while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
	return *a == 0 && *b == 0;
}

static int onoff(const char *v, int *out) {
	if (ieq(v, "on") || ieq(v, "yes") || ieq(v, "1")) { *out = 1; return 1; }
	if (ieq(v, "off") || ieq(v, "no") || ieq(v, "0")) { *out = 0; return 1; }
	return 0;
}

/* a number: decimal or 0x hex, with an optional K or M */
static int number(const char **p, uint32_t *out) {
	const char *s = *p;
	uint32_t v = 0;
	int base = 10, digits = 0;
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
	for (;; s++, digits++) {
		int d;
		if (*s >= '0' && *s <= '9') d = *s - '0';
		else if (base == 16 && isxdigit((unsigned char)*s)) d = tolower((unsigned char)*s) - 'a' + 10;
		else break;
		if (v > (0xFFFFFFFFu - d) / base) return 0;
		v = v * base + d;
	}
	if (!digits) return 0;
	if (*s == 'k' || *s == 'K') { v <<= 10; s++; }
	else if (*s == 'm' || *s == 'M') { v <<= 20; s++; }
	*out = v;
	*p = s;
	return 1;
}

static int setting(struct tb_config *c, const char *k, const char *v) {
	int b;
	if (ieq(k, "timeout")) {
		const char *p = v;
		uint32_t t;
		if (!number(&p, &t) || *p || t > 3600) return 0;
		c->timeout_s = t;
		return 1;
	}
	if (ieq(k, "default")) {
		if (strlen(v) >= sizeof c->deflt) return 0;
		strcpy(c->deflt, v);
		return 1;
	}
	if (ieq(k, "drive")) {
		if (ieq(v, "menu")) c->drive = TB_DRIVE_MENU;
		else if (ieq(v, "always")) c->drive = TB_DRIVE_ALWAYS;
		else if (ieq(v, "off")) c->drive = TB_DRIVE_OFF;
		else return 0;
		return 1;
	}
	if (ieq(k, "button")) { if (!onoff(v, &b)) return 0; c->button = b; return 1; }
	if (ieq(k, "keep-data")) { if (!onoff(v, &b)) return 0; c->keep_data = b; return 1; }
	if (!strncmp(k, "data.", 5) || !strncmp(k, "DATA.", 5)) {
		const char *app = k + 5, *p = v;
		uint32_t off, size;
		if (!*app || strlen(app) >= sizeof c->data[0].app || c->ndata >= TB_CONFIG_DATA_MAX) return 0;
		if (!number(&p, &off)) return 0;
		while (*p == ' ' || *p == '\t') p++;
		if (!number(&p, &size) || *p || !size) return 0;
		strcpy(c->data[c->ndata].app, app);
		c->data[c->ndata].area.off = off;
		c->data[c->ndata].area.size = size;
		c->ndata++;
		return 1;
	}
	return 0;
}

void tb_config_parse(struct tb_config *c, const char *text, uint32_t len) {
	uint32_t i = 0;
	while (i < len) {
		char line[160];
		uint32_t n = 0;
		while (i < len && text[i] != '\n') {
			if (n < sizeof line - 1) line[n++] = text[i];
			i++;
		}
		i++;
		line[n] = 0;
		char *hash = strchr(line, '#');
		if (hash) *hash = 0;
		/* trim */
		char *s = line, *e;
		while (*s == ' ' || *s == '\t' || *s == '\r') s++;
		e = s + strlen(s);
		while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
		if (!*s) continue;
		char *eq = strchr(s, '=');
		int ok = 0;
		if (eq) {
			*eq = 0;
			char *k = s, *v = eq + 1;
			e = k + strlen(k);
			while (e > k && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
			while (*v == ' ' || *v == '\t') v++;
			ok = *k && setting(c, k, v);
			*eq = '=';
		}
		if (!ok) {
			if (!c->bad_lines) {
				strncpy(c->first_bad, s, sizeof c->first_bad - 1);
				c->first_bad[sizeof c->first_bad - 1] = 0;
			}
			c->bad_lines++;
		}
	}
}

const struct tb_area *tb_config_data(const struct tb_config *c, const char *app) {
	for (int i = 0; i < c->ndata; i++)
		if (ieq(c->data[i].app, app)) return &c->data[i].area;
	return 0;
}
