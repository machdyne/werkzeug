/*
 * Werkzeug Toolbelt tests: a simulated NOR flash. Erase sets a 4 KB sector
 * to 0xFF; program writes whole pages and fails (and counts a violation)
 * on any byte that was not erased, which Toolbelt must never do. Erases
 * are counted per sector, for the wear checks.
 */

#ifndef SIMFLASH_H
#define SIMFLASH_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "tb_flash.h"

struct simflash {
	uint8_t *mem;
	uint32_t size;
	uint32_t *erases;       /* per sector */
	uint32_t total_erases, programs, violations;
	int fail_after;         /* >0: the nth erase or program from now fails (power cut tests) */
};

static inline int sf_read(void *ctx, uint32_t off, void *buf, uint32_t len) {
	struct simflash *f = ctx;
	if (off + len > f->size || off + len < off) return -1;
	memcpy(buf, f->mem + off, len);
	return 0;
}

static inline int sf_tick(struct simflash *f) {
	if (f->fail_after > 0 && --f->fail_after == 0) return -1;
	return 0;
}

static inline int sf_erase(void *ctx, uint32_t off) {
	struct simflash *f = ctx;
	if (off % 4096 || off >= f->size || sf_tick(f)) return -1;
	memset(f->mem + off, 0xFF, 4096);
	f->erases[off / 4096]++;
	f->total_erases++;
	return 0;
}

static inline int sf_program(void *ctx, uint32_t off, const void *buf, uint32_t len) {
	struct simflash *f = ctx;
	if (off % 256 || len % 256 || off + len > f->size || sf_tick(f)) return -1;
	for (uint32_t i = 0; i < len; i++)
		if (f->mem[off + i] != 0xFF) { f->violations++; return -1; }
	memcpy(f->mem + off, buf, len);
	f->programs++;
	return 0;
}

static inline void simflash_init(struct simflash *f, struct tb_flash *fl, uint32_t size) {
	memset(f, 0, sizeof *f);
	f->mem = malloc(size);
	f->size = size;
	f->erases = calloc(size / 4096, sizeof *f->erases);
	memset(f->mem, 0xFF, size);
	fl->ctx = f;
	fl->read = sf_read;
	fl->erase = sf_erase;
	fl->program = sf_program;
}

static inline void simflash_counts_reset(struct simflash *f) {
	memset(f->erases, 0, (f->size / 4096) * sizeof *f->erases);
	f->total_erases = f->programs = 0;
}

#endif
