"""Uses the firmware on an emulated console, and compares its display with the folder pictures.

Usage: test.py [name ...] [--out folder]     (default: all tests at the same time)
       test.py --update                      Saves what it shows as the new pictures. Look at them!
                                             Needed once, as they are not in the repository.

It tests the firmware in the folder build, with cards that it makes itself. The tests of Doom and
the PC emulator only run if these were built. Needs QEMU for the console, see docs/dev_guide.md.
With --out, it saves the display of failed tests, and their sounds.
"""
import argparse
import re
import shutil
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

import card
from console import FIRMWARE, ROOT_DIR, Console

PICTURES = Path(__file__).resolve().parent / "pictures"
FRAME_RATE = 59.7
NES_PITCH = 440.4 * 59.73 / 60.1 # The console is a bit slower than a NES
HOME = ["python", "gameboy", "nes", "videos", "settings", "about"]
APPS = HOME.index("settings") # Where the programs on the card are, sorted by name

class Failure(Exception):
    pass

class Run:
    """One console with its own card and flash"""

    def __init__(self, name, args, files=(), size=64 << 20, hasSound=False):
        self.name, self.args = name, args
        self.folder = Path(tempfile.mkdtemp(prefix="gametiger"))
        image = self.folder / "card.img"
        card.create(image, size)
        for file, path in files:
            source = file
            if isinstance(file, bytes):
                source = self.folder / "file"
                source.write_bytes(file)
            card.add(image, source, path)
        self.sound = self.folder / "sound.wav" if hasSound else None
        self.console = Console(args.firmware, image, self.folder / "flash.bin", self.sound, args.qemu)

    def __enter__(self):
        try:
            self.console.__enter__()
        except BaseException:
            shutil.rmtree(self.folder)
            raise
        return self

    def __exit__(self, *_):
        try:
            self.console.__exit__(*_)
            if self.sound and self.args.out:
                shutil.copy(self.sound, self.args.out / f"{self.name}.wav")
        finally:
            shutil.rmtree(self.folder)

    def expect(self, name, seconds=10, updateAfter=0):
        """Waits until the display shows the picture with this name. With updateAfter, the
        display rests before that, so --update has to wait for so many seconds."""
        path = PICTURES / f"{name}.png"
        if self.args.update:
            time.sleep(updateAfter)
            PICTURES.mkdir(exist_ok=True)
            self.waitForRest().save(path, optimize=True)
            return
        if not path.exists():
            raise Failure(f"There is no picture {name}, use --update")
        isFine, shown = self.console.waitFor(Image.open(path).convert("RGB"), seconds)
        if not isFine:
            if self.args.out:
                shown.save(self.args.out / f"{name}.png")
            raise Failure(f"The display does not show {name}")

    def waitForRest(self):
        """The picture that stays for a second. It has to come within 40."""
        last, since, end = None, 0, time.monotonic() + 40
        time.sleep(1)
        while time.monotonic() < end:
            current = self.console.getPicture()
            if last is None or current.tobytes() != last.tobytes():
                last, since = current, time.monotonic()
            elif time.monotonic() - since > 1:
                return current
            time.sleep(.1)
        raise Failure("The display does not come to rest")

    def goTo(self, entry, apps=()):
        self.expect("home-python-apps" if apps else "home-python", 15, updateAfter=3) # One more dot with a program
        home = HOME[:APPS] + sorted(apps) + HOME[APPS:]
        for name in home[1:home.index(entry) + 1]:
            self.console.press("R")
        self.expect(f"home-{entry}")

    def leave(self, seconds=2.5):
        self.console.press("E", seconds)

    def checkFrameRate(self):
        rate = self.console.getFrameRate()
        if abs(rate - FRAME_RATE) > 1.5:
            raise Failure(f"{rate:.1f} instead of {FRAME_RATE} frames per second")

    def checkMovement(self, keys, seconds=3):
        """The frame rate of the firmware does not tell whether the display gets the pictures"""
        shown, end = set(), time.monotonic() + seconds
        isDown = False
        while time.monotonic() < end:
            for key in keys:
                isDown = not isDown
                self.console.setKey(key, isDown)
                for _ in range(8):
                    shown.add(self.console.getPicture().tobytes())
                    time.sleep(.01)
        for key in keys:
            self.console.setKey(key, False)
        if len(shown) < 20 * seconds:
            raise Failure(f"The display only shows {len(shown) / seconds:.0f} different pictures per second")

