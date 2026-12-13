/*
 * Werkzeug Toolbelt: at a reset, the app or the menu (tb_boot.h).
 * Runs in the early entry: no library calls, no initialised data.
 */

#include "tb_boot.h"

enum tb_boot tb_boot_decide(const struct tb_boot_in *in) {
	int start = in->scratch0 == TB_REQ_START && in->scratch1 == ~TB_REQ_START;
	int menu = in->scratch0 == TB_REQ_MENU && in->scratch1 == ~TB_REQ_MENU;
	if (menu || in->double_reset) return TB_BOOT_MENU_HELD;
	const struct tb_state *s = in->st;
	int app_ok = tb_state_valid(s) && (s->flags & TB_STATE_ACTIVE) && s->crc0 == in->crc0;
	if (!app_ok) return TB_BOOT_MENU;   /* the menu copies the app again */
	if (start || (s->flags & TB_STATE_TIMEOUT0)) return TB_BOOT_APP;
	return TB_BOOT_MENU;
}
