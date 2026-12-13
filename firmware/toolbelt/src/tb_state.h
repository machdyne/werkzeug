/*
 * Werkzeug Toolbelt: its state, in the last 4 KB of the flash (README.md,
 * section 3): which app is in the active area (so it is copied only when
 * another one is chosen, and checked before it starts), the default chosen
 * with the button or the menu, and what the early entry needs before
 * anything else runs (tb_early.c).
 *
 * One 256-byte record with a CRC; a damaged or missing record means
 * "nothing known": the active area is copied again before an app starts.
 */

#ifndef TB_STATE_H
#define TB_STATE_H

#include <stdint.h>
#include "tb_flash.h"

#define TB_STATE_MAGIC      0x31534254u     /* "TBS1" */
#define TB_STATE_ACTIVE     (1u << 0)       /* the active area holds `app` */
#define TB_STATE_TIMEOUT0   (1u << 1)       /* CONFIG.TXT: timeout = 0 */

struct tb_state {
	uint32_t magic;
	uint32_t seq;
	uint32_t flags;
	char app[64];               /* the file in the active area (in apps/) */
	uint32_t app_size;          /* its file's size, */
	uint32_t app_crc;           /* its file's CRC-32 (changed file: copy again) */
	uint32_t end, crc, crc0;    /* the active area as written (tb_copied) */
	uint32_t data_off, data_size;   /* its data area, if any */
	char deflt[64];             /* the default set with the button or the menu, */
	uint32_t config_crc;        /* while CONFIG.TXT has this CRC */
	uint8_t pad[256 - 4 * 11 - 128 - 4];
	uint32_t crc_self;
};

/* 1 if read and valid, 0 if not (then *s is zeroed) */
int tb_state_read(const struct tb_flash *fl, uint32_t off, struct tb_state *s);
/* write it (seq incremented, CRC set); 0, or -1 */
int tb_state_write(const struct tb_flash *fl, uint32_t off, struct tb_state *s);
/* for a record already in memory (tb_early.c reads it through XIP) */
int tb_state_valid(const struct tb_state *s);

#endif
