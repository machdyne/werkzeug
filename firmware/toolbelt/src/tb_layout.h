/*
 * Werkzeug Toolbelt: where everything is in the flash (README.md, section 3).
 *
 *                     4 MB (V3C)            1 MB (early Werkzeugs)
 *   active area       0x000000, 1 MB        0x000000, 256 KB
 *   the drive (FAT12) 0x100000, 2.87 MB     0x040000, 640 KB
 *   Toolbelt          0x3E0000, 124 KB      0x0E0000, 124 KB
 *   Toolbelt's state  0x3FF000, 4 KB        0x0FF000, 4 KB
 *
 * Offsets are from the start of the flash (the XIP address minus
 * TB_XIP_BASE). Portable: no Pico SDK, so the host tests use it too.
 */

#ifndef TB_LAYOUT_H
#define TB_LAYOUT_H

#include <stdint.h>

#define TB_XIP_BASE     0x10000000u
#define TB_SECTOR       4096u       /* the flash's erase sector */
#define TB_PAGE         256u        /* the flash's program page */

struct tb_layout {
	const char *name;       /* "4 MB" */
	uint32_t flash;         /* bytes */
	uint32_t active;        /* the active area: 0 .. active */
	uint32_t drive_off, drive_size;
	uint32_t tb_off, tb_size;
	uint32_t state_off;     /* one sector */
	uint8_t jedec_cap;      /* the JEDEC ID's capacity byte: 2^cap bytes */
};

static const struct tb_layout tb_layout_4m = {
	"4 MB", 4u << 20, 1u << 20, 0x100000, 0x2E0000, 0x3E0000, 0x1F000, 0x3FF000, 0x16
};
static const struct tb_layout tb_layout_1m = {
	"1 MB", 1u << 20, 256u << 10, 0x040000, 0x0A0000, 0x0E0000, 0x1F000, 0x0FF000, 0x14
};

/* the layout for a flash chip, by its JEDEC capacity byte; 0 if none */
static inline const struct tb_layout *tb_layout_for_cap(uint8_t cap) {
	if (cap == tb_layout_4m.jedec_cap) return &tb_layout_4m;
	if (cap == tb_layout_1m.jedec_cap) return &tb_layout_1m;
	return 0;
}

#endif
