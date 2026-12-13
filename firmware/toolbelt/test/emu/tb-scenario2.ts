// Werkzeug Toolbelt in the emulator, part 2: timeout = 0 (the early entry
// starts the app itself), RESET twice (the menu, held open), the same app
// again (nothing copied). FLASH_MB selects the chip (4 or 1).
import fs from 'fs';
import { Board, loadUF2 } from './tb-emu.js';
const B = process.env.TB_BUILD!;
let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }
const tbOff = Number(process.env.TB_OFF);
const inApp = (b: Board) => (b.pc >= 0x10000100 && b.pc < 0x10010000) || (b.pc >= 0x20000000 && b.pc < 0x20042000);

const b = new Board();
b.flash.set(fs.readFileSync(process.env.TB_IMAGE!));
loadUF2(`${B}/toolbelt.uf2`, b.flash);
b.start();
b.run(3000, () => b.boots >= 2);
check(b.boots === 2, `installer: restarted into Toolbelt (${process.env.FLASH_MB} MB)`);
const tb = fs.readFileSync(`${B}/toolbelt_${process.env.TB_LAYOUT}.bin`);
check(Buffer.from(b.saveFlash().subarray(tbOff, tbOff + tb.length)).equals(tb), `the ${process.env.TB_LAYOUT} Toolbelt at 0x${tbOff.toString(16)}`);

// timeout = 0: no app yet, so the menu copies the default at once and restarts
b.run(8000, () => b.boots >= 3);
check(b.boots === 3, 'timeout 0: the default copied and started without waiting');
b.run(1000);
check(inApp(b), `the app runs (pc ${b.pc.toString(16)})`);

// a reset: the early entry starts the app itself, no menu, nothing written
const erases = b.chip.erases;
b.out = '';
b.resetPin();
b.run(1500);
check(inApp(b) && b.chip.erases === 0, `after a reset: straight into the app, nothing written (pc ${b.pc.toString(16)})`);
check(!b.out.includes('Werkzeug Toolbelt'), 'no menu');

// RESET twice quickly: the first reset's window (about 0.3 s at boot speed)
b.resetPin();
b.run(2);
b.out = '';
b.resetPin();
b.run(4000, () => b.out.includes('Werkzeug Toolbelt') && b.out.includes('> '));
check(b.out.includes('Werkzeug Toolbelt'), 'RESET twice: the menu');
check(!b.out.includes('starting'), 'held open: no countdown');
b.run(3000);
const tbRange = b.pc >= 0x10000000 + tbOff && b.pc < 0x10000000 + tbOff + 0x20000;
check(!b.out.includes('starting') && b.boots === 6 && (tbRange || b.pc >= 0x20000000),
      `still in the menu after 3 s (pc ${b.pc.toString(16)}, no restart)`);
// start the app that is already there: nothing copied
const e0 = b.chip.erases;
b.type('1\r');
b.run(6000, () => inApp(b) && b.boots >= 7);
check(b.boots >= 7 && inApp(b), 'started from the menu');
check(b.chip.erases === 0 || b.chip.erases === e0, `the same app again: nothing copied (erases ${b.chip.erases})`);
check(!b.out.includes('button:'), 'the BOOT button never fired (it is not pressed)');
console.log(fails ? `${fails} FAILED` : 'emulator scenario 2: all passed');
process.exit(fails ? 1 : 0);
