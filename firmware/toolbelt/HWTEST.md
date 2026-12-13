# Werkzeug Toolbelt: bench tests

What the computer and emulator tests cannot show (README.md, Tests). Run on a
4 MB board (V3C) and, if one is at hand, a 1 MB board. Record the results at
the end, with the date, the board revision and the flash chip (`i` in the menu
shows its JEDEC ID).

You need: `toolbelt.uf2`, DirtyJTAG, Müsli and MicroPython from `firmware/`,
atio built from its source, a terminal (`minicom -D /dev/ttyACM0`), and for T3
openFPGALoader with an FPGA board, ldprog with an MMOD.

| # | Test | Expected |
|---|---|---|
| T1 | **Install.** Hold BOOT, press RESET, drop `toolbelt.uf2` on RPI-RP2. | Red LED, then green and red blink 3 times, the board restarts. A serial port appears; in it, the menu with "no apps". The WERKZEUG drive appears, with `CONFIG.TXT`, `INFO.TXT`, `apps/`, `data/`. `i`: flash 4 MB (or 1 MB), the JEDEC ID. |
| T2 | **The drive** on Linux, macOS and Windows. Copy the four UF2s into `apps/`, eject, `r`. | The drive mounts without complaint (no "repair"); `r` lists DirtyJTAG, dev_musli, MicroPython (4 MB only) and atio by name. On a 1 MB board, MicroPython: "larger than the active area". |
| T3 | **Each app.** Start each from the menu (`1`, `2`, ...). Time from Enter to the app's USB device appearing. | DirtyJTAG: `openFPGALoader --detect -c dirtyJtag` finds the FPGA. Müsli: `ldprog -w -d dump.bin 0 1000` reads an MMOD. MicroPython: its REPL. atio: answers `AT`. The time, for each (about 0.2 s plus enumeration for the small ones, about 2 s for MicroPython). |
| T4 | **MicroPython's files.** In MicroPython: `open('t.txt','w').write('x')`. Reset into the menu, start DirtyJTAG, back to the menu, start MicroPython. | `t.txt` is still there (`data/micropython.bin` on the drive while it was away). MicroPython's own flash writes work at all (they go through Toolbelt's boot2). |
| T5 | **The countdown.** Unplug, plug in, open the terminal 3 s later. Press a key during a countdown. | The menu is drawn when the terminal opens, with the whole countdown. A key stops it; the drive appears. |
| T6 | **The BOOT button** during the menu: short presses, then a 2 s hold. | Each short press: green blinks the next app's number, the countdown starts again, that app starts after it. A hold: that app starts and is the default (`*`) after the next reset. The button is never seen pressed when it is not (watch for apps starting by themselves). |
| T7 | **RESET twice quickly**, from a running app, with `timeout = 8` and with `timeout = 0`. | The menu, held open (no countdown). With `timeout = 0`, a single reset starts the app at once (about 0.3 s later, the window for the second press). |
| T8 | **`b`** in the menu. | RPI-RP2 appears. Dropping nothing and pressing RESET: back to Toolbelt. |
| T9 | **An update.** With apps installed and one active, drop `toolbelt.uf2` on RPI-RP2 again. | The apps, `CONFIG.TXT`, `data/` and the default are kept. The active app is copied again before it starts (its first sector was overwritten). |
| T10 | **A power cut while copying.** Start MicroPython (the longest copy) and unplug within a second. Plug in again. | The menu (the state says no app is in the active area), and MicroPython starts normally when chosen. If the cut hit sector 0's erase, the board comes up as RPI-RP2 instead: drop `toolbelt.uf2`, everything else is kept. |
| T11 | **Refusals.** Drop BASIC's stock `werkzeug.uf2` and an RP2350 UF2 into `apps/`, `r`. | Listed with "Machdyne BASIC without Toolbelt support" and "no RP2040 code in it"; neither can be started. |
| T12 | **`drive = always`** and **`drive = off`** in `CONFIG.TXT`. | always: the drive is there during the countdown too. off: never. |
| T13 | **The wrong build.** On a 4 MB board, drop `toolbelt_1m.uf2` (from the build) on RPI-RP2. | Red LED; the menu says this Toolbelt is for 1 MB and to use `toolbelt.uf2`; nothing is written. (Then reinstall with `toolbelt.uf2`.) |

## Results

(none yet)
