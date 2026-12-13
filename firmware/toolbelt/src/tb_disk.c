/*
 * Werkzeug Toolbelt: the drive as 512-byte sectors (tb_disk.h).
 */

#include <string.h>
#include "tb_disk.h"
#include "tb_layout.h"

#define PER 8u      /* 512-byte sectors per erase sector */

void tb_disk_init(struct tb_disk *d, const struct tb_flash *fl, uint32_t off, uint32_t size) {
	memset(d, 0, sizeof *d);
	d->fl = fl;
	d->off = off;
	d->size = size;
	d->cached = -1;
}

uint32_t tb_disk_sectors(const struct tb_disk *d) { return d->size / TB_DISK_SS; }

static int write_cache(struct tb_disk *d) {
	uint32_t base = d->off + (uint32_t)d->cached * TB_SECTOR;
	uint8_t pg[TB_PAGE];
	/* unchanged? (a rewrite of the same data costs no erase) */
	int same = 1;
	for (uint32_t p = 0; p < TB_SECTOR && same; p += TB_PAGE) {
		if (d->fl->read(d->fl->ctx, base + p, pg, TB_PAGE)) return -1;
		same = !memcmp(pg, d->cache + p, TB_PAGE);
	}
	if (same) return 0;
	if (d->fl->erase(d->fl->ctx, base)) return -1;
	d->erases++;
	for (uint32_t p = 0; p < TB_SECTOR; p += TB_PAGE) {
		int blank = 1;
		for (uint32_t i = 0; i < TB_PAGE && blank; i++) blank = d->cache[p + i] == 0xFF;
		if (!blank && d->fl->program(d->fl->ctx, base + p, d->cache + p, TB_PAGE)) return -1;
	}
	return 0;
}

int tb_disk_flush(struct tb_disk *d) {
	if (d->cached < 0 || !d->dirty) return 0;
	if (write_cache(d)) return -1;
	d->dirty = 0;
	return 0;
}

void tb_disk_drop(struct tb_disk *d) {
	d->cached = -1;
	d->dirty = 0;
}

static int load(struct tb_disk *d, int32_t es) {
	if (d->cached == es) return 0;
	if (tb_disk_flush(d)) return -1;
	d->cached = -1;
	if (d->fl->read(d->fl->ctx, d->off + (uint32_t)es * TB_SECTOR, d->cache, TB_SECTOR)) return -1;
	d->cached = es;
	return 0;
}

int tb_disk_read(struct tb_disk *d, uint32_t lba, void *out, uint32_t count) {
	uint8_t *buf = out;
	if (lba + count > tb_disk_sectors(d) || lba + count < lba) return -1;
	for (uint32_t i = 0; i < count; i++, lba++, buf += TB_DISK_SS) {
		int32_t es = (int32_t)(lba / PER);
		uint32_t in = (lba % PER) * TB_DISK_SS;
		if (es == d->cached) memcpy(buf, d->cache + in, TB_DISK_SS);
		else if (d->fl->read(d->fl->ctx, d->off + lba * TB_DISK_SS, buf, TB_DISK_SS)) return -1;
	}
	return 0;
}

int tb_disk_write(struct tb_disk *d, uint32_t lba, const void *in, uint32_t count) {
	const uint8_t *buf = in;
	if (lba + count > tb_disk_sectors(d) || lba + count < lba) return -1;
	for (uint32_t i = 0; i < count; i++, lba++, buf += TB_DISK_SS) {
		if (load(d, (int32_t)(lba / PER))) return -1;
		memcpy(d->cache + (lba % PER) * TB_DISK_SS, buf, TB_DISK_SS);
		d->dirty = 1;
		d->writes++;
	}
	return 0;
}
