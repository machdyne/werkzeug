/*
 * Werkzeug Toolbelt: its state (tb_state.h).
 */

#include <string.h>
#include "tb_state.h"
#include "tb_crc.h"

_Static_assert(sizeof(struct tb_state) == 256, "the state is one flash page");

int tb_state_valid(const struct tb_state *s) {
	return s->magic == TB_STATE_MAGIC &&
	       tb_crc32(0, s, sizeof *s - 4) == s->crc_self;
}

int tb_state_read(const struct tb_flash *fl, uint32_t off, struct tb_state *s) {
	if (fl->read(fl->ctx, off, s, sizeof *s) == 0 && tb_state_valid(s)) {
		s->app[sizeof s->app - 1] = 0;
		s->deflt[sizeof s->deflt - 1] = 0;
		return 1;
	}
	memset(s, 0, sizeof *s);
	return 0;
}

int tb_state_write(const struct tb_flash *fl, uint32_t off, struct tb_state *s) {
	s->magic = TB_STATE_MAGIC;
	s->seq++;
	s->crc_self = tb_crc32(0, s, sizeof *s - 4);
	if (fl->erase(fl->ctx, off) || fl->program(fl->ctx, off, s, sizeof *s)) return -1;
	struct tb_state back;
	if (fl->read(fl->ctx, off, &back, sizeof back)) return -1;
	return memcmp(&back, s, sizeof back) ? -1 : 0;
}
