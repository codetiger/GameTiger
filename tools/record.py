"""Records the screens of the firmware as GIF files, for the README.

Usage: record.py [name ...]    (default: all of them)
       record.py python/game.py [--from 0] [--to 10] [--level 1] [--seed 1]

The games run in the simulator, see tools/simulator.sh. A computer player from
tools/players presses the keys. A game without one only runs by itself. The menus
come from the real firmware in the folder build, on the emulated chip in tools/emulator.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT_DIR = Path(__file__).resolve().parent.parent
PLAYER_DIR = ROOT_DIR / "tools" / "players"
EMULATOR_DIR = ROOT_DIR / "tools" / "emulator"
SIZE = (320, 240)
FPS = 25 # GIF files count in 1/100 seconds, and tools/emulator has the same number

# name: (script, level, first and last second, seed for the random numbers). The same seed
# can give another game on another system.
GAMES = {
    "blocks": ("blocks.py", 1, 20, 32, 1),
    "garden-snake": ("garden_snake.py", 3, 14, 26, 1),
    "2048": ("2048.py", 1, 30, 42, 1),
    "minesweeper": ("minesweeper.py", 2, 0, 14, 1),
    "ninja-frog": ("ninja_frog.py", 1, 0, 12, 1),
    "tic-tac-toe": ("tic_tac_toe.py", 1, 0, 10.5, 3),
}
# When keys are pressed. The start screen comes first, then all of the home screen.
MENU_SECONDS = 9
MENU_KEYS = ",".join(f"{2.9 + i * .8:.2f}:+R,{2.96 + i * .8:.2f}:-R" for i in range(7)) + f",{MENU_SECONDS}:end"


def readFrames(path):
    data = path.read_bytes()
    size = SIZE[0] * SIZE[1] * 3
    return [Image.frombytes("RGB", SIZE, data[i:i + size]) for i in range(0, len(data) - size + 1, size)]

def saveGif(frames, path):
    # The same colors for all pictures, so that only changed pixels need space
    samples = frames[::max(len(frames) // 24, 1)]
    sheet = Image.new("RGB", (SIZE[0], SIZE[1] * len(samples)))
    for i, frame in enumerate(samples):
        sheet.paste(frame, (0, i * SIZE[1]))
    palette = sheet.quantize(255, method=Image.Quantize.MEDIANCUT, kmeans=1)
    frames = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=1000 // FPS, loop=0, optimize=False)
    print(f"{path}: {len(frames) / FPS:.0f} seconds, {path.stat().st_size / 1e6:.1f} MB")

def recordGame(script, level, start, end, seed, output):
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        text = script.read_text()
        player = PLAYER_DIR / script.name
        if player.exists() and script.parent == ROOT_DIR / "python":
            text, count = re.subn(r"\nrun\(\w+\)\s*$", lambda _: "\n" + player.read_text(), text)
            if count != 1:
                sys.exit(f"{script} has to end with run(...)")
        (folder / script.name).write_text(text)
        pictures = script.with_suffix(".pic")
        if pictures.exists():
            shutil.copy(pictures, folder)
        raw = folder / "frames.raw"
        run([ROOT_DIR / "firmware/simulator/build/simulator", folder / script.name, "--level", level, "--seed", seed,
             "--record", raw, start, end, FPS])
        saveGif(readFrames(raw), output)

def recordMenu(output):
    build = ROOT_DIR / "build"
    if not (build / "GameTiger.uf2").exists() or not (EMULATOR_DIR / "node_modules").exists():
        sys.exit("The menu needs the firmware in the folder build, and `npm ci` in tools/emulator")
    with tempfile.TemporaryDirectory() as folder:
        raw = Path(folder) / "frames.raw"
        run(["npx", "tsx", "firmware.ts", build / "GameTiger.uf2", build / "GameTiger.elf", folder, MENU_KEYS, 300],
            cwd=EMULATOR_DIR, env={**os.environ, "RECORD": str(raw), "QUIET": "1"})
        saveGif(readFrames(raw)[2:], output) # The display is not set up before

def run(command, **options):
    result = subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **options)
    if result.returncode != 0:
        sys.exit(result.stdout)

def main():
    parser = argparse.ArgumentParser(description="Record the screens of the firmware as GIF files")
    parser.add_argument("names", nargs="*", help="menu, " + ", ".join(GAMES) + ", or a script (default: all)")
    parser.add_argument("--from", dest="start", type=float, default=0, help="first second of a script")
    parser.add_argument("--to", dest="end", type=float, default=10, help="last second of a script")
    parser.add_argument("--level", type=int, default=1, help="level of a script")
    parser.add_argument("--seed", type=int, default=1, help="another number gives another game of a script")
    parser.add_argument("--output", type=Path, default=ROOT_DIR / "docs" / "images")
    args = parser.parse_args()
    names = args.names or ["menu", *GAMES]
    for name in names:
        if name != "menu" and name not in GAMES and not Path(name).is_file():
            parser.error("unknown name: " + name)
    args.output.mkdir(parents=True, exist_ok=True)
    if names != ["menu"]:
        run([ROOT_DIR / "tools" / "simulator.sh", "--build"])

    def record(name):
        if name == "menu":
            recordMenu(args.output / "menu.gif")
        elif name in GAMES:
            script, *options = GAMES[name]
            recordGame(ROOT_DIR / "python" / script, *options, args.output / (name + ".gif"))
        else:
            script = Path(name).resolve()
            recordGame(script, args.level, args.start, args.end, args.seed, args.output / (script.stem + ".gif"))

    with ThreadPoolExecutor(4) as pool:
        list(pool.map(record, names))


if __name__ == "__main__":
    main()
