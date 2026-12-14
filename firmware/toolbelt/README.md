# Werkzeug Toolbelt

**Status: version 1.0, built, not yet run on a board (2026-12).** Tested on a
computer (4,135 checks with Werkzeug's own firmwares as apps; the drive checked
with Linux's `fsck.fat` and mtools) and end to end in an RP2040 emulator, on
4 MB and 1 MB chips (see Tests). Bench tests on real boards:
[HWTEST.md](HWTEST.md). A built `toolbelt.uf2` is in `firmware/`.

Werkzeug runs one firmware at a time: DirtyJTAG for openFPGALoader, Müsli for
ldprog, MicroPython, atio. Switching used to mean holding BOOT, pressing RESET
and dropping another UF2. Werkzeug Toolbelt keeps them all on the board, as
files on a USB drive, and starts the one you choose:

```
Werkzeug Toolbelt 1.0    4 MB flash, 2808 KB free on the drive
*  1  dirtyJtag                    dirtyJtag.uf2           29 KB
   2  dev_musli                    musli.uf2               27 KB
   3  MicroPython                  micropython.uf2        324 KB
starting dirtyJtag in 8 s  (any key stops; h: help)
```

Apps are the `.uf2` files their projects publish, unchanged.

## Using it

1. **Install it once:** hold BOOT, press RESET, and drop `toolbelt.uf2` (in
   `firmware/`, or from the build) onto
   the drive that appears (RPI-RP2). The board restarts into Toolbelt. One file
   for every Werkzeug, 1 MB or 4 MB of flash.
2. **Add apps:** open the menu (below), and a drive named WERKZEUG appears.
   Copy `.uf2` files into its `apps/` folder, eject it, and type `r` in the
   menu (or press RESET).
3. **Start one:** after a reset the menu shows for 8 seconds, then starts the
   default app. Or choose one first, from the serial port or with the BOOT
   button.

**The menu** is on the USB serial port (`minicom -D /dev/ttyACM0`, or any
terminal). It takes lines, ended by Enter, so a script can use it too:

| | |
|---|---|
| Enter | start the app shown (`*`: the default) |
| `3` | start app 3 |
| `start NAME` | start an app by file name (with or without `.uf2`) or program name |
| `d 3`, `d NAME` | make it the default |
| `l` | the list again |
| `r` | read `apps/` again (after copying files) |
| `i` | information: flash, drive, the app in the active area, the settings |
| `b` | the RP2040's own bootloader (its RPI-RP2 drive) |
| `h` | help |

Any key stops the countdown. When a terminal opens the port, the menu is drawn
and the countdown starts again from the beginning, so a terminal that takes a
few seconds to connect still sees it. From a script:
`printf 'start musli\r' > /dev/ttyACM0`.

**The BOOT button** (Werkzeug V3 and later), during the menu:

| | |
|---|---|
| short press | the next app; the green LED blinks its number; the countdown starts again |
| held 2 s | start the app shown, and make it the default |
| RESET twice quickly | the menu, held open (also with `timeout = 0`) |
| BOOT held while pressing RESET | the RP2040's own bootloader, as always |

LEDs: green on in the menu; red while an app is being copied; red steady: this
Toolbelt does not fit the board's flash (install `toolbelt.uf2`).

## The drive

```
WERKZEUG/
  CONFIG.TXT    settings
  INFO.TXT      version, flash, drive, the apps found and why any cannot run, the last error
  apps/         one .uf2 (or .bin) per app; the menu lists what is here, by name
  data/         apps' own data, kept by Toolbelt (see Apps and flash)
```

`CONFIG.TXT` (made with comments on a new drive):

```
timeout = 8            # seconds the menu shows; 0: start the default at once
default = dirtyJtag.uf2
drive = menu           # menu: the drive appears only while the menu is held open
                       # always: also during the countdown; off: never
button = on            # the BOOT button picks apps
keep-data = on         # save and restore apps' own flash data
data.someapp.uf2 = 0x0C0000 256K   # an app's data area, if its image does not declare it
```

A default chosen in the menu or with the button is kept by Toolbelt (not
written into `CONFIG.TXT`) until `CONFIG.TXT` is changed; then its `default`
counts again.

**Why FAT, and FAT12.** A USB drive hands the computer raw sectors; the
computer's own filesystem driver makes sense of them. Every system reads and
writes FAT, none littlefs. FAT32 needs volumes of about 32 MB or more, so this
is FAT12 (no partition table, 4 KB clusters aligned to the flash's erase
sectors, label WERKZEUG). To the user it is the same: a drive to drop files on.

**Rules that keep it whole:**

- One writer at a time: while the computer has the drive, Toolbelt writes
  nothing to it. Before an app starts, the drive is reported removed (like a
  card pulled from a reader), so the computer lets go of it first.
- A write from the computer stops the countdown, so a copy is never cut off.
  Eject the drive before starting an app, as with any USB stick.
- With `drive = menu`, the drive shows "no medium" during the countdown and
  appears when the menu is held open. Otherwise every reset would mount it for
  seconds and pull it away (and macOS would warn about a disk not ejected
  properly each time).
- The computer writes 512-byte sectors, the flash erases 4 KB: writes are
  collected per erase sector in RAM and written once, and a sector written
  with what it already holds is not erased again.

## How it works

RP2040 code runs straight from flash, at the address it was built for (the
start of flash), and a UF2 does not say where its addresses are, so an image
cannot be moved. Toolbelt runs every app where it was built to run, and keeps
the apps as files:

- **The active area**, at the start of flash, holds a copy of one app, exactly
  as built, except its first 256 bytes: the flash set-up code (boot2) the chip
  runs first. Toolbelt's boot2 is the Pico SDK's `boot2_w25q080` (what every
  Werkzeug image uses), built unchanged except that it jumps to Toolbelt at the
  top of the flash instead of into the app (`boot2/`). Called as a function by
  an app's flash routines, it returns, as the SDK's does.
- **The early entry** (`src/tb_early.c`) runs before Toolbelt's C runtime. If
  the app is to start straight away (the menu chose it and restarted, or
  `timeout = 0`), it jumps into the app's vector table exactly as the original
  boot2 would: the app finds the chip untouched. Otherwise it enters Toolbelt
  and the menu.
- **Starting another app** copies its file into the active area (about 0.2 s
  for DirtyJTAG, 2 s for MicroPython; to measure), with Toolbelt's boot2 in its
  first 256 bytes, then restarts the chip into it. Sector 0 is written last,
  so the board cannot boot for only one erase and one write. Starting the same
  app as last time writes nothing. Flash takes about 100,000 erases per sector.
- **The active area is a cache** of a file on the drive: Toolbelt records which
  file it holds (name, size, CRC) and checks it before starting; if anything
  damaged it, or the file changed, it copies it again.

**Flash layout** (`src/tb_layout.h`):

| | 4 MB (V3C) | 1 MB (early Werkzeugs) |
|---|---|---|
| active area | 0x000000, 1 MB | 0x000000, 256 KB |
| the drive | 0x100000, 2.87 MB | 0x040000, 640 KB |
| Toolbelt (77 KB used) | 0x3E0000, 124 KB | 0x0E0000, 124 KB |
| Toolbelt's state | 0x3FF000, 4 KB | 0x0FF000, 4 KB |

Toolbelt reads the flash chip's JEDEC ID at every start and runs only on the
size it was built for. It never erases or writes its own area.

## Apps and flash

| App | as published | its own flash data | 4 MB | 1 MB |
|---|---|---|---|---|
| DirtyJTAG (`dirtyJtag`, `_alt`, `_orig`) | `firmware/*.uf2` | none | yes | yes |
| Müsli (`dev_musli`, for ldprog) | `firmware/musli.uf2` | none | yes | yes |
| atio, test_gpio, test_usb_host | source only: build unchanged | none | yes | yes |
| MicroPython | `firmware/micropython.uf2` | littlefs at 0x0A0000, 384 KB (declared in its image) | yes | no: it fills a 1 MB board alone |
| Machdyne BASIC (with Toolbelt support, 2026-12) | built from machdyne/basic `targets/werkzeug` | its files at 0x020000, 896 KB (declared in its image); the 1 MB build (`-DWZ_FLASH_1MB=ON`): 128 KB | yes | the 1 MB build |
| Machdyne BASIC before Toolbelt support | older `werkzeug.uf2` | its files in the upper half of the flash: where the drive is | refused (below) | refused |

What Toolbelt checks before it lists an app as runnable: an RP2040 image, built
for the start of flash, with the Pico SDK's standard boot2 (by its checksum and
its jump), a start-up table after it, smaller than the active area, and any data
area it declares (Pico SDK binary info, any tag; MicroPython uses its own) inside
the active area and after its code. `INFO.TXT` and the menu say why not.

