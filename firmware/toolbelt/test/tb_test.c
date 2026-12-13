/*
 * Werkzeug Toolbelt: host tests of everything that does not need the
 * board (make -C test). The images are Werkzeug's own firmwares, from
 * ../../ (the .uf2 files in firmware/), as published.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "simflash.h"
#include "tb_layout.h"
#include "tb_crc.h"
#include "tb_image.h"
#include "tb_copy.h"
#include "tb_disk.h"
#include "tb_state.h"
#include "tb_config.h"
#include "tb_menu.h"
#include "tb_boot.h"
#include "tb_sys.h"

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKF(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- files in memory ------------------------------------------------------ */

struct mem { uint8_t *p; uint32_t n; };

static struct mem load(const char *path) {
	struct mem m = { 0, 0 };
	FILE *f = fopen(path, "rb");
	if (!f) { printf("cannot open %s\n", path); exit(2); }
	fseek(f, 0, SEEK_END);
	m.n = (uint32_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	m.p = malloc(m.n);
	if (fread(m.p, 1, m.n, f) != m.n) exit(2);
	fclose(f);
	return m;
}

static int mem_read(void *ctx, uint32_t off, void *buf, uint32_t len) {
	struct mem *m = ctx;
	if (off + len > m->n) return -1;
	memcpy(buf, m->p + off, len);
	return 0;
}

static struct tb_file memfile(struct mem *m) {
	struct tb_file f = { m, m->n, mem_read };
	return f;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* the image of a UF2 as a .bin (from the start of flash) */
static struct mem uf2_to_bin(struct mem u) {
	uint32_t end = 0;
	for (uint32_t i = 0; i < u.n; i += 512) {
		uint32_t a = le32(u.p + i + 12) - TB_XIP_BASE, n = le32(u.p + i + 16);
		if (a + n > end) end = a + n;
	}
	struct mem b = { malloc(end), end };
	memset(b.p, 0xFF, end);
	for (uint32_t i = 0; i < u.n; i += 512)
		memcpy(b.p + le32(u.p + i + 12) - TB_XIP_BASE, u.p + i + 32, le32(u.p + i + 16));
	return b;
}

static struct mem copy_mem(struct mem m) {
	struct mem c = { malloc(m.n), m.n };
	memcpy(c.p, m.p, m.n);
	return c;
}

/* Toolbelt's flash set-up code for a test: a stock one whose exit goes to
 * Toolbelt (as the real one does), its CRC fixed */
static void make_boot2(const struct mem *stock, uint32_t tb_off, uint8_t out[256]) {
	memcpy(out, stock->p + 32, 256);
	for (int i = 0; i + 4 <= 252; i += 4)
		if (le32(out + i) == TB_XIP_BASE + 0x100) put32(out + i, TB_XIP_BASE + tb_off);
	put32(out + 252, tb_boot2_crc(out));
}

#define FW "../../"
static const char *images[] = { "dirtyJtag.uf2", "dirtyJtag_alt.uf2", "dirtyJtag_orig.uf2",
                                 "musli.uf2", "micropython.uf2" };
#define NIMG 5

/* ---- CRCs ---------------------------------------------------------------- */

static void test_crc(void) {
	CHECK(tb_crc32(0, "123456789", 9) == 0xCBF43926u);
	CHECK(tb_crc32(tb_crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);
	for (int i = 0; i < NIMG; i++) {
		char p[64];
		snprintf(p, sizeof p, FW "%s", images[i]);
		struct mem u = load(p);
		CHECKF(tb_boot2_valid(u.p + 32), "%s: its boot2's CRC", images[i]);
		u.p[32 + 10] ^= 1;
		CHECK(!tb_boot2_valid(u.p + 32));
		free(u.p);
	}
}

/* ---- images --------------------------------------------------------------- */

static void test_images(void) {
	static const uint32_t kb[NIMG] = { 29, 28, 24, 27, 324 };
	for (int i = 0; i < NIMG; i++) {
		char p[64];
		snprintf(p, sizeof p, FW "%s", images[i]);
		struct mem u = load(p), b = uf2_to_bin(u);
		struct tb_file fu = memfile(&u), fb = memfile(&b);
		struct tb_image iu, ib;
		CHECK(tb_image_open(&iu, &fu, TB_KIND_UF2, tb_layout_4m.active, 0) == 0);
		CHECKF(iu.ok, "%s: %s", images[i], iu.why);
		CHECK(iu.sequential);
		CHECKF(iu.end / 1024 == kb[i], "%s: %u KB", images[i], (unsigned)(iu.end / 1024));
		CHECKF(iu.name[0], "%s: no name", images[i]);
		printf("  %-20s %-12s %-44s %-20s %4u KB", images[i], iu.name, iu.version, iu.board,
		       (unsigned)(iu.end / 1024));
		for (int k = 0; k < iu.ndata; k++)
			printf("  data 0x%06X %u KB", (unsigned)iu.data[k].off, (unsigned)(iu.data[k].size / 1024));
		printf("\n");
		CHECK(tb_image_open(&ib, &fb, TB_KIND_BIN, tb_layout_4m.active, 0) == 0);
		CHECK(ib.ok && ib.end == b.n && !strcmp(ib.name, iu.name) && ib.ndata == iu.ndata);
		/* reading the image: the same through both */
		uint8_t x[1000], y[1000];
		for (uint32_t off = 0; off < iu.end; off += 997) {
			CHECK(tb_image_read(&iu, off, x, sizeof x) == 0);
			CHECK(tb_image_read(&ib, off, y, sizeof y) == 0);
			if (memcmp(x, y, sizeof x)) { CHECK(0); break; }
		}
		/* on a 1 MB board */
		struct tb_image i1;
		CHECK(tb_image_open(&i1, &fu, TB_KIND_UF2, tb_layout_1m.active, 0) == 0);
		if (iu.end > tb_layout_1m.active) CHECK(!i1.ok && strstr(i1.why, "larger"));
		else CHECK(i1.ok);
		free(u.p); free(b.p);
	}

	struct mem mp = load(FW "micropython.uf2");
	struct tb_file f = memfile(&mp);
	struct tb_image im;
	tb_image_open(&im, &f, TB_KIND_UF2, tb_layout_4m.active, 0);
	CHECK(!strcmp(im.name, "MicroPython"));
	CHECK(im.ndata == 1 && im.data[0].off == 0x0A0000 && im.data[0].size == 384 * 1024);
	CHECK(!strcmp(im.board, "machdyne_werkzeug"));

	/* shuffled blocks: the same image, read the slow way */
	struct mem d = load(FW "dirtyJtag.uf2"), s = copy_mem(d);
	uint32_t nb = s.n / 512;
	srand(1);
	for (uint32_t i = nb - 1; i > 0; i--) {
		uint32_t j = (uint32_t)rand() % (i + 1);
		uint8_t t[512];
		memcpy(t, s.p + 512 * i, 512); memcpy(s.p + 512 * i, s.p + 512 * j, 512); memcpy(s.p + 512 * j, t, 512);
	}
	struct tb_file fd = memfile(&d), fs = memfile(&s);
	struct tb_image id, is;
	tb_image_open(&id, &fd, TB_KIND_UF2, tb_layout_4m.active, 0);
	tb_image_open(&is, &fs, TB_KIND_UF2, tb_layout_4m.active, 0);
	CHECK(is.ok && !is.sequential && is.end == id.end && !strcmp(is.name, id.name));

	/* refusals */
	struct mem m;
	struct tb_file fm;
	struct tb_image r;
#define REFUSE(prep, text) do { m = copy_mem(d); prep; fm = memfile(&m); \
	CHECK(tb_image_open(&r, &fm, TB_KIND_UF2, tb_layout_4m.active, 0) == 0); \
	CHECKF(!r.ok && r.why && strstr(r.why, text), "%s", r.why ? r.why : "accepted"); free(m.p); } while (0)
	REFUSE(for (uint32_t i = 0; i < m.n; i += 512) put32(m.p + i + 28, 0xE48BFF59u), "no RP2040 code");
	REFUSE(for (uint32_t i = 0; i < m.n; i += 512) put32(m.p + i + 12, le32(m.p + i + 12) + 0x10000), "start of flash");
	REFUSE(m.p[32 + 20] ^= 0x40, "set-up code");
	REFUSE(put32(m.p + 512 + 32 + 4, 0x10000001u), "start-up table");      /* reset vector before 0x100 */
	REFUSE(m.n = 1000, "not a UF2");
	REFUSE({   /* Machdyne BASIC's stock name, no data area declared */
		for (uint32_t i = 0; i < m.n; i++)
			if (!memcmp(m.p + i, "dirtyJtag", 10)) { memcpy(m.p + i, "werkzeug", 9); }
	}, "Machdyne BASIC");
	/* data areas: CONFIG.TXT's, checked like the image's */
	struct tb_area over = { 0x4000, 0x4000 }, out = { 0xF0000, 0x20000 }, fine = { 0xC0000, 0x10000 };
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &over) == 0 && !r.ok && strstr(r.why, "overlaps"));
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &out) == 0 && !r.ok && strstr(r.why, "outside"));
	CHECK(tb_image_open(&r, &fd, TB_KIND_UF2, tb_layout_4m.active, &fine) == 0 && r.ok && r.ndata == 1);
	free(d.p); free(s.p); free(mp.p);
}

