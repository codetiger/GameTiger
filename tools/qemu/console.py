"""Runs the firmware on an emulated console, with QEMU.

Usage: console.py [--card card.img] [--flash flash.bin] [--mute]     In a window
       console.py --script "4:menu,4.2:A,6:list" [--out folder]      Without one, for pictures

The script is a list of seconds:action, as in tools/emulator. +A and -A press and release a
key, and A alone does both. U, D, L and R are the directions, S is Start and E Select. "restart"
restarts the chip, and other words save a picture with this name.

The keys in the window are the arrows, X for A, Z for B, Return for Start and Backspace for Select.

--flash keeps the settings, scores and saves in this file. It is created if there is none.
--sound file.wav records the sound. --qemu, or the variable GAMETIGER_QEMU, is the emulator, if
it is not in emulator next to this repository. See docs/dev_guide.md for how to build it.
"""
import argparse
import io
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops

import card as cards

ROOT_DIR = Path(__file__).resolve().parent.parent.parent
FIRMWARE = ROOT_DIR / "build" / "GameTiger.uf2"
QEMU = ROOT_DIR.parent / "emulator" / "build" / "qemu-system-arm"
KEYS = {"U": "up", "D": "down", "L": "left", "R": "right", "A": "x", "B": "z", "S": "ret", "E": "backspace"}
FLASH_SIZE = 8 << 20
# Of the only object that counts frames: Battery::instance()::battery takes a sample on each one
FRAME_COUNTER = "_ZZN7Battery8instanceEvE7battery"
FRAME_COUNTER_OFFSET, FRAME_COUNTER_END = 8, 64 # Battery::samples and SAMPLE_COUNT

def getCommand(firmware=FIRMWARE, card=None, flash=None, sound="none", window=False, qemu=None):
    qemu = qemu or os.environ.get("GAMETIGER_QEMU") or QEMU
    if not shutil.which(qemu):
        raise SystemExit(f"There is no emulator at {qemu}. See docs/dev_guide.md.")
    if not Path(firmware).is_file():
        raise SystemExit(f"There is no {firmware}. Build the firmware first.")
    machine = "gametiger-v3"
    if flash:
        if not Path(flash).exists():
            Path(flash).write_bytes(b"\xff" * FLASH_SIZE)
        machine += f",flash-file={escape(flash)}"
    command = [str(qemu), "-M", machine, "-serial", "none", "-monitor", "none", "-kernel", str(firmware)]
    if card:
        cards.checkFree(card)
        command += ["-drive", f"if=sd,format=raw,file={escape(card)}"]
    if window:
        command += ["-display", "cocoa,zoom-to-fit=on" if sys.platform == "darwin" else "sdl"]
    else:
        command += ["-display", "none"]
    if sound is not None:
        command += ["-audio", sound]
    return command

def escape(path):
    return str(path).replace(",", ",,") # In the options of QEMU