def makeNesGame():
    """Shows white, red and green tiles in the corner, on blue, and plays a tone"""
    code = bytearray()
    def store(address, value):
        code.extend([0xa9, value, 0x8d, address & 0xff, address >> 8])
    code.append(0x78) # No interrupts
    for _ in range(2): # The graphics need two frames to start
        code.extend([0x2c, 0x02, 0x20, 0x10, 0xfb])
    store(0x2006, 0x3f), store(0x2006, 0x00)
    for color in (0x12, 0x20, 0x16, 0x2a):
        store(0x2007, color)
    store(0x2006, 0x21), store(0x2006, 0x4e)
    for tile in (1, 2, 3):
        store(0x2007, tile)
    for register, value in ((0x2005, 0), (0x2005, 0), (0x2000, 0), (0x2001, 0x0e)):
        store(register, value)
    for register, value in ((0x4015, 1), (0x4000, 0xbf), (0x4001, 0), (0x4002, 0xfd), (0x4003, 0)):
        store(register, value)
    code.extend([0x4c, len(code) & 0xff, 0xc0 + (len(code) >> 8)]) # Stays here
    program = code.ljust(0x3f00, b"\0") + b"\x40" # Interrupts return at once
    program = program.ljust(0x3ffa, b"\0") + bytes([0x00, 0xff, 0x00, 0xc0, 0x00, 0xff])
    tiles = b"\0" * 16 + b"\xff" * 8 + b"\0" * 16 + b"\xff" * 24
    return b"NES\x1a\x01\x01" + b"\0" * 10 + bytes(program) + tiles.ljust(0x2000, b"\0")

def makeDisk():
    """A PC that writes a text, and then stops"""
    text = b"GameTiger starts from this disk."
    code = bytes([
        0x31, 0xc0, 0x8e, 0xd8, # xor ax, ax; mov ds, ax
        0xbe, 0x14, 0x7c, 0xfc, # mov si, text; cld
        0xac, 0x84, 0xc0, 0x74, 0x06, # next: lodsb; test al, al; jz stop
        0xb4, 0x0e, 0xcd, 0x10, 0xeb, 0xf5, # mov ah, 14; int 16; jmp next
        0xf4, # stop: hlt
    ])
    assert len(code) == 0x14
    return (code + text).ljust(510, b"\0") + b"\x55\xaa" + bytes((4 << 20) - 512) # Small ones are floppy disks

def readGameBoyTest():
    source = (ROOT_DIR / "firmware" / "tests" / "gbgames" / "colortest.h").read_text()
    return bytes(int(value, 16) for value in re.findall(r"0x([0-9a-f]{2})\b", source.split("{", 1)[1]))

