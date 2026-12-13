/*
 * Werkzeug Toolbelt: the flash through the Pico SDK (tb_flash.h).
 *
 * Erasing and writing stop XIP, so interrupts are off meanwhile (their
 * handlers run from flash), and nothing written may come from flash: every
 * caller passes RAM buffers. Toolbelt's own code is never erased or
 * written here: only the active area, the drive and the state sector.
 */

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "tb_flash.h"
#include "tb_early.h"
#include "tb_flash_rp2040.h"

static int allowed(uint32_t off, uint32_t len) {
	const struct tb_layout *l = &TB_LAYOUT;
	if (off + len < off) return 0;
	if (off + len <= l->drive_off + l->drive_size) return 1;   /* active area and drive */
	return off >= l->state_off && off + len <= l->state_off + TB_SECTOR;
}

static int rd(void *ctx, uint32_t off, void *buf, uint32_t len) {
	(void)ctx;
	if (off + len > TB_LAYOUT.flash) return -1;
	memcpy(buf, (const void *)(XIP_BASE + off), len);
	return 0;
}

static int er(void *ctx, uint32_t off) {
	(void)ctx;
	if (off % FLASH_SECTOR_SIZE || !allowed(off, FLASH_SECTOR_SIZE)) return -1;
	uint32_t s = save_and_disable_interrupts();
	flash_range_erase(off, FLASH_SECTOR_SIZE);
	restore_interrupts(s);
	return 0;
}

static int pr(void *ctx, uint32_t off, const void *buf, uint32_t len) {
	(void)ctx;
	if (off % FLASH_PAGE_SIZE || len % FLASH_PAGE_SIZE || !allowed(off, len)) return -1;
	if ((uintptr_t)buf >= XIP_BASE && (uintptr_t)buf < SRAM_BASE) return -1;    /* from flash: not possible */
	uint32_t s = save_and_disable_interrupts();
	flash_range_program(off, buf, len);
	restore_interrupts(s);
	return 0;
}

const struct tb_flash tb_flash_rp2040 = { 0, rd, er, pr };

uint32_t tb_flash_jedec(void) {
	uint8_t tx[4] = { 0x9F, 0, 0, 0 }, rx[4] = { 0 };
	uint32_t s = save_and_disable_interrupts();
	flash_do_cmd(tx, rx, 4);
	restore_interrupts(s);
	return (uint32_t)rx[1] << 16 | (uint32_t)rx[2] << 8 | rx[3];
}
