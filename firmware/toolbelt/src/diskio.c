/*
 * Werkzeug Toolbelt: FatFs's disk functions, on the drive's block layer
 * (tb_disk.c), shared with the computer's USB access.
 */

#include "ff.h"
#include "diskio.h"
#include "tb_sys.h"

struct tb_sys *tb_sys_disk_owner;

DSTATUS disk_status(BYTE pdrv) { return pdrv || !tb_sys_disk_owner ? STA_NOINIT : 0; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
	if (disk_status(pdrv)) return RES_NOTRDY;
	return tb_disk_read(&tb_sys_disk_owner->disk, sector, buff, count) ? RES_ERROR : RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
	if (disk_status(pdrv)) return RES_NOTRDY;
	return tb_disk_write(&tb_sys_disk_owner->disk, sector, buff, count) ? RES_ERROR : RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
	if (disk_status(pdrv)) return RES_NOTRDY;
	struct tb_disk *d = &tb_sys_disk_owner->disk;
	switch (cmd) {
	case CTRL_SYNC: return tb_disk_flush(d) ? RES_ERROR : RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = tb_disk_sectors(d); return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = TB_DISK_SS; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 4096 / TB_DISK_SS; return RES_OK;
	default: return RES_PARERR;
	}
}
