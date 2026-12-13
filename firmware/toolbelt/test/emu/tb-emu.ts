// Werkzeug Toolbelt in rp2040js: the real boot ROM, a Winbond-like QSPI
// flash (JEDEC ID, write enable, status, erase, page program, read, unique
// ID) behind the SSI with chip select through IO_QSPI's override (as the
// boot ROM's and the Pico SDK's flash routines drive it), watchdog restarts
// as a fresh chip with the flash kept, and a USB serial terminal.
import fs from 'fs';
import { Simulator } from '../src/simulator.js';
import { USBCDC } from '../src/usb/cdc.js';
import { RPSSI } from '../src/peripherals/ssi.js';
import { BasePeripheral } from '../src/peripherals/peripheral.js';
import { bootromB1 } from './bootrom.js';

// the apps read SIO registers the emulator does not have, millions of times
const warn = console.warn;
console.warn = (...a: unknown[]) => { if (!String(a[0]).startsWith('Read from invalid SIO')) warn(...a); };

const FLASH_MB = Number(process.env.FLASH_MB ?? 4);
const CHIP = FLASH_MB * 1024 * 1024;
const JEDEC = [0xef, 0x40, FLASH_MB === 4 ? 0x16 : 0x14];

class FlashChip {
  constructor(public mem: Uint8Array) {}
  active = false;
  frame: number[] = [];
  rx: number[] = [];
  wel = false;
  erases = 0;
  programs = 0;
  begin() { this.active = true; this.frame = []; this.rx = []; }
  addr() { return ((this.frame[1] << 16) | (this.frame[2] << 8) | this.frame[3]) % CHIP; }
  byte(v: number): number {
    this.frame.push(v);
    const n = this.frame.length - 1, cmd = this.frame[0];
    switch (cmd) {
      case 0x9f: return n >= 1 && n <= 3 ? JEDEC[n - 1] : 0;
      case 0x05: return this.wel ? 0x02 : 0x00;
      case 0x35: return 0x02;     // QE set
      case 0x03: return n >= 4 ? this.mem[(this.addr() + n - 4) % CHIP] : 0;
      case 0x0b: return n >= 5 ? this.mem[(this.addr() + n - 5) % CHIP] : 0;
      case 0x4b: return n >= 5 ? [0xde, 0xad, 0xbe, 0xef, 0x01, 0x02, 0x03, 0x04][(n - 5) & 7] : 0;
      case 0x02:
        if (n >= 4 && this.wel) {
          const a = this.addr(), page = a & ~0xff, at = page + ((a + n - 4) & 0xff);
          this.mem[at] &= v;
        }
        return 0;
      default: return 0;
    }
  }
  end() {
    this.active = false;
    const cmd = this.frame[0];
    if (cmd === 0x06) this.wel = true;
    else if (cmd === 0x04) this.wel = false;
    else if ((cmd === 0x20 || cmd === 0x52 || cmd === 0xd8) && this.frame.length >= 4) {
      if (this.wel) {
        const size = cmd === 0x20 ? 4096 : cmd === 0x52 ? 32768 : 65536;
        const a = this.addr() & ~(size - 1);
        this.mem.fill(0xff, a, a + size);
        this.erases++;
      } else throw new Error('erase without write enable');
      this.wel = false;
    } else if (cmd === 0x02 && this.frame.length > 4) {
      if (!this.wel) throw new Error('program without write enable');
      this.programs++;
      this.wel = false;
    }
  }
}

class IOQSPI extends BasePeripheral {
  regs = new Uint32Array(0x40);
  constructor(rp: any, public chip: FlashChip) { super(rp, 'IO_QSPI'); }
  readUint32(o: number) { return this.regs[(o & 0xff) >> 2]; }
  writeUint32(o: number, v: number) {
    this.regs[(o & 0xff) >> 2] = v;
    if ((o & 0xff) === 0x0c) {      // GPIO_QSPI_SS_CTRL: OUTOVER, bits 9:8
      const low = ((v >> 8) & 3) === 2;
      if (low && !this.chip.active) this.chip.begin();
      else if (!low && this.chip.active) this.chip.end();
    }
  }
}

class FlashSSI extends RPSSI {
  // the SSI's receive FIFO: one byte in for every byte sent (the flash's
  // answer while it is selected, 0 otherwise); the boot ROM's and the Pico
  // SDK's flash routines poll its levels
  fifo: number[] = [];
  constructor(rp: any, public chip: FlashChip) { super(rp, 'SSI'); }
  readUint32(o: number) {
    switch (o) {
      case 0x60: return this.fifo.shift() ?? 0;
      case 0x20: return 0;                                   // TXFLR: sent at once
      case 0x24: return this.fifo.length;                    // RXFLR
      case 0x28: return 0x06 | (this.fifo.length ? 0x08 : 0); // SR: TFE, TFNF, RFNE
    }
    return super.readUint32(o);
  }
  writeUint32(o: number, v: number) {
    if (o === 0x60) { this.fifo.push(this.chip.active ? this.chip.byte(v & 0xff) : 0); return; }
    if (o === 0x08 && !(v & 1)) this.fifo = [];              // disabled: FIFOs cleared
    super.writeUint32(o, v);
  }
}