/* ---- copying into the active area ------------------------------------------ */

static void test_copy(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 4u << 20);
	for (uint32_t i = 0; i < (1u << 20); i++) sf.mem[i] = (uint8_t)(i * 7 + 3);   /* the last app */

	struct mem u = load(FW "dirtyJtag.uf2"), b = uf2_to_bin(u);
	uint8_t boot2[256], sec[8192];
	make_boot2(&u, tb_layout_4m.tb_off, boot2);
	struct tb_file f = memfile(&u);
	struct tb_image im;
	tb_image_open(&im, &f, TB_KIND_UF2, tb_layout_4m.active, 0);
	struct tb_copied c;
	CHECK(tb_copy(&im, &fl, boot2, sec, &c) == 0);
	CHECK(sf.violations == 0);
	CHECK(!memcmp(sf.mem, boot2, 256));
	CHECK(!memcmp(sf.mem + 256, b.p + 256, b.n - 256));
	CHECK(c.end == ((b.n + 4095) & ~4095u));
	for (uint32_t i = b.n; i < c.end; i++) if (sf.mem[i] != 0xFF) { CHECK(0); break; }
	CHECK(sf.mem[c.end] == (uint8_t)(c.end * 7 + 3));      /* beyond the image: untouched */
	CHECK(c.crc == tb_crc32(0, sf.mem, c.end));
	CHECK(c.crc0 == tb_crc32(0, sf.mem, 4096));
	int once = 1;
	for (uint32_t s = 0; s < c.end / 4096; s++) once &= sf.erases[s] == 1;
	CHECK(once);
	uint8_t first[4096];
	memcpy(first, sf.mem, 4096);

	/* shuffled blocks: the same result */
	struct mem s = copy_mem(u);
	srand(7);
	uint32_t nb = s.n / 512;
	for (uint32_t i = nb - 1; i > 0; i--) {
		uint32_t j = (uint32_t)rand() % (i + 1);
		uint8_t t[512];
		memcpy(t, s.p + 512 * i, 512); memcpy(s.p + 512 * i, s.p + 512 * j, 512); memcpy(s.p + 512 * j, t, 512);
	}
	for (uint32_t i = 0; i < (1u << 20); i++) sf.mem[i] = (uint8_t)(i * 5);
	struct tb_file fs = memfile(&s);
	struct tb_image is;
	tb_image_open(&is, &fs, TB_KIND_UF2, tb_layout_4m.active, 0);
	struct tb_copied c2;
	CHECK(tb_copy(&is, &fl, boot2, sec, &c2) == 0 && sf.violations == 0);
	CHECK(c2.crc == c.crc && c2.end == c.end && !memcmp(sf.mem, first, 4096));

	/* a .bin: the same */
	struct tb_file fb = memfile(&b);
	struct tb_image ib;
	tb_image_open(&ib, &fb, TB_KIND_BIN, tb_layout_4m.active, 0);
	struct tb_copied c3;
	CHECK(tb_copy(&ib, &fl, boot2, sec, &c3) == 0 && c3.crc == c.crc);

	/* a flash failure halfway: an error, never a half-written success */
	sf.fail_after = 5;
	struct tb_copied c4;
	CHECK(tb_copy(&im, &fl, boot2, sec, &c4) == -1);
	sf.fail_after = 0;
	free(u.p); free(b.p); free(s.p); free(sf.mem); free(sf.erases);
}

