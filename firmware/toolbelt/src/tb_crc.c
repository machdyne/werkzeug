/*
 * Werkzeug Toolbelt: CRCs (tb_crc.h).
 */

#include "tb_crc.h"

uint32_t tb_crc32(uint32_t crc, const void *buf, uint32_t len) {
	const uint8_t *p = buf;
	crc = ~crc;
	while (len--) {
		crc ^= *p++;
		for (int k = 0; k < 8; k++)
			crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	return ~crc;
}

/* The boot ROM's CRC: polynomial 0x04C11DB7, most significant bit first,
 * seed 0xFFFFFFFF, no final inversion (the Pico SDK's pad_checksum). */
uint32_t tb_boot2_crc(const uint8_t *boot2) {
	uint32_t crc = 0xFFFFFFFFu;
	for (int i = 0; i < 252; i++) {
		crc ^= (uint32_t)boot2[i] << 24;
		for (int k = 0; k < 8; k++)
			crc = (crc << 1) ^ (0x04C11DB7u & (0u - (crc >> 31)));
	}
	return crc;
}

int tb_boot2_valid(const uint8_t *boot2) {
	uint32_t want = boot2[252] | (uint32_t)boot2[253] << 8 |
	                (uint32_t)boot2[254] << 16 | (uint32_t)boot2[255] << 24;
	return tb_boot2_crc(boot2) == want;
}
