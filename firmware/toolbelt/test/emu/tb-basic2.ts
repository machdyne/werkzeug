// Machdyne BASIC without Toolbelt: a fresh board, and an upgrade from a
// build that kept its files in the upper half
import { Board, loadUF2 } from './tb-emu.js';
let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }
const OLD = process.env.OLD!, NEW = process.env.NEW!;

function boot(b: Board) {
  b.start();
  b.run(4000, () => b.connected);
  (b.cdc as any).inEndpoint = 2; (b.cdc as any).outEndpoint = 2;
  (b.cdc as any).cdcSetControlLineState(0); b.run(50); (b.cdc as any).cdcSetControlLineState();
  b.run(3000, () => b.out.includes('\r\n') && /FORMATTED|FILES|firmware[^\n]*\n/.test(b.out));
  b.run(300);
}
function cmd(b: Board, s: string, until: string, ms = 6000) { b.out = ''; b.type(s + '\r'); b.run(ms, () => b.out.includes(until)); return b.out; }

// 1. a fresh board, the new build
let b = new Board();
loadUF2(NEW, b.flash);
boot(b);
check(b.out.includes('NOT FORMATTED'), 'fresh: not formatted');
cmd(b, 'FORMAT YES', 'xx', 4000);
cmd(b, '10 PRINT "A"', 'xx', 300);
cmd(b, 'SAVE A.BAS', 'xx', 4000);
check(cmd(b, 'DIR', 'A.BAS').includes('A.BAS'), 'fresh: FORMAT, SAVE, DIR');
let f = b.saveFlash();
check(f.subarray(0x20000, 0x20004).some((x) => x !== 0xff) && f.subarray(0x200000, 0x400000).every((x) => x === 0xff),
      'fresh: the files at 128KB, the upper half untouched');

// 2. the old build, a file in the upper half; then the new build over it
b = new Board();
loadUF2(OLD, b.flash);
boot(b);
console.log('    old console:', JSON.stringify(b.out.slice(0, 140)));
console.log('    old FORMAT:', JSON.stringify(cmd(b, 'FORMAT YES', '> ', 60000)));
cmd(b, '10 PRINT "OLD"', 'xx', 300);
console.log('    old SAVE:', JSON.stringify(cmd(b, 'SAVE OLD.BAS', 'xx', 4000)));
console.log('    old DIR:', JSON.stringify(cmd(b, 'DIR', 'xx', 2000)));
f = b.saveFlash();
check(f.subarray(0x200000, 0x200004).some((x) => x !== 0xff), 'old build: its files at 2MB');
const keep = new Uint8Array(f);
const nb = new Board();
nb.flash.set(keep);
loadUF2(NEW, nb.flash);
boot(nb);
console.log('    console:', JSON.stringify(nb.out.slice(0, 140)));
check(nb.out.includes('FILES IN THE OLD AREA'), 'new build: uses the old area, and says so');
check(cmd(nb, 'DIR', 'OLD.BAS').includes('OLD.BAS'), 'new build: the old file is there');
cmd(nb, 'FORMAT YES', 'xx', 4000);
const d = cmd(nb, 'DIR', 'xx', 1500);
check(!d.includes('OLD.BAS'), 'FORMAT YES: the new area, empty');
f = nb.saveFlash();
check(f.subarray(0x20000, 0x20004).some((x) => x !== 0xff), 'FORMAT YES: formatted at 128KB');
// a restart: the new area is used from now on
const rb = new Board(); rb.flash.set(f); boot(rb);
check(!rb.out.includes('OLD AREA') && !rb.out.includes('NOT FORMATTED'), 'after a restart: the new area');
console.log(fails ? `${fails} FAILED` : 'all passed');
process.exit(fails ? 1 : 0);