/* ---- the drive's block layer ------------------------------------------------ */

static void test_disk(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 1u << 20);
	struct tb_disk d;
	tb_disk_init(&d, &fl, 0x40000, 0xA0000);
	CHECK(tb_disk_sectors(&d) == 0xA0000 / 512);
	uint32_t n = tb_disk_sectors(&d);
	uint8_t *model = malloc(n * 512);
	memset(model, 0xFF, n * 512);
	srand(3);
	uint8_t buf[8 * 512];
	for (int k = 0; k < 3000; k++) {
		uint32_t cnt = 1 + (uint32_t)rand() % 8, lba = (uint32_t)rand() % (n - cnt);
		if (k % 3 == 0) {   /* writes that stay near each other, as a filesystem's do */
			lba = (uint32_t)(k / 3 % 40) * 8 + (uint32_t)rand() % 8;
		}
		if (rand() % 3) {
			for (uint32_t i = 0; i < cnt * 512; i++) buf[i] = (uint8_t)rand();
			CHECK(tb_disk_write(&d, lba, buf, cnt) == 0);
			memcpy(model + lba * 512, buf, cnt * 512);
		} else {
			CHECK(tb_disk_read(&d, lba, buf, cnt) == 0);
			if (memcmp(buf, model + lba * 512, cnt * 512)) { CHECK(0); break; }
		}
		if (k % 500 == 0) CHECK(tb_disk_flush(&d) == 0);
	}
	CHECK(tb_disk_flush(&d) == 0);
	CHECK(!memcmp(sf.mem + 0x40000, model, n * 512));
	CHECK(sf.violations == 0);
	/* only the drive's area was touched */
	int outside = 0;
	for (uint32_t s = 0; s < 256; s++) if ((s < 0x40 || s >= 0xE0) && sf.erases[s]) outside = 1;
	CHECK(!outside);
	/* the same data again: no erase */
	simflash_counts_reset(&sf);
	CHECK(tb_disk_write(&d, 100, model + 100 * 512, 8) == 0 && tb_disk_flush(&d) == 0 && sf.total_erases == 0);
	/* 8 sectors of one erase sector, written one by one: one erase */
	memset(buf, 0x5A, 512);
	for (int i = 0; i < 8; i++) tb_disk_write(&d, 800 + i, buf, 1);
	tb_disk_flush(&d);
	CHECK(sf.total_erases == 1);
	CHECK(tb_disk_read(&d, n - 1, buf, 2) == -1 && tb_disk_write(&d, n, buf, 1) == -1);
	free(model); free(sf.mem); free(sf.erases);
}

