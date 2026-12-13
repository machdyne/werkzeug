/*
 * Werkzeug Toolbelt: CONFIG.TXT (README.md, section 4).
 *
 *   timeout = 8            # seconds the menu shows; 0: start at once
 *   default = dirtyJtag.uf2
 *   drive = menu           # menu | always | off
 *   button = on
 *   keep-data = on
 *   data.someapp.uf2 = 0x0C0000 256K   # an app's data area, if its image does not say
 *
 * One setting per line, `#` starts a comment, spaces around `=` are
 * optional, names are not case sensitive. Lines it does not understand are
 * counted and the first one kept, for INFO.TXT.
 */

#ifndef TB_CONFIG_H
#define TB_CONFIG_H

#include <stdint.h>
#include "tb_image.h"

enum tb_drive { TB_DRIVE_MENU, TB_DRIVE_ALWAYS, TB_DRIVE_OFF };

#define TB_CONFIG_DATA_MAX 8

struct tb_config {
	uint32_t timeout_s;
	char deflt[64];
	enum tb_drive drive;
	int button;
	int keep_data;
	struct { char app[64]; struct tb_area area; } data[TB_CONFIG_DATA_MAX];
	int ndata;
	int bad_lines;
	char first_bad[48];
};

#define TB_CONFIG_DEFAULT_TIMEOUT 8

void tb_config_defaults(struct tb_config *c);
/* parse a CONFIG.TXT's text (need not be NUL-terminated) */
void tb_config_parse(struct tb_config *c, const char *text, uint32_t len);
/* the data area set for an app's file name, or 0 */
const struct tb_area *tb_config_data(const struct tb_config *c, const char *app);

/* the CONFIG.TXT written to a new drive */
extern const char tb_config_template[];

#endif
