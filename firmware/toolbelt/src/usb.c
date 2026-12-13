/*
 * Werkzeug Toolbelt: USB descriptors, the drive (MSC) and the serial port's
 * output (CDC).
 *
 * USB IDs: the pid.codes test VID:PID 1209:0001 for now, told apart by the
 * product string "Werkzeug Toolbelt", until a PID is assigned (README.md,
 * open questions).
 */

#include <string.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "tusb.h"
#include "tb_usb.h"

#define USB_VID     0x1209
#define USB_PID     0x0001
#define USB_BCD     0x0100

/* ---- descriptors --------------------------------------------------------- */

enum { ITF_CDC, ITF_CDC_DATA, ITF_MSC, ITF_TOTAL };
#define EP_CDC_NOTIF    0x81
#define EP_CDC_OUT      0x02
#define EP_CDC_IN       0x82
#define EP_MSC_OUT      0x03
#define EP_MSC_IN       0x83
#define CONFIG_LEN      (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_MSC_DESC_LEN)

static const tusb_desc_device_t device = {
	.bLength = sizeof(tusb_desc_device_t),
	.bDescriptorType = TUSB_DESC_DEVICE,
	.bcdUSB = 0x0200,
	.bDeviceClass = TUSB_CLASS_MISC,            /* composite with an IAD */
	.bDeviceSubClass = MISC_SUBCLASS_COMMON,
	.bDeviceProtocol = MISC_PROTOCOL_IAD,
	.bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
	.idVendor = USB_VID,
	.idProduct = USB_PID,
	.bcdDevice = USB_BCD,
	.iManufacturer = 1,
	.iProduct = 2,
	.iSerialNumber = 3,
	.bNumConfigurations = 1,
};

static const uint8_t config[] = {
	TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0, 250),
	TUD_CDC_DESCRIPTOR(ITF_CDC, 4, EP_CDC_NOTIF, 8, EP_CDC_OUT, EP_CDC_IN, 64),
	TUD_MSC_DESCRIPTOR(ITF_MSC, 5, EP_MSC_OUT, EP_MSC_IN, 64),
};

const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&device; }
const uint8_t *tud_descriptor_configuration_cb(uint8_t index) { (void)index; return config; }

static const char *const strings[] = {
	0, "Machdyne", "Werkzeug Toolbelt", 0 /* serial */, "Werkzeug Toolbelt menu", "Werkzeug Toolbelt drive",
};

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
	(void)langid;
	static uint16_t d[33];
	char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
	const char *s;
	int n;
	if (index == 0) {
		d[1] = 0x0409;
		n = 1;
	} else {
		if (index >= sizeof strings / sizeof strings[0]) return 0;
		if (index == 3) {
			pico_get_unique_board_id_string(serial, sizeof serial);
			s = serial;
		} else {
			s = strings[index];
		}
		for (n = 0; s[n] && n < 32; n++) d[1 + n] = (uint8_t)s[n];
	}
	d[0] = (uint16_t)(TUSB_DESC_STRING << 8 | (2 * n + 2));
	return d;
}

/* ---- the drive ----------------------------------------------------------- */

static struct tb_disk *disk;
static volatile int present, attention, ejected;
static volatile uint32_t writes, last_write_ms;

void tb_usb_set_disk(struct tb_disk *d) { disk = d; }

void tb_usb_medium(int p) {
	if (p && !present) attention = 1;   /* tell the computer: a medium came in */
	present = p;
	if (p) ejected = 0;
}

int tb_usb_medium_present(void) { return present; }
uint32_t tb_usb_writes(void) { return writes; }
uint32_t tb_usb_last_write_ms(void) { return last_write_ms; }
int tb_usb_ejected(void) { return ejected; }

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4]) {
	(void)lun;
	memcpy(vendor_id, "Machdyne", 8);
	memcpy(product_id, "Werkzeug Toolbel", 16);
	memcpy(product_rev, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
	if (!present || !disk || ejected) {
		tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);      /* medium not present */
		return false;
	}
	if (attention) {
		attention = 0;
		tud_msc_set_sense(lun, SCSI_SENSE_UNIT_ATTENTION, 0x28, 0x00); /* medium may have changed */
		return false;
	}
	return true;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) {
	(void)lun;
	*block_count = disk && present ? tb_disk_sectors(disk) : 0;
	*block_size = TB_DISK_SS;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) {
	(void)lun; (void)power_condition;
	if (load_eject && !start) ejected = 1;     /* ejected on the computer */
	return true;
}

bool tud_msc_is_writable_cb(uint8_t lun) { (void)lun; return true; }

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
	(void)lun;
	if (!present || !disk || offset || bufsize % TB_DISK_SS) return -1;
	return tb_disk_read(disk, lba, buffer, bufsize / TB_DISK_SS) ? -1 : (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
	(void)lun;
	if (!present || !disk || offset || bufsize % TB_DISK_SS) return -1;
	if (tb_disk_write(disk, lba, buffer, bufsize / TB_DISK_SS)) return -1;
	writes++;
	last_write_ms = to_ms_since_boot(get_absolute_time());
	return (int32_t)bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, const uint8_t scsi_cmd[16], void *buffer, uint16_t bufsize) {
	(void)buffer; (void)bufsize;
	switch (scsi_cmd[0]) {
	case SCSI_CMD_PREVENT_ALLOW_MEDIUM_REMOVAL:
		return 0;
	default:
		tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00); /* invalid command */
		return -1;
	}
}

/* ---- the serial port ------------------------------------------------------ */

void tb_usb_print(const char *s) {
	if (!tud_cdc_connected()) return;
	uint32_t len = (uint32_t)strlen(s);
	absolute_time_t until = make_timeout_time_ms(200);
	while (len) {
		uint32_t n = tud_cdc_write(s, len);
		s += n;
		len -= n;
		if (len) {
			tud_cdc_write_flush();
			tud_task();
			if (time_reached(until)) return;    /* the terminal stopped reading */
		}
	}
	tud_cdc_write_flush();
}
