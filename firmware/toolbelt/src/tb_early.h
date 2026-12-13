/*
 * Werkzeug Toolbelt: what the early entry (tb_early.c) leaves for main().
 */

#ifndef TB_EARLY_H
#define TB_EARLY_H

#include <stdint.h>
#include "tb_layout.h"

#if defined(TB_LAYOUT_4M)
#define TB_LAYOUT tb_layout_4m
#elif defined(TB_LAYOUT_1M)
#define TB_LAYOUT tb_layout_1m
#else
#error "build with TB_LAYOUT_4M or TB_LAYOUT_1M"
#endif

/* why the menu runs: TB_BOOT_MENU or TB_BOOT_MENU_HELD (enum tb_boot) */
extern uint32_t tb_early_boot;

/* the double-RESET window: armed, a second reset finds the mark */
void tb_double_reset_arm(void);
void tb_double_reset_clear(void);

#endif
