// Runs the firmware on an emulated RP2040. See "Checking on an emulated chip" in docs/dev_guide.md.
import { Simulator, GPIOPinState, LogLevel, ConsoleLogger } from 'rp2040js';
import { bootromB1 } from './bootrom';
import * as fs from 'fs';
import { execSync } from 'child_process';
const [,, uf2, elf, out, script, limit] = process.argv;
fs.mkdirSync(out, { recursive: true });
const sim = new Simulator(); const clock: any = sim.clock;
const mcu = sim.rp2040; mcu.onBreak = (c) => console.log("BREAK", c, mcu.core.PC.toString(16), mcu.core.LR.toString(16));
mcu.logger = new ConsoleLogger(LogLevel.Error);
mcu.loadBootrom(bootromB1);
const data = fs.readFileSync(uf2);
for (let i = 0; i < data.length; i += 512) mcu.flash.set(data.subarray(i + 32, i + 32 + 256), data.readUInt32LE(i + 12) - 0x10000000);
const sym: Record<string, number> = {};
for (const l of execSync(`arm-none-eabi-nm ${elf}`, {maxBuffer: 1e8}).toString().split('\n')) { const p = l.split(' '); if (p.length === 3) sym[p[2]] = parseInt(p[0], 16); }
const keys: Record<string, number> = { U: 17, D: 20, L: 19, R: 18, A: 6, B: 7, S: 8, E: 9 };
for (const k of Object.values(keys)) mcu.gpio[k].setInputValue(true);
mcu.adc.channelValues[0] = 2440; // A battery with 3.93 V, as half of it arrives
// Display
const screen = new Uint16Array(320 * 240);
const shown = new Uint16Array(screen); // The last picture that is complete
let cmd = 0, args: number[] = [], win = [0, 319, 0, 239], px = 0, py = 0, pixels = 0;
mcu.spi[0].onTransmit = (v: number) => {
  const dc = mcu.gpio[0].value === GPIOPinState.High;
  if (!dc) { cmd = v & 0xff; args = []; if (cmd === 0x2c) { px = win[0]; py = win[2]; } }
  else if (cmd === 0x2c) { screen[py * 320 + px] = v; pixels++; if (++px > win[1]) { px = win[0]; if (++py > win[3]) { py = win[2]; shown.set(screen); } } }
  else { args.push(v); if (args.length === 4 && (cmd === 0x2a || cmd === 0x2b)) { const o = cmd === 0x2a ? 0 : 2; win[o] = args[0] << 8 | args[1]; win[o + 1] = args[2] << 8 | args[3]; } }
  mcu.spi[0].completeTransmit(0);
};
function shot(name: string) {
  const b = Buffer.alloc(320 * 240 * 3);
  screen.forEach((p, i) => { b[i * 3] = (p & 31) << 3; b[i * 3 + 1] = (p >> 5 & 63) << 2; b[i * 3 + 2] = (p >> 11) << 3; });
  fs.writeFileSync(`${out}/${name}.ppm`, Buffer.concat([Buffer.from('P6 320 240 255\n'), b]));
}
let reset = false, resets = 0; const wd: any = (mcu as any).peripherals[0x40058]; wd.onWatchdogTrigger = () => { reset = true; };