class Console:
    """An emulated console without a window. Use it in a with statement."""

    def __init__(self, firmware=FIRMWARE, card=None, flash=None, sound=None, qemu=None):
        self.firmware = Path(firmware)
        self.command = getCommand(firmware, card, flash, f"driver=wav,path={escape(sound)}" if sound else "none", False, qemu)

    def __enter__(self):
        self.folder = tempfile.TemporaryDirectory(prefix="gametiger")
        path = Path(self.folder.name) / "control"
        self.log = open(Path(self.folder.name) / "log.txt", "w+")
        self.process = subprocess.Popen([*self.command, "-qmp", f"unix:{path},server=on,wait=off"],
            stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log)
        try:
            self.socket = socket.socket(socket.AF_UNIX)
            self.socket.settimeout(20)
            while True:
                try:
                    self.socket.connect(str(path))
                    break
                except OSError:
                    self.checkRunning()
                    time.sleep(.02)
            self.stream = self.socket.makefile("rw")
            self.stream.readline() # Its greeting
            self.send("qmp_capabilities")
        except BaseException:
            self.__exit__(None, None, None)
            raise
        return self

    def __exit__(self, *_):
        if self.process.poll() is None:
            try:
                self.send("quit") # Completes the files
                self.process.wait(5)
            except (OSError, RuntimeError, AttributeError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait()
        self.socket.close()
        self.log.close()
        self.folder.cleanup()

    def checkRunning(self):
        if self.process.poll() is None:
            return
        self.log.seek(0)
        raise RuntimeError("The emulator has ended: " + self.log.read()[-1000:])

    def send(self, command, **arguments):
        try:
            self.stream.write(json.dumps({"execute": command, "arguments": arguments}) + "\n")
            self.stream.flush()
            while True:
                line = self.stream.readline()
                if not line:
                    raise ConnectionError
                answer = json.loads(line)
                if "error" in answer:
                    raise RuntimeError(f"{command}: {answer['error']['desc']}")
                if "return" in answer:
                    return answer["return"]
        except ConnectionError:
            if command == "quit":
                return None
            self.process.wait(5)
            self.checkRunning()

    def setKey(self, key, isDown):
        self.send("input-send-event", events=[{"type": "key", "data": {"down": isDown, "key": {"type": "qcode", "data": KEYS[key]}}}])

    def press(self, keys, seconds=.1):
        """One after the other"""
        for key in keys:
            self.setKey(key, True)
            time.sleep(seconds)
            self.setKey(key, False)
            time.sleep(.1)

    def restart(self):
        self.send("system_reset")

    def getPicture(self):
        path = Path(self.folder.name) / "picture.ppm"
        self.send("screendump", filename=str(path))
        return Image.open(io.BytesIO(path.read_bytes())).convert("RGB")

    def waitFor(self, picture, seconds=10):
        """Until the display shows exactly this picture. Returns whether it did, and the last one."""
        end = time.monotonic() + seconds
        while True:
            current = self.getPicture()
            if current.size == picture.size and ImageChops.difference(current, picture).getbbox() is None:
                return True, current
            if time.monotonic() > end:
                return False, current
            time.sleep(.05)

    def getFrameRate(self, seconds=3, elf=None):
        """Of the firmware, or of a program made with its engine, such as the Game Boy
        emulator, from its .elf file. Not of Doom or the PC emulator."""
        elf = elf or self.firmware.with_suffix(".elf")
        symbols = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout
        address = next(int(line.split()[0], 16) for line in symbols.splitlines() if line.endswith(" " + FRAME_COUNTER))
        def read():
            text = self.send("human-monitor-command", **{"command-line": f"xp /1xb {address + FRAME_COUNTER_OFFSET:#x}"})
            return int(text.split()[-1], 16)
        last, frames, start = read(), 0, time.monotonic()
        while time.monotonic() - start < seconds:
            time.sleep(.05)
            current = read()
            frames += (current - last) % FRAME_COUNTER_END
            last = current
        return frames / (time.monotonic() - start)

def runScript(console, script, folder):
    steps = []
    for step in script.split(","):
        seconds, separator, action = step.partition(":")
        if not separator or not action or (action[0] in "+-" and action[1:] not in KEYS):
            raise SystemExit(f"Not a step: {step}")
        steps.append((float(seconds), action))
    start = time.monotonic()
    for seconds, action in steps:
        time.sleep(max(start + seconds - time.monotonic(), 0))
        console.checkRunning()
        if action[0] in "+-":
            console.setKey(action[1], action[0] == "+")
        elif action in KEYS:
            console.press(action)
        elif action == "restart":
            console.restart()
        else:
            folder.mkdir(parents=True, exist_ok=True)
            console.getPicture().save(folder / f"{action}.png")

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--firmware", type=Path, default=FIRMWARE)
    parser.add_argument("--card", type=Path)
    parser.add_argument("--flash", type=Path)
    parser.add_argument("--mute", action="store_true")
    parser.add_argument("--sound", type=Path)
    parser.add_argument("--script")
    parser.add_argument("--out", type=Path, default=Path("."))
    parser.add_argument("--qemu")
    args = parser.parse_args()
    if args.card and not args.card.exists():
        parser.error(f"There is no {args.card}. Create it with card.py.")
    if args.script:
        with Console(args.firmware, args.card, args.flash, args.sound, args.qemu) as console:
            runScript(console, args.script, args.out)
        return
    sound = f"driver=wav,path={escape(args.sound)}" if args.sound else "none" if args.mute else None
    try:
        sys.exit(subprocess.run(getCommand(args.firmware, args.card, args.flash, sound, True, args.qemu)).returncode)
    except KeyboardInterrupt:
        pass

if __name__ == "__main__":
    main()
