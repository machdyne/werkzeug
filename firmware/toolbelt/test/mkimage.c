/*
 * Werkzeug Toolbelt tests: make a flash image with a drive on it, as
 * Toolbelt makes it, holding the given files: for the emulator test
 * (test/emu/) and for looking at a drive with mtools or a loop mount.
 *
 *   mkimage 4m|1m OUT.img [CONFIG=TEXT] [DEST=FILE ...]
 *   e.g. mkimage 4m flash.img "CONFIG.TXT=timeout = 2" apps/dirtyJtag.uf2=../../dirtyJtag.uf2
 *
 * OUT.img is the whole flash; only the drive's area is written (the rest
 * is 0xFF, as erased). The drive alone: dd skip=<drive_off/4096> bs=4096.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "simflash.h"
#include "tb_sys.h"

static struct tb_sys sys;

int main(int argc, char **argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s 4m|1m OUT.img [DEST=FILE | DEST=TEXT ...]\n", argv[0]);
		return 2;
	}
	const struct tb_layout *lay = !strcmp(argv[1], "1m") ? &tb_layout_1m : &tb_layout_4m;
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, lay->flash);
	static const uint8_t boot2[256];
	if (tb_sys_init(&sys, lay, &fl, boot2)) { fprintf(stderr, "init: %s\n", sys.err); return 1; }
	for (int i = 3; i < argc; i++) {
		char *eq = strchr(argv[i], '=');
		if (!eq) { fprintf(stderr, "%s: DEST=FILE\n", argv[i]); return 2; }
		*eq = 0;
		const char *dest = argv[i], *src = eq + 1;
		uint8_t *data;
		long n;
		FILE *f = fopen(src, "rb");
		if (f) {
			fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
			data = malloc(n);
			if (fread(data, 1, n, f) != (size_t)n) return 1;
			fclose(f);
		} else {            /* not a file: the text itself */
			n = (long)strlen(src);
			data = malloc(n + 1);
			memcpy(data, src, n + 1);
		}
		FIL o;
		UINT w;
		if (f_open(&o, dest, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK || f_write(&o, data, (UINT)n, &w) != FR_OK || w != n) {
			fprintf(stderr, "%s: cannot write\n", dest);
			return 1;
		}
		f_close(&o);
		printf("%s: %ld bytes\n", dest, n);
	}
	tb_disk_flush(&sys.disk);
	/* the state sector stays erased: as on a board before the installer */
	memset(sf.mem + lay->state_off, 0xFF, 4096);
	FILE *o = fopen(argv[2], "wb");
	if (!o || fwrite(sf.mem, 1, lay->flash, o) != lay->flash) return 1;
	fclose(o);
	return 0;
}
