// Toolbelt with Machdyne BASIC as its default app
import fs from 'fs';
import { Board, loadUF2 } from './tb-emu.js';
const B = process.env.TB_BUILD!;
let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }
const expect = process.env.EXPECT!;   // "run" or "refused"
const DRV = Number(process.env.FLASH_MB) === 1 ? 0x40000 : 0x100000, DRVE = Number(process.env.FLASH_MB) === 1 ? 0xE0000 : 0x3E0000;
const b = new Board();
b.flash.set(fs.readFileSync(process.env.TB_IMAGE!));
loadUF2(`${B}/toolbelt.uf2`, b.flash);
b.start();
b.run(3000, () => b.boots >= 2);
b.run(10000, () => b.boots >= 3);
const driveBefore = Buffer.from(b.saveFlash().subarray(DRV, DRVE));
if (expect === 'refused') {
  check(b.boots === 2, 'Toolbelt does not start it');
  b.out = ''; b.type('i\r'); b.run(3000);
  const m = /werkzeug[^\n]*/i.exec(b.out); console.log('   ', (m ? m[0] : b.out.slice(-300)).trim());
} else {
  check(b.boots === 3, 'Toolbelt started BASIC');
  b.run(4000, () => b.connected);
  // BASIC has two serial ports: the console is the first (endpoints 2), the
  // helper takes the last one (the Sechs bridge)
  (b.cdc as any).inEndpoint = 2; (b.cdc as any).outEndpoint = 2;
  (b.cdc as any).cdcSetControlLineState(0); b.run(50); (b.cdc as any).cdcSetControlLineState();
  b.run(3000, () => b.out.includes('NOT FORMATTED'));
  console.log('    console:', JSON.stringify(b.out.slice(0, 120)));
  check(b.out.includes('Werkzeug firmware'), 'the BASIC console');
  check(b.out.includes('NOT FORMATTED') && !b.out.includes('OLD AREA'), 'its own area, unformatted (not the drive)');
  b.out = ''; b.type('FORMAT YES\r'); b.run(8000, () => b.out.includes('OK') || b.out.includes('ERROR'));
  console.log('    FORMAT:', JSON.stringify(b.out.slice(0, 80)));
  b.out = ''; b.type('10 PRINT "HI"\r'); b.run(500); b.type('SAVE T.BAS\r'); b.run(6000, () => b.out.includes('OK'));
  console.log('    SAVE:', JSON.stringify(b.out.slice(0, 80)));
  b.out = ''; b.type('DIR\r'); b.run(4000, () => b.out.includes('T.BAS'));
  console.log('    DIR:', JSON.stringify(b.out.slice(0, 100)));
  check(b.out.includes('T.BAS'), 'FORMAT, SAVE, DIR');
  const f = b.saveFlash();
  check(f.subarray(0x20000, 0x20004).some((x) => x !== 0xff), 'the files at 128KB');
  check(Buffer.from(f.subarray(DRV, DRVE)).equals(driveBefore), "Toolbelt's drive untouched");
  // Toolbelt sees the data area (its state record)
}
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
