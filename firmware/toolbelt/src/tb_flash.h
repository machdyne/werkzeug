/*
 * Werkzeug Toolbelt: the flash, as the core sees it. The firmware
 * implements it with the Pico SDK (tb_flash_rp2040.c), the host tests
 * with a simulated NOR flash (test/simflash.h).
 *
 * Offsets are from the start of the flash. erase takes one 4 KB sector;
 * program takes whole 256-byte pages of an erased area. Each returns 0,
 * or -1.
 */

#ifndef TB_FLASH_H
#define TB_FLASH_H

#include <stdint.h>

struct tb_flash {
	void *ctx;
	int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
	int (*erase)(void *ctx, uint32_t off);
	int (*program)(void *ctx, uint32_t off, const void *buf, uint32_t len);
};

#endif
