/*
 * Werkzeug Toolbelt: the drive and the apps on it (tb_sys.h).
 */

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "tb_sys.h"
#include "tb_copy.h"
#include "tb_crc.h"

#define LABEL "WERKZEUG"

static int fail(struct tb_sys *s, const char *what, const char *detail) {
	snprintf(s->err, sizeof s->err, "%s%s%s", what, detail ? ": " : "", detail ? detail : "");
	return -1;
}

static const char *fres(FRESULT r) {
	switch (r) {
	case FR_OK: return "ok";
	case FR_DISK_ERR: return "flash error";
	case FR_NO_FILE: case FR_NO_PATH: return "not found";
	case FR_DENIED: return "the drive is full";
	case FR_NO_FILESYSTEM: return "no filesystem";
	default: return "filesystem error";
	}
}

/* ---- a file on the drive as a tb_file ----------------------------------- */

static int fil_read(void *ctx, uint32_t off, void *buf, uint32_t len) {
	FIL *f = ctx;
	UINT n;
	if (f_lseek(f, off) != FR_OK || f_read(f, buf, len, &n) != FR_OK || n != len) return -1;
	return 0;
}

static int ext_is(const char *name, const char *ext) {
	const char *dot = strrchr(name, '.');
	if (!dot) return 0;
	for (dot++; *dot && *ext; dot++, ext++)
		if (tolower((unsigned char)*dot) != *ext) return 0;
	return !*dot && !*ext;
}

static void stem(const char *file, char *out, size_t max) {
	const char *dot = strrchr(file, '.');
	size_t n = dot ? (size_t)(dot - file) : strlen(file);
	if (n >= max) n = max - 1;
	memcpy(out, file, n);
	out[n] = 0;
}

/* open apps/file and check it */
static int open_image(struct tb_sys *s, const char *file, FIL *f, struct tb_file *tf,
                      struct tb_image *im) {
	char path[80];
	snprintf(path, sizeof path, "apps/%s", file);
	if (f_open(f, path, FA_READ) != FR_OK) return -1;
	tf->ctx = f;
	tf->size = (uint32_t)f_size(f);
	tf->read = fil_read;
	enum tb_kind kind = ext_is(file, "bin") ? TB_KIND_BIN : TB_KIND_UF2;
	if (tb_image_open(im, tf, kind, s->lay->active, tb_config_data(&s->cfg, file))) {
		f_close(f);
		return -1;
	}
	return 0;
}

static uint32_t file_crc(struct tb_sys *s, FIL *f) {
	uint32_t crc = 0;
	UINT n;
	f_lseek(f, 0);
	do {
		if (f_read(f, s->sec, sizeof s->sec, &n) != FR_OK) return 0;
		crc = tb_crc32(crc, s->sec, n);
	} while (n == sizeof s->sec);
	return crc;
}

/* ---- making and reading the drive --------------------------------------- */

static int write_file(const char *path, const void *data, uint32_t len) {
	FIL f;
	UINT n;
	if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return -1;
	FRESULT r = f_write(&f, data, len, &n);
	FRESULT c = f_close(&f);
	return (r == FR_OK && c == FR_OK && n == len) ? 0 : -1;
}

static int format(struct tb_sys *s) {
	MKFS_PARM p = { FM_FAT | FM_SFD, 1, 8, 128, 4096 };  /* FAT12, no partition table, 4 KB clusters aligned to erase sectors */
	FRESULT r = f_mkfs("", &p, s->sec, sizeof s->sec);
	if (r != FR_OK) return fail(s, "cannot make the drive", fres(r));
	if ((r = f_mount(&s->fs, "", 1)) != FR_OK) return fail(s, "cannot mount the new drive", fres(r));
	f_setlabel(LABEL);
	f_mkdir("apps");
	f_mkdir("data");
	if (write_file("CONFIG.TXT", tb_config_template, (uint32_t)strlen(tb_config_template)))
		return fail(s, "cannot write CONFIG.TXT", 0);
	tb_disk_flush(&s->disk);
	s->formatted = 1;
	return 0;
}