/* ---- state, config, boot decision ------------------------------------------- */

static void test_state_config_boot(void) {
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, 1u << 20);
	struct tb_state s, r;
	CHECK(tb_state_read(&fl, 0xFF000, &r) == 0);
	memset(&s, 0, sizeof s);
	strcpy(s.app, "dirtyJtag.uf2");
	s.flags = TB_STATE_ACTIVE;
	s.crc0 = 0x1234;
	CHECK(tb_state_write(&fl, 0xFF000, &s) == 0 && tb_state_read(&fl, 0xFF000, &r) == 1);
	CHECK(!strcmp(r.app, "dirtyJtag.uf2") && r.seq == 1 && r.crc0 == 0x1234);
	sf.mem[0xFF000 + 20] ^= 1;
	CHECK(tb_state_read(&fl, 0xFF000, &r) == 0);

	/* the boot decision */
	struct tb_state st;
	memset(&st, 0, sizeof st);
	st.flags = TB_STATE_ACTIVE;
	st.crc0 = 77;
	st.magic = TB_STATE_MAGIC;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	struct tb_boot_in in = { 0, 0, 0, &st, 77 };
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* timeout > 0: the menu */
	in.scratch0 = TB_REQ_START; in.scratch1 = ~TB_REQ_START;
	CHECK(tb_boot_decide(&in) == TB_BOOT_APP);                          /* the menu chose */
	in.crc0 = 78;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* sector 0 changed: copy again */
	in.crc0 = 77; in.double_reset = 1;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU_HELD);
	in.double_reset = 0; in.scratch0 = TB_REQ_MENU; in.scratch1 = ~TB_REQ_MENU;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU_HELD);
	in.scratch0 = in.scratch1 = 0;
	st.flags |= TB_STATE_TIMEOUT0;
	st.crc_self = tb_crc32(0, &st, sizeof st - 4);
	CHECK(tb_boot_decide(&in) == TB_BOOT_APP);                          /* timeout 0 */
	st.crc_self ^= 1;
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);                         /* damaged state */
	in.scratch0 = TB_REQ_START; in.scratch1 = 0;                        /* half a message */
	CHECK(tb_boot_decide(&in) == TB_BOOT_MENU);

	/* CONFIG.TXT */
	struct tb_config c;
	tb_config_defaults(&c);
	tb_config_parse(&c, tb_config_template, (uint32_t)strlen(tb_config_template));
	CHECK(c.timeout_s == 8 && c.drive == TB_DRIVE_MENU && c.button && c.keep_data && !c.bad_lines);
	const char *t = "Timeout=0\r\ndefault = micropython.uf2  # the usual\n  drive = ALWAYS\nbutton=off\n"
	                "keep-data = no\ndata.basic.uf2 = 0x080000 512K\nnonsense\ntimeout = lots\n";
	tb_config_defaults(&c);
	tb_config_parse(&c, t, (uint32_t)strlen(t));
	CHECK(c.timeout_s == 0 && !strcmp(c.deflt, "micropython.uf2") && c.drive == TB_DRIVE_ALWAYS);
	CHECK(!c.button && !c.keep_data && c.bad_lines == 2 && !strcmp(c.first_bad, "nonsense"));
	const struct tb_area *a = tb_config_data(&c, "BASIC.UF2");
	CHECK(a && a->off == 0x80000 && a->size == 512 * 1024);
	free(sf.mem); free(sf.erases);
}

