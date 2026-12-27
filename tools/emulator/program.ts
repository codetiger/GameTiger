// Both cores, the flash cache, and the real speed of the display. Runs a program at 0x10200000.
import { Simulator, GPIOPinState, LogLevel, ConsoleLogger } from 'rp2040js';
import { bootromB1 } from './bootrom';
import * as fs from 'fs';
import { execSync } from 'child_process';
const [,, bin, elf, out, script, limit] = process.argv;
const wad = process.env.WAD, wadAt = parseInt(process.env.WADAT || '0x250000');
const DIV = parseInt(process.env.DIV || '4');
fs.mkdirSync(out, { recursive: true });
const sim = new Simulator(); const clock: any = sim.clock;
const mcu: any = sim.rp2040; const core0 = mcu.core;
mcu.logger = { debug() {}, info() {}, warn(n: string, m: string) { if (warnings++ < 8) console.log('warning', n, m, nameOf(mcu.core.PC), nameOf(mcu.core.LR & ~1)); }, error(n: string, m: string) { if (!stopped) console.log('ERROR', n, m, 'core', current, nameOf(mcu.core.PC), 'from', nameOf(mcu.core.LR & ~1), [...mcu.core.registers].map((r: number) => (r >>> 0).toString(16)).join(' ')); stopped = true; } }; let warnings = 0; var stopped = false, current = 0;
mcu.loadBootrom(bootromB1);
const BASE = parseInt(process.env.BASE || '0x200000');
mcu.flash.set(fs.readFileSync(bin), BASE);
if (wad) mcu.flash.set(fs.readFileSync(wad), wadAt);
if (process.env.SAVES && fs.existsSync(process.env.SAVES)) mcu.flash.set(fs.readFileSync(process.env.SAVES), 0x1c0000);
if (process.env.TIGER) mcu.flash.set(fs.readFileSync(process.env.TIGER), 0x200000);
if (process.env.FIRMWARE) mcu.flash.set(fs.readFileSync(process.env.FIRMWARE), 0);
const sym: Record<string, number> = {}, names: [number, string][] = [];
for (const l of execSync(`arm-none-eabi-nm ${elf}`, {maxBuffer: 1e8}).toString().split('\n')) { const p = l.split(' '); if (p.length === 3) { sym[p[2]] = parseInt(p[0], 16); if ('tTwW'.includes(p[1])) names.push([sym[p[2]] & ~1, p[2]]); } }
names.sort((a, b) => a[0] - b[0]);
const nameOf = (a: number) => { let l = 0, h = names.length - 1; while (l < h) { const m = (l + h + 1) >> 1; if (names[m][0] <= a) l = m; else h = m - 1; } return names[l][1] + '+' + (a - names[l][0]).toString(16); };
const keys: Record<string, number> = { U: 17, D: 20, L: 19, R: 18, A: 6, B: 7, S: 8, E: 9 };
for (const k of Object.values(keys)) mcu.gpio[k].setInputValue(true);
// The second core
const Core: any = core0.constructor, Sio: any = mcu.sio.constructor, Ppb: any = mcu.ppb.constructor;
const core1 = new Core(mcu), sio0 = mcu.sio, sio1 = new Sio(mcu), ppb0 = mcu.ppb;
const fake: any = { clock, clkSys: 266e6, logger: mcu.logger, core: core1 };
const ppb1 = new Ppb(fake, 'PPB1');
const fake0: any = { clock, clkSys: 266e6, logger: mcu.logger, core: core0 }; ppb0.rp2040 = fake0;
mcu.setInterrupt = (irq: number, v: boolean) => { core0.setInterrupt(irq, v); core1.setInterrupt(irq, v); };
const fifo: number[][] = [[], []]; let started = false, launch: number[] = [];
for (const [i, sio] of [sio0, sio1].entries()) {
  const read = sio.readUint32.bind(sio), write = sio.writeUint32.bind(sio);
  sio.readUint32 = (o: number) => {
    if (o === 0) return i;
    if (o === 0x50) return (fifo[i].length ? 1 : 0) | 2;
    if (o === 0x58) return fifo[i].shift() || 0;
    if (i === 1 && ((o >= 0x100 && o < 0x180) || o === 0x5c || (o < 0x50 && o >= 4))) return sio0.readUint32(o);
    return read(o);
  };
  sio.writeUint32 = (o: number, v: number) => {
    if (o === 0x54) {
      if (i === 0 && !started) {
        fifo[0].push(v); if (v === 0) launch = []; else launch.push(v >>> 0);
        if (launch.length === 4) { started = true; core1.VTOR = launch[1]; core1.SP = launch[2]; core1.PC = launch[3] & ~1; core1.registers[14] = 0; }
      } else fifo[i ^ 1].push(v);
      return;
    }
    if (o === 0x50) return;
    if (i === 1 && ((o >= 0x100 && o < 0x180) || (o < 0x50 && o >= 4))) return sio0.writeUint32(o, v);
    write(o, v);
  };
}
const use = (i: number) => { current = i; mcu.core = i ? core1 : core0; mcu.sio = i ? sio1 : sio0; mcu.ppb = i ? ppb1 : ppb0; };
// Display
const screen = new Uint16Array(320 * 240);
let cmd = 0, args: number[] = [], win = [0, 319, 0, 239], px = 0, py = 0, frames = 0, frameTimes: number[] = [];
const spi = mcu.spi[0]; let spiBusyTo = 0;
const spiAlarm = clock.createAlarm(() => spi.completeTransmit(0));
const shown = new Uint16Array(screen); // The last picture that is complete
let highByte = -1; // Programs can also send the pixels as single bytes
const pixel = (v: number) => { screen[py * 320 + px] = v; if (++px > win[1]) { px = win[0]; if (++py > win[3]) { py = win[2]; shown.set(screen); } } };
spi.onTransmit = (v: number) => {
  const dc = mcu.gpio[0].value === GPIOPinState.High, wide = (spi.dataBits ?? 8) === 16;
  if (!dc) { cmd = v & 0xff; args = []; highByte = -1; if (cmd === 0x2c) { px = win[0]; py = win[2]; frames++; frameTimes.push(clock.nanos); } }
  else if (cmd === 0x2c && !wide) { if (highByte < 0) highByte = v; else { pixel(highByte << 8 | v); highByte = -1; } }
  else if (cmd === 0x2c) pixel(v);
  else { args.push(v); if (args.length === 4 && (cmd === 0x2a || cmd === 0x2b)) { const o = cmd === 0x2a ? 0 : 2; win[o] = args[0] << 8 | args[1]; win[o + 1] = args[2] << 8 | args[3]; } }
  if (!started) spi.completeTransmit(0); else spiAlarm.schedule(16 * 1e9 / 66.5e6);
};
function shot(name: string) {
  const b = Buffer.alloc(320 * 240 * 3);
  screen.forEach((p, i) => { b[i * 3] = (p & 31) << 3; b[i * 3 + 1] = (p >> 5 & 63) << 2; b[i * 3 + 2] = (p >> 11) << 3; });
  fs.writeFileSync(`${out}/${name}.ppm`, Buffer.concat([Buffer.from('P6 320 240 255\n'), b]));
}
// RECORD=file saves the pixels of 25 pictures per second as red, green and blue, for tools/record.py. FROM is the first second.
const recording = process.env.RECORD ? fs.openSync(process.env.RECORD, 'w') : -1, RECORD_NANOS = 40e6;
let nextPicture = parseFloat(process.env.FROM || '0') * 1e9 + RECORD_NANOS;
function record() {
  const b = Buffer.alloc(320 * 240 * 3), wide = (v: number, bits: number) => v << (8 - bits) | v >> (2 * bits - 8);
  shown.forEach((p, i) => { b[i * 3] = wide(p & 31, 5); b[i * 3 + 1] = wide(p >> 5 & 63, 6); b[i * 3 + 2] = wide(p >> 11, 5); });
  fs.writeSync(recording, b);
}
const sound: number[] = []; const wantSound = !!process.env.SOUND;
// Whole blocks for the display and the sound, which take as long as single transfers
for (const ch of mcu.dma.channels) {
  const single = ch.scheduleTransfer.bind(ch), done = clock.createAlarm(() => { ch.transCount = 1; const f = ch.transferFn, c = ch.ctrl; ch.transferFn = () => {}; ch.ctrl &= ~0x30; ch.ctrl |= c & (1 << 24); ch.transfer(); ch.transferFn = f; ch.ctrl = (ch.ctrl & ~0x30) | (c & 0x30); });
  ch.scheduleTransfer = () => {
    const isScreen = ch.writeAddr === 0x4003c008, isSound = ch.treqValue >= 0x3b && ch.treqValue < 0x3f;
    if (!(isScreen || isSound) || ch.transCount < 4) return single();
    const n = ch.transCount;
    for (let i = 0; i < n; i++) { const v = mcu.readUint16(ch.readAddr); ch.readAddr += 2; if (isSound) { if (wantSound) sound.push(v); } else pixel(v); }
    let time = n * 16 * 1e9 / 66.5e6;
    if (isSound) { const r = mcu.dma['timer' + (ch.treqValue - 0x3b)]; time = n * (r & 0xffff) / (r >>> 16) * 1e9 / 266e6; }
    done.schedule(time);
  };
}
let reset = false; const wd: any = mcu.peripherals[0x40058]; wd.onWatchdogTrigger = () => { reset = true; };
wd.scratchData[0] = 0x47545354; wd.scratchData[1] = parseInt(process.env.VOLUME || '256'); wd.scratchData[2] = parseInt(process.env.DISK || '0');
// CARD=file is an image of a card, which is not changed. CARD_OUT=file stores it with the changes. DISK is the note about the chosen file, see applink.h.
const card = process.env.CARD ? fs.readFileSync(process.env.CARD) : null;
const [sdInit, sdCount, sdRead, sdWrite] = ['_Z6sdInitv', '_Z16sdGetSectorCountv', '_Z6sdReadmPhm', '_Z7sdWritemPKhm'].map(name => card && name in sym ? sym[name] & ~1 : -1);
core0.reset(); core0.VTOR = process.env.FIRMWARE ? 0x10000100 : 0x10000000 + BASE + 0x100;
core0.SP = mcu.readUint32(core0.VTOR); core0.PC = mcu.readUint32(core0.VTOR + 4) & ~1; core0.registers[14] = 0;
const text = (a: number) => { let s = ''; for (let c; (c = mcu.readUint8(a++)) && s.length < 200;) s += String.fromCharCode(c); return s; };
const steps = script.split(',').map(s => { const [t, a] = s.split(':'); return { t: parseFloat(t) * 1e9, a }; });
const tags = new Int32Array(2048).fill(-1), recent = new Uint8Array(1024); let extra = 0, misses = 0; const missCost = 28 * DIV;
const oldR: any = {}; for (const f of ['readUint8', 'readUint16', 'readUint32']) { const old = oldR[f] = mcu[f].bind(mcu);
  mcu[f] = (a: number) => { if (a >= 0x10000000 && a < 0x11000000) { const line = (a - 0x10000000) >>> 3, set = line & 1023, i = set * 2;
    if (tags[i] === line) recent[set] = 0; else if (tags[i + 1] === line) recent[set] = 1; else { const w = recent[set] ^ 1; tags[i + w] = line; recent[set] = w; extra += missCost; misses++; } }
    else if (a >= 0x13000000 && a < 0x14000000) extra += missCost; return old(a); }; }
