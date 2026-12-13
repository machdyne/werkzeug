/*
 * Werkzeug Toolbelt: USB, a serial port for the menu and a USB drive.
 */

#ifndef TB_USB_H
#define TB_USB_H

#include <stdint.h>
#include "tb_disk.h"

/* the drive's sectors come from here; 0: no medium */
void tb_usb_set_disk(struct tb_disk *d);
/* the medium in or out (out: the computer unmounts; back in: it mounts again) */
void tb_usb_medium(int present);
int tb_usb_medium_present(void);
/* writes by the computer: a count, and when the last came (ms since boot) */
uint32_t tb_usb_writes(void);
uint32_t tb_usb_last_write_ms(void);
/* the computer ejected the drive */
int tb_usb_ejected(void);

/* the serial port: text out (dropped if no terminal is open) */
void tb_usb_print(const char *s);

#endif