static void read_config(struct tb_sys *s) {
	tb_config_defaults(&s->cfg);
	s->config_crc = 0;
	FIL f;
	if (f_open(&f, "CONFIG.TXT", FA_READ) != FR_OK) return;
	UINT n = 0;
	char *buf = (char *)s->sec;
	f_read(&f, buf, sizeof s->sec, &n);
	f_close(&f);
	tb_config_parse(&s->cfg, buf, n);
	s->config_crc = tb_crc32(0, buf, n) | 1;   /* never 0: 0 means "no CONFIG.TXT" */
}

int tb_sys_init(struct tb_sys *s, const struct tb_layout *lay, const struct tb_flash *fl,
                const uint8_t *boot2) {
	uint32_t jedec = s->jedec;
	memset(s, 0, sizeof *s);
	s->jedec = jedec;
	s->lay = lay;
	s->fl = fl;
	s->boot2 = boot2;
	s->deflt = -1;
	tb_sys_disk_owner = s;
	tb_disk_init(&s->disk, fl, lay->drive_off, lay->drive_size);

	FRESULT r = f_mount(&s->fs, "", 1);
	if (r == FR_NO_FILESYSTEM) {
		if (format(s)) return -1;
	} else if (r != FR_OK) {
		return fail(s, "cannot mount the drive", fres(r));
	}
	s->mounted = 1;
	read_config(s);

	s->state_ok = tb_state_read(fl, lay->state_off, &s->st);
	/* the early entry starts the app at once if timeout is 0: it needs
	 * to know before CONFIG.TXT can be read */
	uint32_t flags = s->st.flags & ~TB_STATE_TIMEOUT0;
	if (s->cfg.timeout_s == 0) flags |= TB_STATE_TIMEOUT0;
	if (flags != s->st.flags) {
		s->st.flags = flags;
		if (tb_state_write(fl, lay->state_off, &s->st)) return fail(s, "cannot write the state", 0);
		s->state_ok = 1;
	}
	return 0;
}

/* ---- the apps ------------------------------------------------------------ */

static int app_cmp(const char *a, const char *b) {
	for (; *a && *b; a++, b++) {
		int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
		if (d) return d;
	}
	return (unsigned char)*a - (unsigned char)*b;
}

int tb_sys_scan(struct tb_sys *s) {
	s->napps = 0;
	s->deflt = -1;
	/* forget what FatFs had read: the computer may have changed the drive */
	f_mount(0, "", 0);
	FRESULT r = f_mount(&s->fs, "", 1);
	if (r != FR_OK) return fail(s, "cannot mount the drive", fres(r));
	read_config(s);

	DIR d;
	FILINFO fi;
	if ((r = f_opendir(&d, "apps")) != FR_OK) {
		if (r == FR_NO_PATH || r == FR_NO_FILE) { if (!s->shared) f_mkdir("apps"); return 0; }
		return fail(s, "cannot read apps/", fres(r));
	}
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
		if (fi.fname[0] == '.') continue;           /* macOS's ._ files and the like */
		if (!ext_is(fi.fname, "uf2") && !ext_is(fi.fname, "bin")) continue;
		if (strlen(fi.fname) >= sizeof s->apps[0].file) continue;
		if (s->napps == TB_MENU_MAX_APPS) break;
		/* sorted by name */
		int at = s->napps;
		while (at > 0 && app_cmp(s->apps[at - 1].file, fi.fname) > 0) {
			s->apps[at] = s->apps[at - 1];
			at--;
		}
		memset(&s->apps[at], 0, sizeof s->apps[at]);
		strcpy(s->apps[at].file, fi.fname);
		s->napps++;
	}
	f_closedir(&d);

	for (int i = 0; i < s->napps; i++) {
		struct tb_app *a = &s->apps[i];
		FIL f;
		struct tb_file tf;
		struct tb_image im;
		s->app_data[i].off = s->app_data[i].size = 0;
		if (open_image(s, a->file, &f, &tf, &im)) {
			stem(a->file, a->name, sizeof a->name);
			a->ok = 0;
			a->why = "cannot read the file";
			continue;
		}
		f_close(&f);
		if (im.name[0]) snprintf(a->name, sizeof a->name, "%s", im.name);
		else stem(a->file, a->name, sizeof a->name);
		snprintf(a->version, sizeof a->version, "%s", im.version);
		a->size = im.end;
		a->ok = im.ok;
		a->why = im.why;
		if (im.ndata) s->app_data[i] = im.data[0];
	}

	/* the default: set with the button or the menu, while CONFIG.TXT is
	 * as it was then; else CONFIG.TXT's; else the first that can run */
	int i = -1;
	if (s->state_ok && s->st.deflt[0] && s->st.config_crc == s->config_crc) {
		for (int k = 0; k < s->napps; k++) if (!app_cmp(s->apps[k].file, s->st.deflt)) i = k;
	}
	if (i < 0 && s->cfg.deflt[0]) {
		for (int k = 0; k < s->napps; k++) if (!app_cmp(s->apps[k].file, s->cfg.deflt)) i = k;
		if (i < 0) snprintf(s->err, sizeof s->err, "CONFIG.TXT: default %s is not in apps/", s->cfg.deflt);
	}
	if (i >= 0 && !s->apps[i].ok) i = -1;
	if (i < 0) for (int k = 0; k < s->napps && i < 0; k++) if (s->apps[k].ok) i = k;
	s->deflt = i;
	return 0;
}

