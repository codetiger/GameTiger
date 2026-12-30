"""Records the start screen and the home screen of the firmware as a GIF file, for the README.

Usage: record.py [--firmware build/GameTiger-full.uf2] [--output docs/images]

The firmware runs on the emulated chip in tools/emulator, so run `npm ci` there first. The
usual firmware shows only Settings and About: for the programs as well, give it a firmware
that brings them, see tools/bundle.py. The GIF files of the games and the videos are
recorded by tools/record.py in the repositories of Python and Media.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT_DIR = Path(__file__).resolve().parent.parent
EMULATOR_DIR = ROOT_DIR / "tools" / "emulator"
SIZE = (320, 240)
FPS = 25 # GIF files count in 1/100 seconds, and tools/emulator has the same number

# When keys are pressed. The start screen comes first, then all of the home screen.
MENU_SECONDS = 9
MENU_KEYS = ",".join(f"{2.9 + i * .8:.2f}:+R,{2.96 + i * .8:.2f}:-R" for i in range(7)) + f",{MENU_SECONDS}:end"


def readFrames(path):
    data = path.read_bytes()
    size = SIZE[0] * SIZE[1] * 3
    return [Image.frombytes("RGB", SIZE, data[i:i + size]) for i in range(0, len(data) - size + 1, size)]

def saveGif(frames, path, fps=FPS):
    # The same colors for all pictures, so that only changed pixels need space
    samples = frames[::max(len(frames) // 24, 1)]
    sheet = Image.new("RGB", (SIZE[0], SIZE[1] * len(samples)))
    for i, frame in enumerate(samples):
        sheet.paste(frame, (0, i * SIZE[1]))
    palette = sheet.quantize(255, method=Image.Quantize.MEDIANCUT, kmeans=1)
    frames = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=round(1000 / fps), loop=0, optimize=False)
    print(f"{path}: {len(frames) / fps:.0f} seconds, {path.stat().st_size / 1e6:.1f} MB")

def recordMenu(firmware, output):
    elf = firmware.parent / "GameTiger.elf" # The same code, also for a firmware with programs
    if not firmware.exists() or not elf.exists():
        sys.exit(f"There is no {firmware}, or no GameTiger.elf next to it")
    if not (EMULATOR_DIR / "node_modules").exists():
        sys.exit("Run `npm ci` in tools/emulator first")
    with tempfile.TemporaryDirectory() as folder:
        raw = Path(folder) / "frames.raw"
        run(["npx", "tsx", "firmware.ts", firmware.resolve(), elf.resolve(), folder, MENU_KEYS, 300],
            cwd=EMULATOR_DIR, env={**os.environ, "RECORD": str(raw), "QUIET": "1"})
        saveGif(readFrames(raw)[2:], output) # The display is not set up before

def run(command, **options):
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **options)
    if result.returncode != 0:
        sys.exit(result.stdout)

def main():
    parser = argparse.ArgumentParser(description="Record the menus of the firmware as a GIF file")
    parser.add_argument("--firmware", type=Path, default=ROOT_DIR / "build" / "GameTiger.uf2")
    parser.add_argument("--output", type=Path, default=ROOT_DIR / "docs" / "images")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    recordMenu(args.firmware, args.output / "menu.gif")


if __name__ == "__main__":
    main()