def getPitch(path, seconds):
    """Of the last seconds of a recording"""
    # QEMU does not always complete the sizes at the start of the file
    samples = np.frombuffer(path.read_bytes()[44:], np.uint8)
    samples = samples[: len(samples) // 4 * 4].view(np.int16).reshape(-1, 2)[:, 0].astype(float)
    samples = samples[-44100 * seconds:]
    if len(samples) < 44100 * seconds or np.sqrt(np.mean(samples ** 2)) < 100:
        return 0
    spectrum = np.abs(np.fft.rfft(samples * np.hanning(len(samples))))
    return np.argmax(spectrum[20 * seconds:]) / seconds + 20

def testMenu(args):
    with Run("menu", args) as run:
        for i, name in enumerate(HOME):
            if i > 0:
                run.console.press("R")
            run.expect(f"home-{name}", 15)
        run.console.press("R")
        run.expect("home-python")
        run.checkFrameRate()
        run.checkMovement("R")

def testPython(args):
    script = Path(__file__).resolve().parent / "check.py"
    with Run("python", args, [(script, "python/1 Check.py")]) as run:
        run.goTo("python")
        run.console.press("A")
        run.expect("python-list")
        run.console.press("A")
        run.expect("python-game")
        for name, key in (("up", "U"), ("a", "A")):
            run.console.setKey(key, True)
            run.expect(f"python-{name}")
            run.console.setKey(key, False)
        run.expect("python-game")
        run.checkFrameRate()
        time.sleep(1.5) # The console saves once per second
        run.console.restart()
        run.expect("home-python-played", 15, updateAfter=3) # Now with a hint for the last game. The splash screen also rests.
        run.console.press("A")
        run.expect("python-list")
        run.console.press("A")
        run.expect("python-second") # The card has kept the progress

def testGameBoy(args):
    with Run("gameboy", args, [(readGameBoyTest(), "roms/colors.gbc")]) as run:
        run.goTo("gameboy")
        run.console.press("A")
        run.expect("gameboy-list")
        run.console.press("A")
        run.expect("gameboy-colors")
        run.checkFrameRate()
        run.leave()
        run.expect("gameboy-list")

def testNes(args):
    sound = None
    with Run("nes", args, [(makeNesGame(), "roms/tone.nes")], hasSound=True) as run:
        run.goTo("nes")
        run.console.press("A")
        run.expect("nes-list")
        run.console.press("A")
        run.expect("nes-picture")
        run.checkFrameRate()
        sound = run.sound
        time.sleep(1)
        run.console.send("stop") # Writes no more sound
        pitch = getPitch(sound, 2)
        run.console.send("cont")
        if abs(pitch - NES_PITCH) > 6: # The firmware changes it a little, see nesscreen.cpp
            raise Failure(f"Plays a tone of {pitch:.0f} instead of {NES_PITCH:.0f} Hz")
        run.leave()
        run.expect("nes-list")

def testDoom(args):
    """Its pictures are not ours, so this only checks that it runs, and comes back"""
    with Run("doom", args, [(args.doom, "apps/doom.tiger")]) as run:
        run.goTo("doom", ["doom"]) # With its own name and icon
        run.console.press("A") # Copies it
        run.expect("doom-keys")
        for _ in range(2): # The second time without copying it
            run.console.press("A")
            time.sleep(8)
            shown = {run.console.getPicture().tobytes()}
            end = time.monotonic() + 15
            while len(shown) < 20 and time.monotonic() < end: # Its demo moves
                time.sleep(.1)
                shown.add(run.console.getPicture().tobytes())
            if len(shown) < 20:
                raise Failure("Doom does not move")
            run.leave()
            run.expect("home-doom-played", 15)
            run.console.press("A")
            run.expect("doom-keys")

def testPc(args):
    files = [(args.pc, "apps/x86.tiger"), (makeDisk(), "x86/disks/Test.img")]
    with Run("pc", args, files, 1 << 30) as run:
        run.goTo("pc", ["pc"])
        run.console.press("A")
        run.expect("pc-keys")
        run.console.press("A") # The emulator lists the disks itself
        run.expect("pc-list", 15)
        run.console.press("A")
        run.expect("pc-disk", 60, updateAfter=35)

TESTS = {"menu": testMenu, "python": testPython, "gameboy": testGameBoy, "nes": testNes, "doom": testDoom, "pc": testPc}

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", metavar="name", help=", ".join(TESTS))
    parser.add_argument("--firmware", type=Path, default=FIRMWARE)
    parser.add_argument("--doom", type=Path, default=ROOT_DIR / "apps" / "doom" / "build" / "doom.tiger")
    parser.add_argument("--pc", type=Path, default=ROOT_DIR / "apps" / "x86" / "build" / "x86.tiger")
    parser.add_argument("--qemu")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--update", action="store_true")
    args = parser.parse_args()
    for name in args.names:
        if name not in TESTS:
            parser.error(f"There is no test {name}")
    names = args.names or list(TESTS)
    for name, program in (("doom", args.doom), ("pc", args.pc)):
        if name in names and not program.exists():
            if args.names:
                parser.error(f"There is no {program}")
            names.remove(name)
            print(f"{name}: skipped, as there is no {program.name}")
    if args.out:
        args.out.mkdir(parents=True, exist_ok=True)
    card.getTool() # Only once, before the tests need it

    def test(name):
        start = time.monotonic()
        try:
            TESTS[name](args)
            result = "saved" if args.update else "passed"
        except (Failure, RuntimeError, OSError) as error:
            result = f"FAILED: {error}"
        print(f"{name}: {result}, {time.monotonic() - start:.0f} s", flush=True)
        return not result.startswith("FAILED")

    with ThreadPoolExecutor(len(names)) as pool:
        results = list(pool.map(test, names))
    sys.exit(0 if all(results) else 1)

if __name__ == "__main__":
    main()
