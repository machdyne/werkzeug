/*
 * Werkzeug Toolbelt: the drive as 512-byte sectors on the flash (README.md,
 * section 4). The computer (over USB) and FatFs (Toolbelt's own reads and
 * writes) both go through this one instance.
 *
 * Flash erases 4 KB at a time, so writes are collected in a one-sector
 * cache and written when a write moves to another erase sector, when
 * tb_disk_flush() is called (after a short idle time, before an app
 * starts), and only if the sector changed.
 */

#ifndef TB_DISK_H
#define TB_DISK_H

#include <stdint.h>
#include "tb_flash.h"

#define TB_DISK_SS 512u

struct tb_disk {
	const struct tb_flash *fl;
	uint32_t off, size;         /* the drive's flash area */
	uint8_t cache[4096];
	int32_t cached;             /* erase sector in the cache (index in the drive), -1 none */
	int dirty;
	uint32_t erases;            /* counters, for INFO.TXT and the tests */
	uint32_t writes;            /* sectors written by callers */
};

void tb_disk_init(struct tb_disk *d, const struct tb_flash *fl, uint32_t off, uint32_t size);
uint32_t tb_disk_sectors(const struct tb_disk *d);
/* 0, or -1 (out of range or the flash failed) */
int tb_disk_read(struct tb_disk *d, uint32_t lba, void *buf, uint32_t count);
int tb_disk_write(struct tb_disk *d, uint32_t lba, const void *buf, uint32_t count);
int tb_disk_flush(struct tb_disk *d);
/* forget the cache without writing it (after the flash under it changed) */
void tb_disk_drop(struct tb_disk *d);

#endif