/* ---- the menu ---------------------------------------------------------------- */

static char outbuf[8192];
static void out(void *ctx, const char *s) {
	(void)ctx;
	if (strlen(outbuf) + strlen(s) < sizeof outbuf) strcat(outbuf, s);
}

static enum tb_action keys(struct tb_menu *m, const char *s) {
	enum tb_action a = TB_ACT_NONE;
	for (; *s; s++) { enum tb_action r = tb_menu_key(m, *s); if (r != TB_ACT_NONE) a = r; }
	return a;
}

static void test_menu(void) {
	struct tb_app apps[4];
	memset(apps, 0, sizeof apps);
	const char *files[] = { "dirtyJtag.uf2", "micropython.uf2", "werkzeug.uf2", "musli.uf2" };
	const char *names[] = { "DirtyJTAG", "MicroPython", "werkzeug", "dev_musli" };
	for (int i = 0; i < 4; i++) {
		strcpy(apps[i].file, files[i]); strcpy(apps[i].name, names[i]);
		apps[i].ok = i != 2; apps[i].size = 30000;
		apps[i].why = i == 2 ? "Machdyne BASIC without Toolbelt support" : 0;
	}
	struct tb_menu m;
	outbuf[0] = 0;
	tb_menu_init(&m, apps, 4, 1, 8000, 0, "Werkzeug Toolbelt", out, 0);
	tb_menu_draw(&m);
	CHECK(strstr(outbuf, "MicroPython") && strstr(outbuf, "Machdyne BASIC"));
	CHECK(tb_menu_tick(&m, 3000) == TB_ACT_NONE && strstr(outbuf, "in 5 s"));
	CHECK(tb_menu_tick(&m, 5000) == TB_ACT_START && m.index == 1 && !m.set_default);

	/* a key stops it; a line starts app 1; the LF of CR LF does nothing */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	CHECK(tb_menu_key(&m, '\r') == TB_ACT_NONE && m.held);
	CHECK(tb_menu_key(&m, '\n') == TB_ACT_NONE);
	CHECK(tb_menu_tick(&m, 60000) == TB_ACT_NONE);
	CHECK(keys(&m, "1\r\n") == TB_ACT_START && m.index == 0);
	CHECK(keys(&m, "3\r") == TB_ACT_NONE);                          /* cannot run */
	CHECK(keys(&m, "start musli\r") == TB_ACT_START && m.index == 3);
	CHECK(keys(&m, "s MICROPYTHON\r") == TB_ACT_START && m.index == 1);
	CHECK(keys(&m, "d dirtyjtag.uf2\r") == TB_ACT_DEFAULT && m.index == 0 && m.deflt == 0);
	CHECK(keys(&m, "\r") == TB_ACT_START && m.index == 0);           /* Enter: the shown one */
	CHECK(keys(&m, "b\r") == TB_ACT_BOOTLOADER);
	CHECK(keys(&m, "r\r") == TB_ACT_RESCAN);
	CHECK(keys(&m, "xyz\r") == TB_ACT_NONE && strstr(outbuf, "unknown"));
	CHECK(keys(&m, "9\r") == TB_ACT_NONE);
	CHECK(keys(&m, "musx\b\bli\r") == TB_ACT_NONE);                  /* "musli" alone is not a command */
	/* a script: no stopping key wasted */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	CHECK(keys(&m, "start dirtyJtag\r\n") == TB_ACT_START && m.index == 0);

	/* the button: next app (skipping the one that cannot run), the countdown again */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	tb_menu_tick(&m, 6000);
	CHECK(tb_menu_button(&m, 0) == TB_ACT_NONE && m.shown == 3 && m.blink == 4 && m.left_ms == 8000);
	CHECK(tb_menu_button(&m, 0) == TB_ACT_NONE && m.shown == 0 && m.blink == 1);
	CHECK(tb_menu_tick(&m, 8000) == TB_ACT_START && m.index == 0);
	CHECK(tb_menu_button(&m, 1) == TB_ACT_START && m.index == 0 && m.set_default);
	/* held down: the countdown waits long enough for the 2 s hold */
	tb_menu_init(&m, apps, 4, 1, 2000, 0, 0, out, 0);
	tb_menu_tick(&m, 1500);
	tb_menu_button_down(&m);
	CHECK(tb_menu_tick(&m, 2000) == TB_ACT_NONE);
	CHECK(tb_menu_button(&m, 1) == TB_ACT_START && m.index == 1 && m.set_default);
	/* the button restarts a stopped countdown */
	tb_menu_init(&m, apps, 4, 1, 8000, 1, 0, out, 0);
	CHECK(tb_menu_tick(&m, 9000) == TB_ACT_NONE);
	tb_menu_button(&m, 0);
	CHECK(!m.held && tb_menu_tick(&m, 9000) == TB_ACT_START && m.index == 3);

	/* a terminal opening shows the whole countdown; a drive write stops it */
	tb_menu_init(&m, apps, 4, 1, 8000, 0, 0, out, 0);
	tb_menu_tick(&m, 7000);
	tb_menu_terminal(&m);
	CHECK(m.left_ms == 8000);
	tb_menu_drive_write(&m);
	CHECK(m.held && tb_menu_tick(&m, 60000) == TB_ACT_NONE);

	/* nothing that can run: no countdown */
	struct tb_app bad = apps[2];
	tb_menu_init(&m, &bad, 1, 0, 8000, 0, 0, out, 0);
	CHECK(m.held && tb_menu_tick(&m, 60000) == TB_ACT_NONE && keys(&m, "\r") == TB_ACT_NONE);
	tb_menu_init(&m, apps, 0, -1, 8000, 0, 0, out, 0);
	outbuf[0] = 0;
	tb_menu_draw(&m);
	CHECK(strstr(outbuf, "no apps"));
}

