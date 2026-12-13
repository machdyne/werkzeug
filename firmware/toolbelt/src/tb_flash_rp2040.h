/*
 * Werkzeug Toolbelt: the flash through the Pico SDK.
 */

#ifndef TB_FLASH_RP2040_H
#define TB_FLASH_RP2040_H

#include <stdint.h>
#include "tb_flash.h"

extern const struct tb_flash tb_flash_rp2040;

/* the flash chip's JEDEC ID: manufacturer, type, capacity (2^capacity bytes) */
uint32_t tb_flash_jedec(void);

#endif
