/*
 * Werkzeug Toolbelt: copy an app's image into the active area (README.md,
 * section 2), with Toolbelt's flash set-up code in place of its own.
 *
 * Sectors are assembled in RAM and written once; a sector the file comes
 * back to later is read back and merged, so the blocks may come in any
 * order. Sector 0, which holds the set-up code the chip boots from, is
 * written last and in one go, so the time in which the board cannot boot
 * is one erase and one write. Sectors of the image that no block covers
 * are erased; the app's data areas are not touched. Every sector is read
 * back and compared.
 */

#ifndef TB_COPY_H
#define TB_COPY_H

#include <stdint.h>
#include "tb_flash.h"
#include "tb_image.h"

struct tb_copied {
	uint32_t end;       /* bytes from the start of flash: the image, whole sectors */
	uint32_t crc;       /* CRC-32 of 0 .. end as written */
	uint32_t crc0;      /* CRC-32 of sector 0 as written */
};

/* 0, or -1 (read, write or verify failed; the active area is then not
 * an app, and sector 0 may be erased); sec: 2 x 4 KB of RAM */
int tb_copy(const struct tb_image *im, const struct tb_flash *fl, const uint8_t boot2[256],
            uint8_t *sec, struct tb_copied *out);

/* CRC-32 of len bytes of flash at off; -1 on a read error (as 0xFFFFFFFF) */
uint32_t tb_flash_crc(const struct tb_flash *fl, uint32_t off, uint32_t len, uint8_t *buf4k);

#endif