/* ---- the whole: drive, apps, switching, keep-data ------------------------------- */

static int put_file(const char *path, const struct mem *m) {
	FIL f;
	UINT n;
	if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return -1;
	FRESULT r = f_write(&f, m->p, m->n, &n);
	f_close(&f);
	return r == FR_OK && n == m->n ? 0 : -1;
}

static int find(struct tb_sys *s, const char *file) {
	for (int i = 0; i < s->napps; i++) if (!strcmp(s->apps[i].file, file)) return i;
	return -1;
}

static struct tb_sys sys;

static void test_sys(const struct tb_layout *lay) {
	printf("  %s layout\n", lay->name);
	struct simflash sf;
	struct tb_flash fl;
	simflash_init(&sf, &fl, lay->flash);
	struct mem dj = load(FW "dirtyJtag.uf2"), mu = load(FW "musli.uf2"), mp = load(FW "micropython.uf2");
	uint8_t boot2[256];
	make_boot2(&dj, lay->tb_off, boot2);

	sys.jedec = 0xEF4000u | lay->jedec_cap;
	CHECK(tb_sys_init(&sys, lay, &fl, boot2) == 0);
	CHECK(sys.formatted && sys.cfg.timeout_s == 8);
	CHECK(sys.fs.fs_type == FS_FAT12 && sys.fs.csize == 8 && sys.fs.database % 8 == 0);
	CHECK(sys.fs.volbase == 0);    /* no partition table */
	char label[24];
	CHECK(f_getlabel("", label, 0) == FR_OK && !strcmp(label, "WERKZEUG"));
	/* only the drive's area and the state were written */
	int outside = 0;
	for (uint32_t s = 0; s < lay->flash / 4096; s++) {
		uint32_t o = s * 4096;
		if (sf.erases[s] && (o < lay->drive_off || o >= lay->drive_off + lay->drive_size) && o != lay->state_off) outside = 1;
	}
	CHECK(!outside);

	/* the computer copies apps in */
	CHECK(put_file("apps/dirtyJtag.uf2", &dj) == 0);
	CHECK(put_file("apps/musli.uf2", &mu) == 0);
	/* MicroPython (650 KB as .uf2) only on the 4 MB drive: it cannot run on 1 MB */
	if (lay == &tb_layout_4m) CHECK(put_file("apps/micropython.uf2", &mp) == 0);
	struct mem junk = { (uint8_t *)"not an image", 12 };
	put_file("apps/README.txt", &junk);
	put_file("apps/._musli.uf2", &junk);     /* macOS's companion file */
	put_file("apps/broken.uf2", &junk);
	tb_disk_flush(&sys.disk);
	CHECK(tb_sys_scan(&sys) == 0);
	int want = lay == &tb_layout_4m ? 4 : 3;
	CHECKF(sys.napps == want, "%d apps", sys.napps);
	int idj = find(&sys, "dirtyJtag.uf2"), imu = find(&sys, "musli.uf2"), imp = find(&sys, "micropython.uf2"),
	    ibr = find(&sys, "broken.uf2");
	CHECK(idj >= 0 && imu >= 0 && ibr >= 0 && (imp >= 0) == (lay == &tb_layout_4m));
	CHECK(sys.apps[idj].ok && sys.apps[imu].ok && !sys.apps[ibr].ok);
	if (imp >= 0) CHECK(sys.apps[imp].ok);
	CHECK(sys.deflt == find(&sys, "dirtyJtag.uf2"));      /* the first that can run (sorted: broken, dirtyJtag, ...) */

	/* start DirtyJTAG */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0);
	CHECK(sf.violations == 0);
	CHECK(!memcmp(sf.mem, boot2, 256));
	struct tb_state st;
	CHECK(tb_state_read(&fl, lay->state_off, &st) && (st.flags & TB_STATE_ACTIVE) && !strcmp(st.app, "dirtyJtag.uf2"));
	CHECK(st.crc0 == tb_crc32(0, sf.mem, 4096) && st.crc == tb_crc32(0, sf.mem, st.end));
	/* again: nothing copied */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases == 0);
	/* the installer (or a UF2 dropped on the RP2040's drive) wrote over sector 0: copied again */
	sf.mem[300] ^= 0xFF;
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases > 0 && tb_crc32(0, sf.mem, st.end) == st.crc);
	/* the file was replaced (same name): copied again */
	struct mem dj2 = copy_mem(dj);
	dj2.p[512 * 20 + 32 + 7] ^= 1;          /* a byte of code */
	put_file("apps/dirtyJtag.uf2", &dj2);
	tb_disk_flush(&sys.disk);
	tb_sys_scan(&sys);
	idj = find(&sys, "dirtyJtag.uf2");
	simflash_counts_reset(&sf);
	CHECK(tb_sys_prepare(&sys, idj) == 0 && sf.total_erases > 0);
	CHECK(sf.mem[20 * 256 + 7] == dj2.p[512 * 20 + 32 + 7]);

	/* the default from the menu: kept in the state while CONFIG.TXT stays */
	CHECK(tb_sys_set_default(&sys, find(&sys, "musli.uf2")) == 0);
	tb_sys_scan(&sys);
	CHECK(sys.deflt == find(&sys, "musli.uf2"));

	if (lay == &tb_layout_4m) {
		/* MicroPython: its data area */
		imp = find(&sys, "micropython.uf2");
		CHECK(sys.app_data[imp].off == 0x0A0000 && sys.app_data[imp].size == 384 * 1024);
		CHECK(tb_sys_prepare(&sys, imp) == 0 && sf.violations == 0);
		/* its data area starts erased (it formats its filesystem) */
		int erased = 1;
		for (uint32_t i = 0x0A0000; i < 0x100000; i++) if (sf.mem[i] != 0xFF) { erased = 0; break; }
		CHECK(erased);
		/* MicroPython writes files */
		for (uint32_t i = 0x0A0000; i < 0x0A0000 + 8192; i++) sf.mem[i] = (uint8_t)(i * 13);
		sf.mem[0x0FFFFF] = 0x42;
		/* to DirtyJTAG: its data saved */
		CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);
		FIL f;
		CHECK(f_open(&f, "data/micropython.bin", FA_READ) == FR_OK && f_size(&f) == 384 * 1024);
		f_close(&f);
		/* DirtyJTAG writes over MicroPython's area (as any app might, if it were bigger) */
		memset(sf.mem + 0x0A0000, 0, 4096);
		/* back to MicroPython: its files are back */
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		int back = sf.mem[0x0FFFFF] == 0x42;
		for (uint32_t i = 0x0A0000; i < 0x0A0000 + 8192 && back; i++) back = sf.mem[i] == (uint8_t)(i * 13);
		CHECK(back);
		/* away and back without a change: the saved copy is not rewritten */
		uint32_t before = sys.disk.erases;
		CHECK(tb_sys_prepare(&sys, find(&sys, "musli.uf2")) == 0);
		CHECK(sys.disk.erases == before);
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		CHECK(sf.mem[0x0FFFFF] == 0x42);
		/* keep-data off: a fresh area */
		sys.cfg.keep_data = 0;
		CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);
		CHECK(tb_sys_prepare(&sys, find(&sys, "micropython.uf2")) == 0);
		CHECK(sf.mem[0x0FFFFF] == 0xFF);
		sys.cfg.keep_data = 1;
	}

	/* a power cut while copying: the next start finds no app in the active area */
	sf.fail_after = 3;
	CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == -1 || 1);
	sf.fail_after = 0;
	struct tb_state after;
	if (tb_state_read(&fl, lay->state_off, &after) && (after.flags & TB_STATE_ACTIVE))
		CHECK(tb_crc32(0, sf.mem, after.end) == after.crc);   /* if it says an app is there, it is whole */
	CHECK(tb_sys_prepare(&sys, find(&sys, "dirtyJtag.uf2")) == 0);

	/* INFO.TXT */
	CHECK(tb_sys_write_info(&sys) == 0);
	char info[2048];
	tb_sys_info(&sys, info, sizeof info);
	CHECK(strstr(info, "dirtyJtag.uf2") && strstr(info, "broken.uf2") && strstr(info, "cannot run"));
	CHECK(tb_sys_write_info(&sys) == 0);       /* its free space changed with the first write */
	simflash_counts_reset(&sf);
	CHECK(tb_sys_write_info(&sys) == 0 && sf.total_erases == 0);       /* unchanged: not rewritten */

	/* a restart: the drive is mounted, not made again; the state is kept */
	CHECK(tb_sys_init(&sys, lay, &fl, boot2) == 0 && !sys.formatted && sys.state_ok);
	tb_sys_scan(&sys);
	CHECK(sys.napps == want && sys.deflt == find(&sys, "musli.uf2"));
	/* CONFIG.TXT changed: its default wins over the menu's */
	struct mem cfg = { (uint8_t *)"default = dirtyJtag.uf2\r\ntimeout = 0\r\n", 39 };
	put_file("CONFIG.TXT", &cfg);
	tb_disk_flush(&sys.disk);
	CHECK(tb_sys_init(&sys, lay, &fl, boot2) == 0 && (sys.st.flags & TB_STATE_TIMEOUT0));
	tb_sys_scan(&sys);
	CHECK(sys.deflt == find(&sys, "dirtyJtag.uf2"));
	CHECK(sf.violations == 0);
	free(dj.p); free(dj2.p); free(mu.p); free(mp.p); free(sf.mem); free(sf.erases);
}

int main(void) {
	test_crc();
	printf("images:\n");
	test_images();
	test_copy();
	test_disk();
	test_state_config_boot();
	test_menu();
	printf("drive and apps:\n");
	test_sys(&tb_layout_4m);
	test_sys(&tb_layout_1m);
	printf("toolbelt tests: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
