/*
 * Werkzeug Toolbelt: the early entry (README.md, section 2).
 *
 * Toolbelt's flash set-up code (boot2/) jumps here, through the entry table
 * below, before the C runtime has run: no initialised data, no zeroed
 * BSS, the clocks as the boot ROM left them. That is the point: if the app
 * in the active area is to start straight away, it must find the chip
 * exactly as its own set-up code would have left it. So this file uses
 * nothing but registers, the stack, and code and constants in flash.
 *
 * Then either into the app (through its vector table at 0x10000100, as the
 * Pico SDK's set-up code does), or into Toolbelt's own C runtime (through
 * Toolbelt's vector table) and the menu.
 */

#include <stdint.h>
#include "hardware/regs/addressmap.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/scb.h"
#include "tb_layout.h"
#include "tb_boot.h"
#include "tb_crc.h"
#include "tb_early.h"

extern uint32_t __StackTop;
extern uint32_t __vectors[];

void tb_early(void) __attribute__((noreturn, used));

/* what the boot ROM's jump through the set-up code finds: stack, entry */
__attribute__((section(".tb_entry"), used))
const uint32_t tb_entry_table[2] = { (uint32_t)&__StackTop, (uint32_t)tb_early };

/* kept through a reset (not zeroed by the C runtime): */
__attribute__((section(".uninitialized_data"))) uint32_t tb_early_boot;    /* enum tb_boot */
__attribute__((section(".uninitialized_data"))) static volatile uint32_t dr_mark[2];

#define DR_MAGIC 0x44524553u

void tb_double_reset_arm(void) { dr_mark[0] = DR_MAGIC; dr_mark[1] = ~DR_MAGIC; }
void tb_double_reset_clear(void) { dr_mark[0] = dr_mark[1] = 0; }

static void __attribute__((noreturn)) enter(uint32_t table) {
	const uint32_t *t = (const uint32_t *)table;
	scb_hw->vtor = table;
	__asm volatile ("msr msp, %0\n\tbx %1" : : "r" (t[0]), "r" (t[1]) : "memory");
	__builtin_unreachable();
}

void tb_early(void) {
	const struct tb_state *st = (const struct tb_state *)(XIP_BASE + TB_LAYOUT.state_off);
	struct tb_boot_in in;
	in.scratch0 = watchdog_hw->scratch[0];
	in.scratch1 = watchdog_hw->scratch[1];
	in.double_reset = dr_mark[0] == DR_MAGIC && dr_mark[1] == ~DR_MAGIC;
	in.st = st;
	in.crc0 = tb_crc32(0, (const void *)XIP_BASE, TB_SECTOR);
	watchdog_hw->scratch[0] = watchdog_hw->scratch[1] = 0;
	tb_double_reset_clear();

	enum tb_boot b = tb_boot_decide(&in);
	if (b == TB_BOOT_APP) {
		/* a moment for the second press of a double RESET (about 0.3 s
		 * at the boot ROM's clock, which varies from chip to chip) */
		tb_double_reset_arm();
		for (volatile uint32_t i = 0; i < 400000; i++) ;
		tb_double_reset_clear();
		enter(XIP_BASE + 0x100);
	}
	tb_early_boot = (uint32_t)b;
	enter((uint32_t)__vectors);
}