const nanos = 1e9 / 266e6, wall = Date.now();
const program = sym.picoflash_sector_program & ~1, panics = [sym.panic & ~1, sym.isr_hardfault & ~1, (sym.panic_unsupported ?? 1) & ~1];
const romErase = sym.flash_range_erase ? sym.flash_range_erase & ~1 : -1, romProgram = sym.flash_range_program ? sym.flash_range_program & ~1 : -1;
let flashWrites = 0, rendered = 0, lastRendered = 0; const endFrame = sym.pd_end_frame & ~1; const prof = [new Map<string, number>(), new Map<string, number>()]; const wantProf = !!process.env.PROF; let slices = 0;
const lag = [0, 0]; const SLICE = 100; let idle = [0, 0], total = 0;
function run(i: number) {
  use(i); const core = mcu.core; let left = SLICE - lag[i];
  while (left > 0) {
    if (core.waiting) { core.eventRegistered = true; core.waiting = false; idle[i] += left; left = 0; if (core.interruptsUpdated) continue; core.waiting = false; core.PC = core.PC; }
    const pc = core.PC;
    if (pc === endFrame) rendered++;
    if (pc === sdInit || pc === sdCount || pc === sdRead || pc === sdWrite) {
      const [sector, at, count] = core.registers;
      if (pc === sdRead) for (let k = 0; k < count * 512; k++) mcu.writeUint8(at + k, card![sector * 512 + k]);
      if (pc === sdWrite) for (let k = 0; k < count * 512; k++) card![sector * 512 + k] = mcu.readUint8(at + k);
      core.registers[0] = pc === sdCount ? card!.length / 512 : 1; core.PC = core.LR & ~1;
      // As in firmware.ts. Writing takes longer to start.
      if (pc === sdRead || pc === sdWrite) left -= ((pc === sdRead ? 3e5 : 1e6) + count * 520 * 8 / 16.6e6 * 1e9) / nanos;
      continue;
    }
    if (pc === program) {
      const o = core.registers[0], a = core.registers[1];
      if (o < 0x1c0000 || o >= 0x200000) { console.log('BAD FLASH WRITE', o.toString(16)); stopped = true; }
      for (let k = 0; k < 4096; k++) mcu.flash[o + k] = mcu.readUint8(a + k);
      flashWrites++; core.PC = core.LR & ~1; flashBusyTo = clock.nanos + 50e6; left = 0; break;
    }
    if (pc === romErase || pc === romProgram) { // Of apps/x86, which uses the rest of its slot. About as slow as the chip of the console.
      const [o, x, n] = core.registers, isErase = pc === romErase;
      if (o < 0x200000 || o + (isErase ? x : n) > 0x6d0000) { console.log('BAD FLASH WRITE', o.toString(16)); stopped = true; }
      if (isErase) mcu.flash.fill(0xff, o, o + x); else for (let k = 0; k < n; k++) mcu.flash[o + k] &= mcu.readUint8(x + k);
      left -= (isErase ? x / 65536 * 150e6 : n / 256 * 0.5e6) / nanos; flashWrites++; core.PC = core.LR & ~1; continue;
    }
    if (panics.includes(pc)) { console.log(`core ${i} stopped in ${nameOf(pc)} from ${nameOf(core.LR & ~1)}`, pc === panics[0] ? text(core.registers[0]) : `stack ${[...Array(8).keys()].map(k => mcu.readUint32(core.SP + k * 4).toString(16)).join(' ')}`); stopped = true; break; }
    if (i === 1 && flashBusyTo > clock.nanos && pc >= 0x10000000 && pc < 0x15000000) { console.log('CORE 1 RUNS FROM THE FLASH DURING A WRITE', nameOf(pc), nameOf(core.LR & ~1)); stopped = true; break; }
    left -= core.executeInstruction() + extra; extra = 0;
    if (i === 0 && core.SP < minSP && core.SP > 0x20041000) minSP = core.SP;
  }
  lag[i] = -left;
  if (wantProf && (slices & 7) === 0) { const n = nameOf(core.PC).split('+')[0]; prof[i].set(n, (prof[i].get(n) || 0) + 1); }
}
let minSP = 0x20042000, flashBusyTo = 0, lastMisses = 0;
mcu.onBreak = (c: number) => { console.log('BREAK', c, nameOf(mcu.core.PC), nameOf(mcu.core.LR & ~1)); stopped = true; };
let lastFrames = 0, lastTime = 0;
while (steps.length && !stopped && !reset && Date.now() - wall < parseFloat(limit) * 1000) {
  if (flashBusyTo <= clock.nanos) run(0); if (started) run(1);
  slices++; clock.tick(SLICE * nanos);
  if (recording >= 0 && clock.nanos >= nextPicture) { record(); nextPicture += RECORD_NANOS; }
  while (steps.length && clock.nanos >= steps[0].t) {
    const { a } = steps.shift()!;
    if (a[0] === '+' || a[0] === '-') mcu.gpio[keys[a[1]]].setInputValue(a[0] === '-');
    else { shot(a); const s = (clock.nanos - lastTime) / 1e9; console.log(`${(clock.nanos / 1e9).toFixed(2)} s ${a}: ${((frames - lastFrames) / s).toFixed(1)} pictures sent and ${((rendered - lastRendered) / s).toFixed(1)} drawn per second, idle ${(idle[0] * nanos / s / 1e7).toFixed(0)}% ${(idle[1] * nanos / s / 1e7).toFixed(0)}%, ${((misses - lastMisses) / s / 1e6).toFixed(2)} M misses per second`); lastFrames = frames; lastRendered = rendered; lastTime = clock.nanos; idle = [0, 0]; lastMisses = misses; }
  }
}
use(0); shot('last'); console.log('stack 0 used', 0x20042000 - minSP, 'of 2048');
if (card && process.env.CARD_OUT) fs.writeFileSync(process.env.CARD_OUT, card);
if (process.env.SAVES) fs.writeFileSync(process.env.SAVES, mcu.flash.subarray(0x1c0000, 0x200000));
if (wantSound) fs.writeFileSync(`${out}/sound.raw`, Buffer.from(new Uint16Array(sound).buffer));
if (wantProf) for (const i of [0, 1]) { const all = [...prof[i].values()].reduce((a, b) => a + b, 0); console.log(`core ${i}:`, [...prof[i]].sort((a, b) => b[1] - a[1]).slice(0, 14).map(([n, c]) => `${n} ${(c * 100 / all).toFixed(1)}`).join(', ')); }
const stackUse = (from: number, to: number) => { let a = from; while (a < to && oldR.readUint32(a) === 0) a += 4; return to - a; };
console.log(`Emulated ${(clock.nanos / 1e9).toFixed(2)} s in ${((Date.now() - wall) / 1000).toFixed(0)} s, ${frames} pictures, ${flashWrites} sectors written, ${reset ? 'restarted with note ' + wd.scratchData[0].toString(16) : ''} core 0 ${nameOf(core0.PC)} from ${nameOf(core0.LR & ~1)}, core 1 ${started ? nameOf(core1.PC) : 'off'}, stack 1 used about ${sym.__scratch_x_end__ ? stackUse(sym.__scratch_x_end__, 0x20041000) : '?'} of ${0x20041000 - (sym.__scratch_x_end__ || 0)}`);
process.exit(0);
