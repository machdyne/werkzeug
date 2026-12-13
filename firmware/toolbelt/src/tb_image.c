/*
 * Werkzeug Toolbelt: an app's image (tb_image.h).
 */

#include <string.h>
#include "tb_image.h"
#include "tb_layout.h"
#include "tb_crc.h"

#define UF2_MAGIC0      0x0A324655u
#define UF2_MAGIC1      0x9E5D5157u
#define UF2_MAGIC_END   0x0AB16F30u
#define UF2_NOT_FLASH   0x00000001u
#define UF2_FAMILY      0x00002000u

#define BI_MARKER_START 0x7188EBF2u
#define BI_MARKER_END   0xE71AA390u
#define BI_TAG_RP       0x5052u
#define BI_ID_AND_STRING 6
#define BI_BLOCK_DEVICE  7
#define BI_ID_NAME      0x02031C86u
#define BI_ID_VERSION   0x11A9BC3Au
#define BI_ID_BOARD     0xB63CFFBBu

#define MAX_IMAGE       (16u << 20)     /* the RP2040's flash window */

static uint32_t le32(const uint8_t *p) {
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* a UF2 block that holds bytes for the RP2040's flash: its flash offset
 * and payload; 0 if it is such a block, 1 if not, -1 read error */
static int uf2_block(const struct tb_file *f, uint32_t i, uint8_t *hdr,
                     uint32_t *off, uint32_t *len) {
	uint8_t end[4];
	if (f->read(f->ctx, i * 512, hdr, 32) || f->read(f->ctx, i * 512 + 508, end, 4))
		return -1;
	if (le32(hdr) != UF2_MAGIC0 || le32(hdr + 4) != UF2_MAGIC1 || le32(end) != UF2_MAGIC_END)
		return 1;
	uint32_t flags = le32(hdr + 8), addr = le32(hdr + 12), n = le32(hdr + 16);
	if (flags & UF2_NOT_FLASH) return 1;
	if ((flags & UF2_FAMILY) && le32(hdr + 28) != TB_UF2_FAMILY_RP2040) return 1;
	if (n == 0 || n > 476 || addr < TB_XIP_BASE || addr - TB_XIP_BASE + n > MAX_IMAGE)
		return 1;
	*off = addr - TB_XIP_BASE;
	*len = n;
	return 0;
}

static int read_bin(const struct tb_image *im, uint32_t off, uint8_t *buf, uint32_t len) {
	const struct tb_file *f = im->f;
	if (off >= f->size) { memset(buf, 0xFF, len); return 0; }
	uint32_t n = f->size - off < len ? f->size - off : len;
	if (f->read(f->ctx, off, buf, n)) return -1;
	memset(buf + n, 0xFF, len - n);
	return 0;
}

int tb_image_read(const struct tb_image *im, uint32_t off, void *out, uint32_t len) {
	uint8_t *buf = out;
	if (im->kind == TB_KIND_BIN) return read_bin(im, off, buf, len);
	const struct tb_file *f = im->f;
	while (len) {
		uint32_t in = off % 256, n = 256 - in < len ? 256 - in : len;
		int found = 0;
		if (im->sequential) {
			uint32_t i = off / 256;
			uint8_t hdr[32];
			uint32_t boff, blen;
			if (i < im->blocks) {
				int r = uf2_block(f, i, hdr, &boff, &blen);
				if (r < 0) return -1;
				if (r == 0 && boff == off - in) {
					uint32_t have = blen > in ? blen - in : 0;
					uint32_t take = have < n ? have : n;
					if (take && f->read(f->ctx, i * 512 + 32 + in, buf, take)) return -1;
					memset(buf + take, 0xFF, n - take);
					found = 1;
				}
			}
		} else {
			/* any order: look through every block (rare: the Pico SDK
			 * writes UF2s in address order) */
			uint32_t nb = f->size / 512;
			for (uint32_t i = 0; i < nb && !found; i++) {
				uint8_t hdr[32];
				uint32_t boff, blen;
				int r = uf2_block(f, i, hdr, &boff, &blen);
				if (r < 0) return -1;
				if (r == 0 && off >= boff && off < boff + blen) {
					uint32_t take = boff + blen - off < n ? boff + blen - off : n;
					if (f->read(f->ctx, i * 512 + 32 + (off - boff), buf, take)) return -1;
					n = take;
					found = 1;
				}
			}
		}
		if (!found) memset(buf, 0xFF, n);
		buf += n; off += n; len -= n;
	}
	return 0;
}

int tb_image_each(const struct tb_image *im,
                  int (*fn)(void *ctx, uint32_t off, const uint8_t *buf, uint32_t len),
                  void *ctx) {
	const struct tb_file *f = im->f;
	uint8_t data[476];
	if (im->kind == TB_KIND_BIN) {
		for (uint32_t off = 0; off < f->size; off += 256) {
			uint32_t n = f->size - off < 256 ? f->size - off : 256;
			if (f->read(f->ctx, off, data, n)) return -1;
			int r = fn(ctx, off, data, n);
			if (r) return r;
		}
		return 0;
	}
	uint32_t nb = f->size / 512;
	for (uint32_t i = 0; i < nb; i++) {
		uint8_t hdr[32];
		uint32_t off, len;
		int r = uf2_block(f, i, hdr, &off, &len);
		if (r < 0) return -1;
		if (r) continue;
		if (f->read(f->ctx, i * 512 + 32, data, len)) return -1;
		r = fn(ctx, off, data, len);
		if (r) return r;
	}
	return 0;
}

/* ---- binary info -------------------------------------------------------- */

struct bimap { uint32_t src, dst, dst_end; };

/* an address in the image (flash, or RAM that a copy table fills from
 * flash) as a flash offset; -1 if neither */
static int64_t bi_addr(uint32_t a, const struct bimap *m, int nm) {
	if (a >= TB_XIP_BASE && a < TB_XIP_BASE + MAX_IMAGE) return a - TB_XIP_BASE;
	for (int i = 0; i < nm; i++)
		if (a >= m[i].dst && a < m[i].dst_end) {
			uint32_t s = m[i].src + (a - m[i].dst);
			if (s >= TB_XIP_BASE && s < TB_XIP_BASE + MAX_IMAGE) return s - TB_XIP_BASE;
		}
	return -1;
}

static void bi_string(const struct tb_image *im, uint32_t a, const struct bimap *m, int nm,
                      char *out, int max) {
	int64_t off = bi_addr(a, m, nm);
	out[0] = 0;
	if (off < 0) return;
	char buf[64];
	if (tb_image_read(im, (uint32_t)off, buf, sizeof buf)) return;
	int i;
	for (i = 0; i < max - 1 && i < (int)sizeof buf && buf[i]; i++)
		out[i] = (buf[i] >= 32 && buf[i] < 127) ? buf[i] : '?';
	out[i] = 0;
}

static void binary_info(struct tb_image *im) {
	uint8_t head[256];
	if (tb_image_read(im, 0x100, head, sizeof head)) return;
	int at = -1;
	for (int i = 0; i + 20 <= 256; i += 4)
		if (le32(head + i) == BI_MARKER_START && le32(head + i + 16) == BI_MARKER_END) { at = i; break; }
	if (at < 0) return;
	uint32_t start = le32(head + at + 4), end = le32(head + at + 8), map = le32(head + at + 12);

	struct bimap m[8];
	int nm = 0;
	if (map >= TB_XIP_BASE && map < TB_XIP_BASE + MAX_IMAGE) {
		for (; nm < 8; nm++) {
			uint8_t e[12];
			if (tb_image_read(im, map - TB_XIP_BASE + 12 * nm, e, 12)) return;
			if (le32(e) == 0) break;
			m[nm].src = le32(e); m[nm].dst = le32(e + 4); m[nm].dst_end = le32(e + 8);
		}
	}
	int64_t s = bi_addr(start, m, nm), e = bi_addr(end, m, nm);
	if (s < 0 || e < s || e - s > 4 * 512) return;
	for (int64_t p = s; p < e; p += 4) {
		uint8_t w[4], ent[20];
		if (tb_image_read(im, (uint32_t)p, w, 4)) return;
		int64_t eo = bi_addr(le32(w), m, nm);
		if (eo < 0 || tb_image_read(im, (uint32_t)eo, ent, sizeof ent)) continue;
		uint16_t type = ent[0] | ent[1] << 8, tag = ent[2] | ent[3] << 8;
		/* names: the Pico SDK's ids ("RP"); block devices: any tag
		 * (MicroPython declares its filesystem with its own, "MP") */
		if (type == BI_ID_AND_STRING && tag == BI_TAG_RP) {
			uint32_t id = le32(ent + 4), str = le32(ent + 8);
			if (id == BI_ID_NAME) bi_string(im, str, m, nm, im->name, sizeof im->name);
			else if (id == BI_ID_VERSION) bi_string(im, str, m, nm, im->version, sizeof im->version);
			else if (id == BI_ID_BOARD) bi_string(im, str, m, nm, im->board, sizeof im->board);
		} else if (type == BI_BLOCK_DEVICE && im->ndata < TB_MAX_AREAS) {
			uint32_t addr = le32(ent + 8), size = le32(ent + 12);
			if (addr >= TB_XIP_BASE && size) {
				im->data[im->ndata].off = addr - TB_XIP_BASE;
				im->data[im->ndata].size = size;
				im->ndata++;
			}
		}
	}
}

/* ---- the checks --------------------------------------------------------- */

static int bad(struct tb_image *im, const char *why) {
	im->ok = 0;
	im->why = why;
	return 0;
}

int tb_image_open(struct tb_image *im, const struct tb_file *f, enum tb_kind kind,
                  uint32_t active_size, const struct tb_area *extra) {
	memset(im, 0, sizeof *im);
	im->f = f;
	im->kind = kind;

	if (kind == TB_KIND_BIN) {
		if (f->size == 0) return bad(im, "empty file");
		im->end = f->size;
	} else {
		uint32_t nb = f->size / 512, lo = 0xFFFFFFFFu, hi = 0, n = 0;
		int seq = 1;
		if (f->size % 512) return bad(im, "not a UF2 file (its size is not a multiple of 512)");
		for (uint32_t i = 0; i < nb; i++) {
			uint8_t hdr[32];
			uint32_t off, len;
			int r = uf2_block(f, i, hdr, &off, &len);
			if (r < 0) return -1;
			if (r) { seq = 0; continue; }
			if (off < lo) lo = off;
			if (off + len > hi) hi = off + len;
			if (off != 256 * n || len != 256 || n != i) seq = 0;
			n++;
		}
		if (n == 0) return bad(im, "no RP2040 code in it (another chip's UF2?)");
		if (lo != 0) return bad(im, "not built for the start of flash");
		im->blocks = n;
		im->sequential = seq;
		im->end = hi;
	}
	if (im->end > active_size) return bad(im, "larger than the active area");

	uint8_t b2[256];
	if (tb_image_read(im, 0, b2, sizeof b2)) return -1;
	int exit_ok = 0;
	for (int i = 0; i + 4 <= 252; i += 4)
		if (le32(b2 + i) == TB_XIP_BASE + 0x100) exit_ok = 1;
	if (!tb_boot2_valid(b2) || !exit_ok)
		return bad(im, "not the Pico SDK's standard flash set-up code");

	uint8_t vt[8];
	if (tb_image_read(im, 0x100, vt, sizeof vt)) return -1;
	uint32_t sp = le32(vt), pc = le32(vt + 4);
	if (sp < 0x20000000u || sp > 0x20042000u || !(pc & 1) ||
	    pc - TB_XIP_BASE < 0x100 || pc - TB_XIP_BASE >= im->end)
		return bad(im, "no start-up table after the flash set-up code");

	binary_info(im);
	if (extra && extra->size && im->ndata < TB_MAX_AREAS)
		im->data[im->ndata++] = *extra;

	uint32_t code_end = (im->end + TB_SECTOR - 1) & ~(TB_SECTOR - 1);
	for (int i = 0; i < im->ndata; i++) {
		const struct tb_area *a = &im->data[i];
		if (a->off + a->size > active_size || a->off + a->size < a->off)
			return bad(im, "keeps data outside the active area, where the drive is");
		if (a->off < code_end)
			return bad(im, "its data area overlaps its code");
		if (a->off % TB_SECTOR || a->size % TB_SECTOR)
			return bad(im, "its data area is not in whole 4 KB sectors");
	}
	/* Machdyne BASIC before Toolbelt support keeps its files in the upper
	 * half of the flash without declaring them: where the drive is */
	if (!strcmp(im->name, "werkzeug") && im->ndata == 0)
		return bad(im, "Machdyne BASIC without Toolbelt support: its files would overwrite the drive");

	im->ok = 1;
	im->why = 0;
	return 0;
}
