// Werkzeug Toolbelt: the emulator scenario.
//   1. A board with a drive (made by test/mkimage) and toolbelt.uf2 dropped on
//      the RP2040's drive: the installer runs, writes Toolbelt, restarts.
//   2. Toolbelt's menu over USB serial: the apps, info.
//   3. "2": Müsli is copied into the active area, the board restarts into it.
//   4. Reset: the menu again, countdown, the default (DirtyJTAG) starts.
//   5. timeout = 0 (CONFIG.TXT): a reset starts the app at once.
import fs from 'fs';
import { Board, loadUF2 } from './tb-emu.js';

const B = process.env.TB_BUILD!;
const FW = process.env.TB_FW!;
let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }

const b = new Board();
b.flash.set(fs.readFileSync(process.env.TB_IMAGE!));     // the drive (and erased flash)
loadUF2(`${B}/toolbelt.uf2`, b.flash);                   // the installer at the start
const tbOff = Number(process.env.TB_OFF);
b.start();

// 1. the installer: it restarts into Toolbelt
b.run(3000, () => b.boots >= 2);
check(b.boots === 2, 'installer ran and restarted the board');
const f = b.saveFlash();
const tb = fs.readFileSync(`${B}/toolbelt_${process.env.TB_LAYOUT}.bin`);
check(Buffer.from(f.subarray(tbOff, tbOff + tb.length)).equals(tb), 'Toolbelt written at the top of the flash');
const b2 = Buffer.from(f.subarray(0, 256));
check(b2.indexOf(Buffer.from([tbOff & 0xff, (tbOff >> 8) & 0xff, (tbOff >> 16) & 0xff, 0x10])) >= 0,
      'Toolbelt\'s flash set-up code at the start, jumping to Toolbelt');

// 2. the menu
b.run(4000, () => b.connected && b.out.includes('dirtyJtag.uf2'));
check(b.connected, 'USB serial port came up');
check(b.out.includes('Werkzeug Toolbelt'), 'menu header shown');
check(b.out.includes('DirtyJTAG') || b.out.includes('dirtyJtag'), 'DirtyJTAG listed');
check(b.out.includes('musli.uf2'), 'Müsli listed');
b.type('x');              // stops the countdown
b.run(300);
check(b.out.includes('countdown stopped'), 'a key stops the countdown');
b.type('\bi\r');
b.run(2000, () => b.out.includes('settings'));
check(b.out.includes('settings') && b.out.includes('in the active area: no app'), 'info: no app in the active area yet');
const pcMenu = b.pc;
check(pcMenu >= 0x10000000 + tbOff && pcMenu < 0x10000000 + tbOff + 0x20000 || pcMenu >= 0x20000000, 'running Toolbelt');

// 3. start app 2 (musli.uf2, sorted: dirtyJtag.uf2, musli.uf2)
b.out = '';
b.type('2\r');
b.run(8000, () => b.boots >= 3);
check(b.out.includes('starting dev_musli'), 'menu: starting Müsli');
check(b.boots === 3, 'restarted after copying');
b.run(1500);
const musli = fs.readFileSync(`${FW}/musli.uf2`);
const fl = b.saveFlash();
let same = true;
for (let i = 512; i + 512 <= musli.length; i += 512) {
  const a = musli.readUInt32LE(i + 12) - 0x10000000, n = musli.readUInt32LE(i + 16);
  if (!Buffer.from(fl.subarray(a, a + n)).equals(musli.subarray(i + 32, i + 32 + n))) { same = false; break; }
}
check(same, 'Müsli in the active area, byte for byte (after the set-up code)');
check(b.pc >= 0x10000100 && b.pc < 0x10007000 || (b.pc >= 0x20000000 && b.pc < 0x20042000), `Müsli running (pc ${b.pc.toString(16)})`);
check(!b.out.includes('Werkzeug Toolbelt'), 'no menu: the app runs');

// 4. a reset (RUN pin): the menu, its countdown, then the default
b.saveFlash();
b.scratch.fill(0);
b.out = '';
b.start();
b.run(6000, () => b.out.includes('starting DirtyJTAG') || b.out.includes('starting dirtyJtag'));
check(/starting [dD]irty[jJ][tT][aA][gG]/.test(b.out), 'after a reset: countdown, then the default app');
b.run(8000, () => b.boots >= 5);
b.run(1500);
check(b.pc >= 0x10000100 && b.pc < 0x10008000 || (b.pc >= 0x20000000 && b.pc < 0x20042000), `DirtyJTAG running (pc ${b.pc.toString(16)})`);

check(!b.out.includes('button:'), 'the BOOT button never fired (it is not pressed)');
console.log(fails ? `${fails} FAILED` : 'emulator scenario: all passed');
process.exit(fails ? 1 : 0);
