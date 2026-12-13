/*
 * Werkzeug Toolbelt: an app's image, read from its file on the drive (a
 * .uf2 or a .bin), and whether Toolbelt can run it (README.md, sections
 * 4, 6 and 7).
 *
 * A .uf2 is a series of 512-byte blocks, each carrying up to 256 bytes for
 * one flash address; a .bin is the image itself, from the start of flash.
 * The image must be built for the start of flash (0x10000000) with the
 * Pico SDK's standard flash set-up code (boot2), fit the active area, and
 * keep any data of its own inside the active area. Its name, version and
 * data areas come from the Pico SDK's binary info in the image (what
 * `picotool info` shows).
 */

#ifndef TB_IMAGE_H
#define TB_IMAGE_H

#include <stdint.h>

/* a file: read len bytes at off; returns 0, or -1 */
struct tb_file {
	void *ctx;
	uint32_t size;
	int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
};

enum tb_kind { TB_KIND_UF2, TB_KIND_BIN };

#define TB_UF2_FAMILY_RP2040    0xE48BFF56u
#define TB_MAX_AREAS            2

struct tb_area { uint32_t off, size; };   /* flash offsets */

struct tb_image {
	const struct tb_file *f;
	enum tb_kind kind;
	uint32_t end;               /* flash offset after the last byte of the image */
	uint32_t blocks;            /* UF2: blocks for the RP2040's flash */
	int sequential;             /* UF2: block i holds address 0x10000000 + 256 i */
	char name[40];              /* program name (or the file's name, set by the caller) */
	char version[40];
	char board[32];
	struct tb_area data[TB_MAX_AREAS];  /* declared data areas (block devices) */
	int ndata;
	int ok;                     /* 1: Toolbelt can run it */
	const char *why;            /* if not: why (static text) */
};

/* Open and check an image; data areas the image does not declare can be
 * given (from CONFIG.TXT). Returns 0 if the file was readable (then
 * im->ok says whether it can run, im->why why not), or -1. */
int tb_image_open(struct tb_image *im, const struct tb_file *f, enum tb_kind kind,
                  uint32_t active_size, const struct tb_area *extra);

/* read len bytes of the image at flash offset off (bytes the file does not
 * hold read as 0xFF); returns 0, or -1 */
int tb_image_read(const struct tb_image *im, uint32_t off, void *buf, uint32_t len);

/* every piece of the image in file order: fn(ctx, flash offset, bytes, len);
 * stops at the first non-zero return of fn and returns it; -1: read error */
int tb_image_each(const struct tb_image *im,
                  int (*fn)(void *ctx, uint32_t off, const uint8_t *buf, uint32_t len),
                  void *ctx);

#endif
