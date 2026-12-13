/*
 * Werkzeug Toolbelt: the end of the flash set-up code (boot2).
 *
 * The Pico SDK's boot2_w25q080.S, which every Werkzeug image uses, is built
 * unchanged with this file in place of its boot2_helpers/exit_from_boot2.S
 * (CMakeLists.txt puts this directory first on the include path). The only
 * difference: from the boot ROM it jumps to Toolbelt's entry table at
 * TB_ENTRY (the top of the flash) instead of the image at the start of the
 * flash. Called as a function (by an app's flash routines, to turn XIP
 * back on), it returns, exactly as the SDK's does.
 *
 * Based on the Pico SDK's version: Copyright (c) 2021 Raspberry Pi
 * (Trading) Ltd., SPDX-License-Identifier: BSD-3-Clause.
 */

#ifndef _BOOT2_HELPER_EXIT_FROM_BOOT2
#define _BOOT2_HELPER_EXIT_FROM_BOOT2

#include "hardware/regs/m0plus.h"

#ifndef TB_ENTRY
#error "TB_ENTRY: the address of Toolbelt's entry table"
#endif

// If entered from the bootrom, lr (which we earlier pushed) will be 0,
// and we vector through Toolbelt's entry table. Any regular function call
// will have a nonzero value for lr.
check_return:
    pop {r0}
    cmp r0, #0
    beq vector_into_flash
    bx r0
vector_into_flash:
    ldr r0, =(TB_ENTRY)
    ldr r1, =(PPB_BASE + M0PLUS_VTOR_OFFSET)
    str r0, [r1]
    ldmia r0, {r0, r1}
    msr msp, r0
    bx r1

#endif
