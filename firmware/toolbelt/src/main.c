/*
 * Werkzeug Toolbelt: the menu, the drive and starting apps (README.md).
 *
 * The early entry (tb_early.c) has already decided that the menu runs (an
 * app that starts at once never gets here). This file: the drive, the apps
 * on it, the menu over USB serial, the BOOT button and the LEDs; and, when
 * an app is chosen, putting it in the active area and restarting into it.
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "tusb.h"
#include "tb_sys.h"
#include "tb_menu.h"
#include "tb_boot.h"
#include "tb_early.h"
#include "tb_usb.h"
#include "tb_flash_rp2040.h"
#include "tb_boot2.h"       /* generated: tb_boot2[256], Toolbelt's set-up code for this layout */

#define LED_GREEN   20      /* active low */
#define LED_RED     21

static struct tb_sys sys;
static struct tb_menu menu;
static char header[96];
static int failed;          /* the board cannot be used (wrong flash, no drive) */

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static void out(void *ctx, const char *s) { (void)ctx; tb_usb_print(s); }

static void say(const char *s) { tb_usb_print(s); }

/* ---- LEDs --------------------------------------------------------------- */

static void led(int pin, int on) { gpio_put(pin, !on); }

static void leds_init(void) {
	gpio_init(LED_GREEN);
	gpio_init(LED_RED);
	gpio_set_dir(LED_GREEN, GPIO_OUT);
	gpio_set_dir(LED_RED, GPIO_OUT);
	led(LED_GREEN, 1);
	led(LED_RED, 0);
}

/* green: on in the menu; blinks N times when the button shows app N */
static int blink_left;
static uint32_t blink_t;

static void leds_update(void) {
	uint32_t t = now_ms();
	if (menu.blink) {
		blink_left = 2 * menu.blink;
		menu.blink = 0;
		blink_t = t;
		led(LED_GREEN, 0);
	}
	if (blink_left) {
		if (t - blink_t >= 200) {
			blink_t = t;
			blink_left--;
			led(LED_GREEN, blink_left % 2 == 1);
		}
		if (!blink_left) led(LED_GREEN, 1);
	}
	led(LED_RED, failed);
}

/* ---- the BOOT button (the flash chip's select line, read from RAM) ------ */

