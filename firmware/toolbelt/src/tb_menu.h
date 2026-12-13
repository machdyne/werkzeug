/*
 * Werkzeug Toolbelt: the menu (README.md, sections 1, 4, 5 and 8), as a
 * state machine with no hardware in it: the firmware feeds it time, keys,
 * button presses, a terminal opening and writes to the drive, and does
 * what it returns. The host tests drive it the same way.
 *
 * Over the serial port the menu takes lines (Enter ends one), so a person
 * and a script use it alike:
 *
 *   (Enter)            start the app shown
 *   3                  start app 3
 *   start NAME         start an app by file or program name
 *   default 3, d NAME  make it the default (kept in Toolbelt's state)
 *   list, l            the menu again
 *   rescan, r          read apps/ again (after copying files)
 *   info, i            versions, the flash, the drive, the active app
 *   bootloader, b      the RP2040's own bootloader (its USB drive)
 *   help, h, ?         this
 *
 * Any key stops the countdown; so do the button and a write to the drive.
 */

#ifndef TB_MENU_H
#define TB_MENU_H

#include <stdint.h>

#define TB_MENU_MAX_APPS 16

struct tb_app {
	char file[64];          /* in apps/ */
	char name[40];          /* program name (or the file's) */
	char version[40];
	uint32_t size;          /* the image's bytes */
	int ok;
	const char *why;        /* if not ok */
};

enum tb_action {
	TB_ACT_NONE,
	TB_ACT_START,           /* start apps[index]; set_default: make it the default too */
	TB_ACT_DEFAULT,         /* make apps[index] the default */
	TB_ACT_BOOTLOADER,
	TB_ACT_RESCAN,
	TB_ACT_INFO,
};

struct tb_menu {
	const struct tb_app *apps;
	int napps;
	int deflt;              /* index, or -1 */
	int shown;              /* the app the countdown and the button are on */
	uint32_t timeout_ms, left_ms;
	int held;               /* countdown stopped */
	char line[80];
	int nline;
	int last_s;             /* the second last shown */
	const char *header;     /* the first line (version, flash, free space) */
	void (*out)(void *ctx, const char *s);
	void *ctx;
	/* results */
	int index;              /* for START and DEFAULT */
	int set_default;        /* START: also make it the default */
	int blink;              /* LED: blink this many times (the shown app's number), then 0 */
};

void tb_menu_init(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt,
                  uint32_t timeout_ms, int held, const char *header,
                  void (*out)(void *ctx, const char *s), void *ctx);
/* new app list (after a rescan); keeps the countdown stopped */
void tb_menu_apps(struct tb_menu *m, const struct tb_app *apps, int napps, int deflt);
void tb_menu_draw(struct tb_menu *m);
enum tb_action tb_menu_tick(struct tb_menu *m, uint32_t ms);
enum tb_action tb_menu_key(struct tb_menu *m, char c);
enum tb_action tb_menu_button(struct tb_menu *m, int long_press);
/* the button went down: the countdown starts again, so a 2 s hold always
 * ends before it does */
void tb_menu_button_down(struct tb_menu *m);
void tb_menu_terminal(struct tb_menu *m);   /* a terminal opened the port */
void tb_menu_drive_write(struct tb_menu *m);
void tb_menu_hold(struct tb_menu *m);
/* the index of the app a name means (file with or without extension, or
 * program name; not case sensitive), or -1 */
int tb_menu_find(const struct tb_menu *m, const char *name);

#endif