**Apps with their own data** (MicroPython's files): with `keep-data`, Toolbelt
saves the data area to `data/APP.bin` when another app is started (only if it
changed; through a temporary file, so a failed save keeps the old copy) and puts
it back when the app returns. With no saved copy the area starts erased.

**Machdyne BASIC** before Toolbelt support kept its files in the upper half of
the flash without declaring them, which is where the drive and Toolbelt are.
Toolbelt refuses such an image (recognised by its program name, `werkzeug`, with
no data area declared). BASIC now keeps its files right after its code, inside
the active area, and declares them (`bi_decl(bi_block_device(...))`, as
MicroPython does; machdyne/basic `docs/targets.md`), so Toolbelt runs it and,
with `keep-data`, keeps its files. The same image runs without Toolbelt; there
it also finds files an older build left in the upper half.

**For apps that want to return to the menu**: write `0x544D4E55` to watchdog
scratch register 0 and its complement to register 1, then reset through the
watchdog: Toolbelt shows the menu, held open.

## Building

```
export PICO_SDK_PATH=/path/to/pico-sdk     # 2.1.0
mkdir build && cd build
cmake .. && make
```

`build/toolbelt.uf2` is the installer. `toolbelt_4m.*` and `toolbelt_1m.*` are
Toolbelt itself, linked at the top of each layout's flash.
`toolbelt_4m.uf2` alone updates Toolbelt on a 4 MB board that has it already
(the RP2040's drive writes only its blocks).

`PICO_FLASH_SIZE_BYTES` is set to 4 MB for the whole build: the SDK's
Werkzeug board file says 1 MB, and the SDK's flash routines stop (hard_assert)
at any write beyond it, which would have stopped the installer and the drive
on every 4 MB board. The emulator test found this.

Third-party code: FatFs R0.16 by ChaN (`fatfs/`, its license in
`fatfs/LICENSE.txt`; `ffconf.h` changed as its first line says), the Pico SDK
(boot2, linker script: BSD-3-Clause), TinyUSB (through the SDK).

## Tests

```
make -C test            # host: 4,135 checks, no board, no SDK
test/emu/run.sh         # the emulator: the firmware itself, end to end (after the build)
```

`test/tb_test.c` runs the core on a simulated NOR flash, which fails any write
to flash that was not erased first and counts erases per sector, with
Werkzeug's own UF2s from `firmware/` as the apps: reading UF2 and `.bin`,
program names and data areas from binary info, the refusals (other chips,
another start address, non-standard boot2, no start-up table, too large, data
outside the active area or over the code, stock BASIC), copying into the active
area (also with the UF2's blocks shuffled, and with the flash failing halfway),
the drive's sector cache against a model, FAT12 on both layouts, scanning
`apps/` (macOS's `._` files skipped), switching apps, keeping MicroPython's data
across a switch, the state, `CONFIG.TXT`, the boot decision, and the menu.

`test/mkimage` makes a flash image with a drive and files on it, as Toolbelt
makes it: checked with `fsck.fat` and read back with mtools, and used for the
emulator.

`test/emu/` runs the built firmware in [rp2040js](https://github.com/wokwi/rp2040js)
(fetched at a fixed commit by `run.sh`) with the real boot ROM's flash routines,
a Winbond-like flash model (JEDEC ID, write enable, status, erase, page program,
unique ID, chip select through IO_QSPI as the ROM and the SDK drive it), restarts
through the watchdog that keep the flash, RESET that keeps the RAM, the BOOT
button, and a USB serial terminal. 46 checks, on a 4 MB and a 1 MB chip: the
installer writes Toolbelt and its boot2 and restarts; Toolbelt comes up through
its boot2 and early entry, mounts the drive and shows the menu over USB; a key
stops the countdown; `i`; starting Müsli copies it byte for byte and restarts
into it; after a reset the countdown starts the default; with `timeout = 0` the
early entry starts the app itself and nothing is written; RESET twice holds the
menu open; the app already there is not copied again; the button's short press
and 2 s hold. Not covered there: the USB drive (the emulator has no USB storage
host), MicroPython's own flash writes, real timing.

## Source

| | |
|---|---|
| `src/tb_layout.h` | the two flash layouts |
| `src/tb_image.c` | reading an app's `.uf2` or `.bin`, its binary info, the checks |
| `src/tb_copy.c` | copying an image into the active area |
| `src/tb_disk.c` | the drive's 512-byte sectors on flash, with the 4 KB write cache |
| `src/tb_sys.c`, `diskio.c` | the drive on FatFs: making it, `CONFIG.TXT`, `apps/`, switching, keep-data, `INFO.TXT` |
| `src/tb_state.c` | Toolbelt's state sector |
| `src/tb_config.c` | `CONFIG.TXT` |
| `src/tb_menu.c` | the menu as a state machine |
| `src/tb_boot.c`, `tb_early.c` | the decision at a reset, and the entry before the C runtime |
| `src/main.c`, `usb.c`, `tb_flash_rp2040.c` | the firmware: the loop, LEDs, BOOT button, USB serial and drive, flash |
| `boot2/` | Toolbelt's boot2 (the SDK's, with another jump) |
| `installer/` | `toolbelt.uf2` |

## Not yet

- **Run on a board** ([HWTEST.md](HWTEST.md)): the USB drive on Windows, macOS
  and Linux, each app, MicroPython's files, the button and RESET on real
  hardware, copy times, power cuts.
- **Write protection** through the flash chip's status register (the proposal's
  guard against an app writing over the drive): needs each revision's flash
  chip. Until then, Toolbelt relies on refusing images that declare data
  outside the active area.
- **USB IDs:** the pid.codes test VID:PID 1209:0001 with the product string
  "Werkzeug Toolbelt", until a PID is assigned.
- **MicroPython's `/drive`** (mounting the Toolbelt drive from MicroPython,
  through a small Python block device): not shipped yet.
- **A Toolbelt library for apps** (the drive from an app, settings, "restart
  into app NAME"): later, if an app wants it.
- **A factory image** (the installer with apps inside).
- **Only the first data area** an app declares is kept.