export class Board {
  sim!: Simulator;
  cdc!: USBCDC;
  chip!: FlashChip;
  flash = new Uint8Array(16 * 1024 * 1024).fill(0xff);
  scratch = new Uint32Array(8);
  out = '';
  boots = 0;
  connected = false;
  rebootPending = false;
  waits = 0;
  onBoot?: () => void;

  start() {
    this.boots++;
    this.sim = new Simulator();
    const mcu = this.sim.rp2040;
    // quiet: the apps read SIO registers the emulator does not have
    mcu.logger = { debug() {}, info() {}, warn() {}, error() {} } as any;
    mcu.loadBootrom(bootromB1);   // (reset() erases the flash: load it after)
    mcu.flash.set(this.flash);
    this.chip = new FlashChip(mcu.flash);
    (mcu.peripherals as any)[0x40018] = new IOQSPI(mcu, this.chip);
    (mcu.peripherals as any)[0x18000] = new FlashSSI(mcu, this.chip);
    const wd: any = (mcu.peripherals as any)[0x40058];
    wd.scratchData.set(this.scratch);
    wd.onWatchdogTrigger = () => { this.rebootPending = true; };
    // the BOOT button: released (the flash's CS pulled up); its pad's input is
    // enabled, as on the chip after reset (the emulator leaves it disabled)
    (mcu.qspi[1] as any).padValue |= 0x40;     // IE
    mcu.qspi[1].setInputValue(true);
    this.connected = false;
    this.cdc = new USBCDC(mcu.usbCtrl);
    this.cdc.onDeviceConnected = () => { this.connected = true; };
    this.cdc.onSerialData = (b) => { const s = Buffer.from(b).toString('latin1'); this.out += s; if (process.env.TB_ECHO) process.stdout.write(s); };
    // the boot ROM's last step: run the flash set-up code (boot2) at the
    // start of the flash (the emulator's own demos start here too; the
    // ROM's check of boot2's CRC is tested separately)
    mcu.core.PC = 0x10000000;
    this.onBoot?.();
  }

  // a watchdog restart: the flash and the scratch registers stay
  private restart() {
    const mcu = this.sim.rp2040;
    this.flash.set(mcu.flash);
    this.scratch.set((mcu.peripherals as any)[0x40058].scratchData);
    this.rebootPending = false;
    this.start();
  }

  // RESET (the RUN pin): a fresh chip; the flash and the RAM stay (SRAM
  // keeps its contents through a reset), the watchdog's scratch is cleared
  resetPin() {
    const mcu = this.sim.rp2040;
    this.flash.set(mcu.flash);
    const ram = new Uint8Array(mcu.sram);
    this.scratch.fill(0);
    this.start();
    this.sim.rp2040.sram.set(ram);
  }

  get pc() { return this.sim.rp2040.core.PC >>> 0; }
  get nanos() { return this.sim.clock.nanos; }

  run(ms: number, until?: () => boolean) {
    const end = this.nanos + ms * 1e6;
    const cycle = 8;
    while (this.nanos < end) {
      const mcu = this.sim.rp2040;
      for (let i = 0; i < 20000; i++) {
        if (mcu.core.waiting) {
          const n = this.sim.clock.nanosToNextAlarm;
          this.sim.clock.tick(n > 0 && n < 1e6 ? n : 1000);   // no alarm: time still passes
          this.waits++;
        }
        else this.sim.clock.tick(mcu.core.executeInstruction() * cycle);
        if (this.rebootPending) break;
      }
      if (this.rebootPending) this.restart();
      if (until && until()) return true;
    }
    return false;
  }

  type(s: string) { for (const c of s) this.cdc.sendSerialByte(c.charCodeAt(0)); }
  saveFlash() { this.flash.set(this.sim.rp2040.flash); return this.flash; }
}

export function loadUF2(path: string, flash: Uint8Array) {
  const d = fs.readFileSync(path);
  for (let i = 0; i + 512 <= d.length; i += 512) {
    const addr = d.readUInt32LE(i + 12), n = d.readUInt32LE(i + 16);
    flash.set(d.subarray(i + 32, i + 32 + n), addr - 0x10000000);
  }
}
