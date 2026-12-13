// Werkzeug Toolbelt in the emulator, part 3: the BOOT button.
import fs from 'fs';
import { Board, loadUF2 } from './tb-emu.js';
let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }
const b = new Board();
b.flash.set(fs.readFileSync(process.env.TB_IMAGE!));       // timeout 2, default dirtyJtag
loadUF2(`${process.env.TB_BUILD}/toolbelt.uf2`, b.flash);
b.start();
b.run(3000, () => b.boots >= 2);
b.run(3000, () => b.out.includes('starting dirtyJtag in'));
const press = (ms: number) => { b.sim.rp2040.qspi[1].setInputValue(false); b.run(ms); b.sim.rp2040.qspi[1].setInputValue(true); };
// a short press: the next app (Müsli), the countdown again
b.run(1000);
press(150);
b.out = '';
b.run(5000, () => b.out.includes('starting dev_musli') || b.boots >= 3);
check(b.out.includes('starting dev_musli') && !b.out.includes('button:'), 'short press: the next app, started after the countdown');
b.run(6000, () => b.boots >= 3);
check(b.boots === 3, 'restarted into it');
// back in the menu (reset), then a long press: start the shown app and make it the default
b.out = '';
b.resetPin();
b.run(3000, () => b.out.includes('starting dirtyJtag in'));
press(2500);
check(b.out.includes('button: start and make default') && b.out.includes('starting dirtyJtag'), 'held 2 s: start and make default');
b.run(6000, () => b.boots >= 5);
b.out = '';
b.resetPin();
b.run(3000, () => b.out.includes('dirtyJtag.uf2'));
check(/\*\s+1\s+dirtyJtag/.test(b.out), 'the default is now dirtyJtag (marked *)');
console.log(fails ? `${fails} FAILED` : 'emulator scenario 3: all passed');
process.exit(fails ? 1 : 0);
