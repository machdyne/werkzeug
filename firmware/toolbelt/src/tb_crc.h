/*
 * Werkzeug Toolbelt: CRCs. Table-free, so they also work in the early
 * entry (tb_early.c), before the C runtime has set up RAM.
 */

#ifndef TB_CRC_H
#define TB_CRC_H

#include <stdint.h>

/* CRC-32 as zlib's crc32(): start with crc = 0 */
uint32_t tb_crc32(uint32_t crc, const void *buf, uint32_t len);

/* the RP2040 boot ROM's check of the 256-byte flash set-up code (boot2):
 * the CRC of its first 252 bytes, which must equal the last 4 bytes */
uint32_t tb_boot2_crc(const uint8_t *boot2);
int tb_boot2_valid(const uint8_t *boot2);

#endif
