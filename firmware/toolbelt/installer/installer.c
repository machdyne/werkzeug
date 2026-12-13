/*
 * Werkzeug Toolbelt: the installer (toolbelt.uf2; README.md, section 9).
 *
 * An ordinary app at the start of the flash, carrying both Toolbelt builds.
 * Dropped onto the RP2040's own drive, it starts, reads the flash chip's
 * size, and writes:
 *
 *   1. the matching Toolbelt at the top of the flash (verified);
 *   2. Toolbelt's state: "no app in the active area" (the default chosen
 *      earlier is kept), so the menu copies the app again from the drive;
 *   3. last, from RAM: Toolbelt's flash set-up code over the first 256
 *      bytes of the flash, which is where this installer itself runs from.
 *
 * Then it restarts into Toolbelt. The drive and its files are not touched;
 * Toolbelt makes the drive if there is none.
 *
 * LEDs: red while writing; green and red blinking: done, restarting; red
 * blinking fast: this flash chip is not a size Toolbelt knows, nothing was
 * written.
 */

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/structs/watchdog.h"
#include "hardware/regs/watchdog.h"
#include "tb_layout.h"
#include "tb_state.h"
#include "tb_crc.h"
#include "payload.h"

#define LED_GREEN   20      /* active low */
#define LED_RED     21

static uint8_t buf[FLASH_SECTOR_SIZE];
static uint8_t boot2_ram[256];

static void led(int pin, int on) { gpio_put(pin, !on); }

static uint32_t jedec(void) {
	uint8_t tx[4] = { 0x9F, 0, 0, 0 }, rx[4] = { 0 };
	uint32_t s = save_and_disable_interrupts();
	flash_do_cmd(tx, rx, 4);
	restore_interrupts(s);
	return (uint32_t)rx[1] << 16 | (uint32_t)rx[2] << 8 | rx[3];
}

static void erase(uint32_t off) {
	uint32_t s = save_and_disable_interrupts();
	flash_range_erase(off, FLASH_SECTOR_SIZE);
	restore_interrupts(s);
}

static void program(uint32_t off, const uint8_t *ram, uint32_t len) {
	uint32_t s = save_and_disable_interrupts();
	flash_range_program(off, ram, len);
	restore_interrupts(s);
}

/* write len bytes (from this program's flash) to off, sector by sector */
static int write_image(uint32_t off, const uint8_t *src, uint32_t len) {
	for (uint32_t p = 0; p < len; p += FLASH_SECTOR_SIZE) {
		memcpy(buf, src + p, FLASH_SECTOR_SIZE);    /* the source is flash: through RAM */
		erase(off + p);
		program(off + p, buf, FLASH_SECTOR_SIZE);
		if (memcmp((const void *)(XIP_BASE + off + p), buf, FLASH_SECTOR_SIZE)) return -1;
	}
	return 0;
}

static void __attribute__((noreturn)) fail_blink(void) {
	for (;;) {
		led(LED_RED, 1); sleep_ms(100);
		led(LED_RED, 0); sleep_ms(100);
	}
}

/* the last step: this program's own first sector becomes Toolbelt's
 * set-up code. Runs from RAM, since the flash under it is erased. */
static void __no_inline_not_in_flash_func(finish)(void) {
	save_and_disable_interrupts();
	flash_range_erase(0, FLASH_SECTOR_SIZE);
	flash_range_program(0, boot2_ram, 256);
	watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;    /* restart: into Toolbelt */
	for (;;) ;
}

int main(void) {
	gpio_init(LED_GREEN); gpio_set_dir(LED_GREEN, GPIO_OUT); led(LED_GREEN, 0);
	gpio_init(LED_RED); gpio_set_dir(LED_RED, GPIO_OUT); led(LED_RED, 1);

	const struct tb_layout *lay = tb_layout_for_cap(jedec() & 0xFF);
	if (!lay) fail_blink();
	const uint8_t *image = lay == &tb_layout_4m ? tb_image_4m : tb_image_1m;
	uint32_t len = lay == &tb_layout_4m ? sizeof tb_image_4m : sizeof tb_image_1m;
	const uint8_t *boot2 = lay == &tb_layout_4m ? tb_boot2_4m : tb_boot2_1m;
	if (len > lay->tb_size) fail_blink();

	if (write_image(lay->tb_off, image, len)) fail_blink();

	/* the state: nothing in the active area; the default is kept */
	struct tb_state st;
	const struct tb_state *old = (const struct tb_state *)(XIP_BASE + lay->state_off);
	memset(&st, 0, sizeof st);
	if (tb_state_valid(old)) {
		memcpy(st.deflt, old->deflt, sizeof st.deflt);
		st.config_crc = old->config_crc;
		st.seq = old->seq;
		st.flags = old->flags & TB_STATE_TIMEOUT0;
	}
	st.magic = TB_STATE_MAGIC;
	st.seq++;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	memcpy(buf, &st, sizeof st);
	memset(buf + sizeof st, 0xFF, FLASH_PAGE_SIZE - sizeof st);
	erase(lay->state_off);
	program(lay->state_off, buf, FLASH_PAGE_SIZE);
	if (memcmp((const void *)(XIP_BASE + lay->state_off), &st, sizeof st)) fail_blink();

	for (int i = 0; i < 3; i++) {
		led(LED_GREEN, 1); led(LED_RED, 0); sleep_ms(150);
		led(LED_GREEN, 0); led(LED_RED, 1); sleep_ms(150);
	}
	memcpy(boot2_ram, boot2, 256);
	finish();
}
