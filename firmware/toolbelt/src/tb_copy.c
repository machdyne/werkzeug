/*
 * Werkzeug Toolbelt: copy an app's image into the active area (tb_copy.h).
 */

#include <string.h>
#include "tb_copy.h"
#include "tb_layout.h"
#include "tb_crc.h"

#define MAX_SECTORS (1u << 20) / TB_SECTOR      /* the largest active area */

struct cp {
	const struct tb_flash *fl;
	const uint8_t *boot2;
	uint8_t *buf, *check;
	uint8_t touched[MAX_SECTORS / 8];
	uint8_t sector0[TB_SECTOR];     /* kept for last */
	int have0;
	int32_t cur;                    /* sector in buf, -1 none */
	int err;
};

static int is_touched(const struct cp *c, uint32_t s) { return c->touched[s / 8] >> (s % 8) & 1; }
static void touch(struct cp *c, uint32_t s) { c->touched[s / 8] |= 1 << (s % 8); }

static int write_sector(const struct tb_flash *fl, uint32_t s, const uint8_t *buf, uint8_t *check) {
	uint32_t off = s * TB_SECTOR;
	if (fl->erase(fl->ctx, off)) return -1;
	for (uint32_t p = 0; p < TB_SECTOR; p += TB_PAGE) {
		const uint8_t *pg = buf + p;
		int blank = 1;
		for (uint32_t i = 0; i < TB_PAGE && blank; i++) blank = pg[i] == 0xFF;
		if (!blank && fl->program(fl->ctx, off + p, pg, TB_PAGE)) return -1;
	}
	if (fl->read(fl->ctx, off, check, TB_SECTOR)) return -1;
	return memcmp(check, buf, TB_SECTOR) ? -1 : 0;
}

static int flush(struct cp *c) {
	if (c->cur < 0) return 0;
	int r = 0;
	if (c->cur == 0) {          /* sector 0: last, with Toolbelt's set-up code */
		memcpy(c->sector0, c->buf, TB_SECTOR);
		c->have0 = 1;
	} else {
		r = write_sector(c->fl, (uint32_t)c->cur, c->buf, c->check);
	}
	c->cur = -1;
	return r;
}

static int load(struct cp *c, uint32_t s) {
	if (flush(c)) return -1;
	if (!is_touched(c, s)) memset(c->buf, 0xFF, TB_SECTOR);
	else if (s == 0) memcpy(c->buf, c->sector0, TB_SECTOR);
	else if (c->fl->read(c->fl->ctx, s * TB_SECTOR, c->buf, TB_SECTOR)) return -1;
	touch(c, s);
	c->cur = (int32_t)s;
	return 0;
}

static int piece(void *ctx, uint32_t off, const uint8_t *data, uint32_t len) {
	struct cp *c = ctx;
	while (len) {
		uint32_t s = off / TB_SECTOR, in = off % TB_SECTOR;
		uint32_t n = TB_SECTOR - in < len ? TB_SECTOR - in : len;
		if ((int32_t)s != c->cur && load(c, s)) return -1;
		memcpy(c->buf + in, data, n);
		off += n; data += n; len -= n;
	}
	return 0;
}

uint32_t tb_flash_crc(const struct tb_flash *fl, uint32_t off, uint32_t len, uint8_t *buf) {
	uint32_t crc = 0;
	while (len) {
		uint32_t n = len < TB_SECTOR ? len : TB_SECTOR;
		if (fl->read(fl->ctx, off, buf, n)) return 0xFFFFFFFFu;
		crc = tb_crc32(crc, buf, n);
		off += n; len -= n;
	}
	return crc;
}

int tb_copy(const struct tb_image *im, const struct tb_flash *fl, const uint8_t boot2[256],
            uint8_t *sec, struct tb_copied *out) {
	static struct cp c;     /* 4 KB + the bitmap: not on the stack */
	memset(&c, 0, sizeof c);
	c.fl = fl;
	c.boot2 = boot2;
	c.buf = sec;
	c.check = sec + TB_SECTOR;
	c.cur = -1;

	uint32_t end = (im->end + TB_SECTOR - 1) & ~(TB_SECTOR - 1);
	if (end > MAX_SECTORS * TB_SECTOR) return -1;
	if (tb_image_each(im, piece, &c) || flush(&c)) return -1;

	/* the image's gaps: erased, so what was there before cannot remain */
	for (uint32_t s = 1; s < end / TB_SECTOR; s++)
		if (!is_touched(&c, s)) {
			memset(c.buf, 0xFF, TB_SECTOR);
			if (write_sector(fl, s, c.buf, c.check)) return -1;
		}

	/* sector 0 last: the app's first sector with Toolbelt's set-up code */
	if (!c.have0) memset(c.sector0, 0xFF, TB_SECTOR);
	memcpy(c.sector0, boot2, 256);
	if (write_sector(fl, 0, c.sector0, c.check)) return -1;

	out->end = end;
	out->crc0 = tb_crc32(0, c.sector0, TB_SECTOR);
	out->crc = tb_flash_crc(fl, 0, end, c.buf);
	return 0;
}