static bool __no_inline_not_in_flash_func(boot_button)(void) {
	const uint32_t CS = 1;
	uint32_t flags = save_and_disable_interrupts();
	hw_write_masked(&ioqspi_hw->io[CS].ctrl, GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
	                IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	for (volatile int i = 0; i < 1000; i++) ;
	bool pressed = !(sio_hw->gpio_hi_in & (1u << CS));
	hw_write_masked(&ioqspi_hw->io[CS].ctrl, GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
	                IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	restore_interrupts(flags);
	return pressed;
}

/* polled every 20 ms: 3 pressed, 1 short press (on release), 2 held 2 s, else 0 */
static int button_event(void) {
	static uint32_t down_since;
	static int down, fired;
	int p = boot_button();
	uint32_t t = now_ms();
	if (p && !down) { down = 1; down_since = t; fired = 0; return 3; }
	if (p && down && !fired && t - down_since >= 2000) { fired = 1; return 2; }
	if (!p && down) {
		down = 0;
		if (!fired && t - down_since >= 40) return 1;
	}
	return 0;
}

/* ---- the drive ----------------------------------------------------------- */

/* hand the drive to the computer, or take it back (unmounted first) */
static void drive_share(int share) {
	if (share == tb_usb_medium_present()) return;
	if (!share) {
		tb_usb_medium(0);
		/* let the computer see it go before anything else happens */
		uint32_t t = now_ms();
		while (now_ms() - t < 300) tud_task();
		tb_disk_flush(&sys.disk);
		sys.shared = 0;
	} else {
		tb_disk_flush(&sys.disk);
		sys.shared = 1;
		tb_usb_medium(1);
	}
}

static int drive_wanted(void) {
	if (failed) return 0;
	switch (sys.cfg.drive) {
	case TB_DRIVE_ALWAYS: return 1;
	case TB_DRIVE_OFF: return 0;
	default: return menu.held;
	}
}

/* ---- actions --------------------------------------------------------------- */

static void print_error(void) {
	char s[128];
	snprintf(s, sizeof s, "\r\nerror: %s\r\n> ", sys.err);
	say(s);
}

static void start_app(int i, int set_default) {
	char s[128];
	if (set_default && tb_sys_set_default(&sys, i) == 0)
		tb_menu_apps(&menu, sys.apps, sys.napps, sys.deflt);
	snprintf(s, sizeof s, "starting %s (%s) ...\r\n", sys.apps[i].name, sys.apps[i].file);
	say(s);
	drive_share(0);
	led(LED_RED, 1);
	if (tb_sys_prepare(&sys, i)) {
		led(LED_RED, 0);
		tb_menu_hold(&menu);
		print_error();
		return;
	}
	say("restarting into it\r\n");
	tud_task();
	sleep_ms(20);
	tud_disconnect();
	sleep_ms(20);
	watchdog_hw->scratch[0] = TB_REQ_START;
	watchdog_hw->scratch[1] = ~TB_REQ_START;
	watchdog_reboot(0, 0, 0);
	for (;;) tight_loop_contents();
}

static void bootloader(void) {
	say("the RP2040 bootloader: its own USB drive (RPI-RP2) comes up\r\n");
	drive_share(0);
	tud_task();
	sleep_ms(20);
	tud_disconnect();
	sleep_ms(20);
	reset_usb_boot(0, 0);
}

static void rescan(void) {
	sys.err[0] = 0;
	tb_sys_scan(&sys);
	tb_sys_header(&sys, header, sizeof header);
	tb_menu_apps(&menu, sys.apps, sys.napps, sys.deflt);
	tb_menu_draw(&menu);
}

static void info(void) {
	static char text[2048];
	tb_sys_info(&sys, text, sizeof text);
	say("\r\n");
	say(text);
	say("> ");
}

static void act(enum tb_action a) {
	switch (a) {
	case TB_ACT_START: start_app(menu.index, menu.set_default); break;
	case TB_ACT_DEFAULT:
		if (tb_sys_set_default(&sys, menu.index) == 0) say("default set\r\n> ");
		else print_error();
		break;
	case TB_ACT_BOOTLOADER: bootloader(); break;
	case TB_ACT_RESCAN: rescan(); break;
	case TB_ACT_INFO: info(); break;
	default: break;
	}
}

/* ---- start-up and the loop --------------------------------------------------- */

int main(void) {
	leds_init();
	uint32_t t0 = now_ms();
	tb_double_reset_arm();      /* a second RESET within 0.4 s: the menu, held open */

	uint32_t jedec = tb_flash_jedec();
	const struct tb_layout *found = tb_layout_for_cap(jedec & 0xFF);
	if (found != &TB_LAYOUT) {
		failed = 1;
		snprintf(sys.err, sizeof sys.err, "this is Toolbelt for %s of flash, the chip has %lu KB (JEDEC %06lX): use toolbelt.uf2",
		         TB_LAYOUT.name, (unsigned long)((1u << (jedec & 0x1F)) / 1024), (unsigned long)jedec);
	} else {
		sys.jedec = jedec;
		if (tb_sys_init(&sys, &TB_LAYOUT, &tb_flash_rp2040, tb_boot2)) {
			failed = 1;
		} else {
			tb_sys_scan(&sys);
			tb_sys_write_info(&sys);
		}
	}
	tb_usb_set_disk(failed ? 0 : &sys.disk);

	int held = failed || tb_early_boot == TB_BOOT_MENU_HELD;
	uint32_t timeout = sys.cfg.timeout_s * 1000;
	if (!failed) tb_sys_header(&sys, header, sizeof header);
	else snprintf(header, sizeof header, "Werkzeug Toolbelt %s", TB_VERSION);
	tb_menu_init(&menu, sys.apps, failed ? 0 : sys.napps, sys.deflt, timeout, held, header, out, 0);

	tusb_init();
	if (drive_wanted()) drive_share(1);

	int connected = 0, armed = 1;
	uint32_t last = now_ms(), last_button = last, seen_writes = tb_usb_writes();
	for (;;) {
		tud_task();
		uint32_t t = now_ms();

		if (armed && t - t0 > 400) { tb_double_reset_clear(); armed = 0; }

		/* a terminal opened the port: the whole menu, the whole countdown */
		int c = tud_cdc_connected();
		if (c && !connected) {
			tb_menu_terminal(&menu);
			if (failed) print_error();
		}
		connected = c;
		while (tud_cdc_available()) {
			char ch = (char)tud_cdc_read_char();
			act(tb_menu_key(&menu, ch));
		}

		if (sys.cfg.button && !failed && t - last_button >= 20) {
			last_button = t;
			int b = button_event();
			if (b == 3) tb_menu_button_down(&menu);
			else if (b) act(tb_menu_button(&menu, b == 2));
		}

		/* the computer wrote to the drive: no app starts under it */
		if (tb_usb_writes() != seen_writes) {
			seen_writes = tb_usb_writes();
			tb_menu_drive_write(&menu);
		}
		if (sys.disk.dirty && t - tb_usb_last_write_ms() > 200) tb_disk_flush(&sys.disk);

		uint32_t dt = t - last;
		last = t;
		if (!failed) act(tb_menu_tick(&menu, dt));

		if (drive_wanted() != tb_usb_medium_present() && !tb_usb_ejected()) drive_share(drive_wanted());
		leds_update();
	}
}