int tb_sys_set_default(struct tb_sys *s, int i) {
	if (i < 0 || i >= s->napps) return -1;
	snprintf(s->st.deflt, sizeof s->st.deflt, "%s", s->apps[i].file);
	s->st.config_crc = s->config_crc;
	if (tb_state_write(s->fl, s->lay->state_off, &s->st)) return fail(s, "cannot write the state", 0);
	s->state_ok = 1;
	s->deflt = i;
	return 0;
}

/* ---- an app's own data (keep-data) --------------------------------------- */

static void data_path(const char *app, char *path, size_t max) {
	char st[64];
	stem(app, st, sizeof st);
	snprintf(path, max, "data/%s.bin", st);
}

/* save the active area's data area to data/APP.bin, unless it holds that already */
static int save_data(struct tb_sys *s, const char *app, uint32_t off, uint32_t size) {
	char path[80], tmp[84];
	data_path(app, path, sizeof path);
	uint32_t want = tb_flash_crc(s->fl, off, size, s->sec);
	FIL f;
	if (f_open(&f, path, FA_READ) == FR_OK) {
		int same = f_size(&f) == size && file_crc(s, &f) == want;
		f_close(&f);
		if (same) return 0;
	}
	f_mkdir("data");
	snprintf(tmp, sizeof tmp, "%s.new", path);    /* the old copy stays until the new one is whole */
	if (f_open(&f, tmp, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
		return fail(s, "cannot save the app's data", "cannot create the file");
	for (uint32_t p = 0; p < size; p += 4096) {
		UINT n;
		uint32_t len = size - p < 4096 ? size - p : 4096;
		if (s->fl->read(s->fl->ctx, off + p, s->sec, len) ||
		    f_write(&f, s->sec, len, &n) != FR_OK || n != len) {
			f_close(&f);
			f_unlink(tmp);
			return fail(s, "cannot save the app's data", "the drive is full");
		}
	}
	if (f_close(&f) != FR_OK) { f_unlink(tmp); return fail(s, "cannot save the app's data", 0); }
	f_unlink(path);
	if (f_rename(tmp, path) != FR_OK) return fail(s, "cannot save the app's data", "rename");
	return tb_disk_flush(&s->disk) ? fail(s, "cannot save the app's data", "flash") : 0;
}

static int erase_area(struct tb_sys *s, uint32_t off, uint32_t size) {
	for (uint32_t p = 0; p < size; p += 4096)
		if (s->fl->erase(s->fl->ctx, off + p)) return -1;
	return 0;
}

/* put data/APP.bin back into the data area: 1 done, 0 no saved data, -1 error */
static int restore_data(struct tb_sys *s, const char *app, uint32_t off, uint32_t size) {
	char path[80];
	data_path(app, path, sizeof path);
	FIL f;
	if (f_open(&f, path, FA_READ) != FR_OK) return 0;
	if (f_size(&f) != size) { f_close(&f); return 0; }
	for (uint32_t p = 0; p < size; p += 4096) {
		UINT n;
		if (f_read(&f, s->sec, 4096, &n) != FR_OK || n != 4096 || s->fl->erase(s->fl->ctx, off + p)) {
			f_close(&f);
			return -1;
		}
		for (uint32_t q = 0; q < 4096; q += 256) {
			int blank = 1;
			for (int k = 0; k < 256 && blank; k++) blank = s->sec[q + k] == 0xFF;
			if (!blank && s->fl->program(s->fl->ctx, off + p + q, s->sec + q, 256)) {
				f_close(&f);
				return -1;
			}
		}
	}
	f_close(&f);
	return 1;
}

/* ---- putting an app in the active area ----------------------------------- */

int tb_sys_prepare(struct tb_sys *s, int i) {
	if (i < 0 || i >= s->napps) return fail(s, "no such app", 0);
	if (s->shared) return fail(s, "the computer has the drive", 0);
	struct tb_app *a = &s->apps[i];
	FIL f;
	struct tb_file tf;
	struct tb_image im;
	if (tb_disk_flush(&s->disk)) return fail(s, "flash error", 0);
	if (open_image(s, a->file, &f, &tf, &im)) return fail(s, a->file, "cannot read the file");
	if (!im.ok) { f_close(&f); return fail(s, a->file, im.why); }
	uint32_t fcrc = file_crc(s, &f);

	/* already there, and whole? */
	if (s->state_ok && (s->st.flags & TB_STATE_ACTIVE) && !strcmp(s->st.app, a->file) &&
	    s->st.app_size == tf.size && s->st.app_crc == fcrc &&
	    tb_flash_crc(s->fl, 0, s->st.end, s->sec) == s->st.crc) {
		f_close(&f);
		return 0;
	}

	/* the app there now: keep its data */
	if (s->cfg.keep_data && s->state_ok && (s->st.flags & TB_STATE_ACTIVE) && s->st.data_size) {
		if (save_data(s, s->st.app, s->st.data_off, s->st.data_size)) { f_close(&f); return -1; }
	}

	/* from here until the state is written again, the active area is not an app */
	s->st.flags &= ~TB_STATE_ACTIVE;
	if (tb_state_write(s->fl, s->lay->state_off, &s->st)) { f_close(&f); return fail(s, "cannot write the state", 0); }
	s->state_ok = 1;

	struct tb_copied c;
	int r = tb_copy(&im, s->fl, s->boot2, s->sec, &c);
	f_close(&f);
	if (r) return fail(s, a->file, "copying it into the active area failed");

	struct tb_area d = im.ndata ? im.data[0] : (struct tb_area){ 0, 0 };
	if (d.size) {
		int got = s->cfg.keep_data ? restore_data(s, a->file, d.off, d.size) : 0;
		if (got < 0) return fail(s, a->file, "putting its data back failed");
		if (got == 0 && erase_area(s, d.off, d.size)) return fail(s, a->file, "erasing its data area failed");
	}

	snprintf(s->st.app, sizeof s->st.app, "%s", a->file);
	s->st.app_size = tf.size;
	s->st.app_crc = fcrc;
	s->st.end = c.end;
	s->st.crc = c.crc;
	s->st.crc0 = c.crc0;
	s->st.data_off = d.off;
	s->st.data_size = d.size;
	s->st.flags |= TB_STATE_ACTIVE;
	if (tb_state_write(s->fl, s->lay->state_off, &s->st)) return fail(s, "cannot write the state", 0);
	return 0;
}

/* ---- INFO.TXT ----------------------------------------------------------- */

static uint32_t free_kb(struct tb_sys *s) {
	(void)s;
	FATFS *fs;
	DWORD clusters;
	if (f_getfree("", &clusters, &fs) != FR_OK) return 0;
	return (uint32_t)(clusters * fs->csize * 512u / 1024u);
}

void tb_sys_header(struct tb_sys *s, char *out, uint32_t max) {
	snprintf(out, max, "Werkzeug Toolbelt %s    %s flash, %lu KB free on the drive",
	         TB_VERSION, s->lay->name, (unsigned long)free_kb(s));
}

void tb_sys_info(struct tb_sys *s, char *out, uint32_t max) {
	static const char *drive[] = { "menu", "always", "off" };
	size_t n = 0;
#define ADD(...) do { if (n < max) n += snprintf(out + n, max - n, __VA_ARGS__); } while (0)
	ADD("Werkzeug Toolbelt %s\r\n\r\n", TB_VERSION);
	ADD("flash         %s (JEDEC ID %06lX)\r\n", s->lay->name, (unsigned long)s->jedec);
	ADD("active area   %lu KB\r\n", (unsigned long)(s->lay->active / 1024));
	ADD("drive         %lu KB, %lu KB free\r\n", (unsigned long)(s->lay->drive_size / 1024),
	    (unsigned long)free_kb(s));
	if (s->state_ok && (s->st.flags & TB_STATE_ACTIVE)) {
		ADD("in the active area: %s, %lu KB", s->st.app, (unsigned long)(s->st.end / 1024));
		if (s->st.data_size)
			ADD(", its data at 0x%06lX, %lu KB", (unsigned long)s->st.data_off,
			    (unsigned long)(s->st.data_size / 1024));
		ADD("\r\n");
	} else {
		ADD("in the active area: no app\r\n");
	}
	ADD("default       %s\r\n", s->deflt >= 0 ? s->apps[s->deflt].file : "(none)");
	ADD("settings      timeout %lu s, drive %s, button %s, keep-data %s\r\n",
	    (unsigned long)s->cfg.timeout_s, drive[s->cfg.drive], s->cfg.button ? "on" : "off",
	    s->cfg.keep_data ? "on" : "off");
	if (s->cfg.bad_lines)
		ADD("CONFIG.TXT    %d line(s) not understood, the first: %s\r\n", s->cfg.bad_lines, s->cfg.first_bad);
	ADD("\r\napps/\r\n");
	if (!s->napps) ADD("  (none)\r\n");
	for (int i = 0; i < s->napps; i++) {
		const struct tb_app *a = &s->apps[i];
		if (a->ok) {
			ADD("  %-24s %s %s, %lu KB", a->file, a->name, a->version, (unsigned long)((a->size + 1023) / 1024));
			if (s->app_data[i].size)
				ADD(", data at 0x%06lX %lu KB", (unsigned long)s->app_data[i].off,
				    (unsigned long)(s->app_data[i].size / 1024));
			ADD("\r\n");
		} else {
			ADD("  %-24s cannot run: %s\r\n", a->file, a->why);
		}
	}
	if (s->err[0]) ADD("\r\nlast error: %s\r\n", s->err);
#undef ADD
}

int tb_sys_write_info(struct tb_sys *s) {
	static char text[2048], old[2048];
	if (s->shared) return 0;
	tb_sys_info(s, text, sizeof text);
	uint32_t len = (uint32_t)strlen(text);
	FIL f;
	if (f_open(&f, "INFO.TXT", FA_READ) == FR_OK) {
		UINT n = 0;
		f_read(&f, old, sizeof old, &n);
		f_close(&f);
		if (n == len && !memcmp(old, text, len)) return 0;
	}
	if (write_file("INFO.TXT", text, len)) return -1;
	return tb_disk_flush(&s->disk);
}