function boot() { mcu.core.reset(); mcu.core.registers[14] = 0; mcu.core.PC = 0x10000000; }
if (process.env.NOTE) wd.scratchData[0] = parseInt(process.env.NOTE); boot();
const erase = sym.flash_range_erase & ~1, program = sym.flash_range_program & ~1, panic = sym.panic & ~1;
const text = (a: number) => { let s = ''; for (let c; (c = mcu.readUint8(a++)) && s.length < 200;) s += String.fromCharCode(c); return s; };
// Script: "time:action", such as 1.5:+A or 2:shot
const steps = script.split(',').map(s => { const [t, a] = s.split(':'); return { t: parseFloat(t) * 1e9, a }; });
const core = mcu.core, nanos = 1e9 / 266e6, wall = Date.now();
// CARD=file is an image of a card. Reading takes as long as with the wires, and 0.3 ms to start.
const card = process.env.CARD ? fs.readFileSync(process.env.CARD) : null; let readBytes = 0;
const sdread = sym['_Z6sdReadmPhm'] & ~1, sdcount = sym['_Z16sdGetSectorCountv'] & ~1;
const changed = sym['_ZN7Display16findChangedLinesERiS0_'] & ~1, sdinit = sym['_Z6sdInitv'] & ~1;
// How long a function takes, such as TIME=_ZN12PythonScreen4drawEP7Display
const timed = process.env.TIME ? sym[process.env.TIME] & ~1 : -1, times: number[] = [];
if (process.env.TIME && !(process.env.TIME in sym)) throw new Error(`There is no function ${process.env.TIME}`);
let startTime = -1, returnTo = 0;
// RECORD=file saves the pixels of 25 pictures per second as red, green and blue, for tools/record.py
const recording = process.env.RECORD ? fs.openSync(process.env.RECORD, 'w') : -1, RECORD_NANOS = 40e6;
let nextPicture = RECORD_NANOS;
function record() {
  const b = Buffer.alloc(320 * 240 * 3), wide = (v: number, bits: number) => v << (8 - bits) | v >> (2 * bits - 8);
  shown.forEach((p, i) => { b[i * 3] = wide(p & 31, 5); b[i * 3 + 1] = wide(p >> 5 & 63, 6); b[i * 3 + 2] = wide(p >> 11, 5); });
  fs.writeSync(recording, b);
}
while (steps.length && Date.now() - wall < parseFloat(limit) * 1000) {
  if (core.waiting) clock.tick(Math.min(clock.nanosToNextAlarm || 1000, 1e6));
  else {
    const pc = core.PC;
    if (pc === timed) { startTime = clock.nanos; returnTo = core.LR & ~1; }
    else if (startTime >= 0 && pc === returnTo) { times.push((clock.nanos - startTime) / 1e6); startTime = -1; }
    if (pc === erase || pc === program) {
      const [o, a, b] = [core.registers[0], core.registers[1], core.registers[2]];
      if (pc === erase) mcu.flash.fill(0xff, o, o + a); else for (let i = 0; i < b; i++) mcu.flash[o + i] &= mcu.readUint8(a + i);
      core.PC = core.LR & ~1;
    } else if (pc === changed) {
      mcu.writeUint32(core.registers[1], 0); mcu.writeUint32(core.registers[2], 239); core.registers[0] = 1; core.PC = core.LR & ~1;
    } else if (pc === sdinit) { core.registers[0] = card ? 1 : 0; core.PC = core.LR & ~1;
    } else if (card && pc === sdcount) { core.registers[0] = card.length / 512; core.PC = core.LR & ~1;
    } else if (card && pc === sdread) {
      const [sector, to, count] = core.registers;
      for (let i = 0; i < count * 512; i += 4) mcu.writeUint32(to + i, card.readUInt32LE(sector * 512 + i));
      core.registers[0] = 1; core.PC = core.LR & ~1;
      readBytes += count * 512; clock.tick(3e5 + count * 520 * 8 / 16.6e6 * 1e9);
    // A program from the card has started, which program.ts can run
    } else if (pc >= 0x10200000 && pc < 0x10700000) { console.log(`${(clock.nanos / 1e9).toFixed(2)} s: a separate program starts`); break;
    } else if (pc === (sym['_Z9initAudiov'] & ~1) && process.env.QUIET) { core.PC = core.LR & ~1;
    } else if (pc === panic && resets === 0) { console.log('PANIC', text(core.registers[0])); break; }
    clock.tick(core.executeInstruction() * nanos);
  }
  if (reset) { reset = false; resets++; console.log(`${(clock.nanos / 1e9).toFixed(2)} s: restart, note ${wd.scratchData[0].toString(16)}`); boot(); }
  if (recording >= 0 && clock.nanos >= nextPicture) { record(); nextPicture += RECORD_NANOS; }
  if (steps.length && clock.nanos >= steps[0].t) {
    while (steps.length && clock.nanos >= steps[0].t) {
      const { a } = steps.shift()!;
      if (a[0] === '+' || a[0] === '-') mcu.gpio[keys[a[1]]].setInputValue(a[0] === '-'); else shot(a);
    }
  }
}
shot('last');
if (times.length) console.log(`${times.length} calls, average ${(times.reduce((a, b) => a + b) / times.length).toFixed(2)} ms, longest ${Math.max(...times).toFixed(2)} ms`);
if (card) console.log(`Read ${(readBytes / 1e3).toFixed(0)} KB from the card`);
console.log(`Emulated ${(clock.nanos / 1e9).toFixed(2)} s in ${((Date.now() - wall) / 1000).toFixed(0)} s, PC ${core.PC.toString(16)}, SP ${core.SP.toString(16)}, ${pixels} pixels, steps left ${steps.length}`);
process.exit(0);
