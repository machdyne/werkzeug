/*
 * Werkzeug Toolbelt: at a reset, straight into the app, or the menu?
 * (README.md, sections 2 and 5). Decided by the early entry (tb_early.c)
 * before the C runtime starts, so an app that starts straight away finds
 * the chip as the boot ROM left it.
 *
 * Messages across a reset go in the watchdog's scratch registers 0-1
 * (kept through a watchdog reset, cleared at power-on; the Pico SDK uses
 * 4-7):
 *
 *   scratch[0] = TB_REQ_START, scratch[1] = ~TB_REQ_START
 *       start the app in the active area (the menu sets this, then resets)
 *   scratch[0] = TB_REQ_MENU, scratch[1] = ~TB_REQ_MENU
 *       the menu, held open (for apps: "back to Toolbelt")
 */

#ifndef TB_BOOT_H
#define TB_BOOT_H

#include <stdint.h>
#include "tb_state.h"

#define TB_REQ_START    0x54425354u     /* "TSBT" */
#define TB_REQ_MENU     0x544D4E55u     /* "UNMT" */

enum tb_boot { TB_BOOT_MENU, TB_BOOT_MENU_HELD, TB_BOOT_APP };

struct tb_boot_in {
	uint32_t scratch0, scratch1;
	int double_reset;           /* RESET pressed twice quickly */
	const struct tb_state *st;  /* as read; may be invalid */
	uint32_t crc0;              /* CRC-32 of the active area's sector 0 now */
};

enum tb_boot tb_boot_decide(const struct tb_boot_in *in);

#endif
