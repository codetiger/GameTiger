"""Makes an image of a microSD card for the emulator, and copies files to it.

Usage: card.py card.img [file ...]     Creates the image if there is none. Each file goes to
                                       the folder of its type, such as roms or python.
       card.py card.img file=folder/name     For another place on the card
       card.py card.img --size 64M     The size of a new image: M or G, default 4G
       card.py card.img --list
       card.py card.img --get saves/game.sav copy.sav

An image takes as much space as its files. Needs a C and C++ compiler.
"""
import argparse
import os
import subprocess
import sys
import unicodedata
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIRMWARE = HERE.parent.parent / "firmware"
BUILD = HERE / "build"
FOLDERS = {
    ".py": "python", ".game": "python", ".gb": "roms", ".gbc": "roms", ".nes": "roms",
    ".tiger": "apps", ".gtv": "videos", ".img": "x86/disks", ".iso": "x86/disks",
}

def getTool():
    """Builds card.cpp, if something has changed"""
    tool = BUILD / "card"
    fatFs = FIRMWARE / "third_party" / "fatfs"
    sources = [HERE / "card.cpp", *fatFs.glob("*.[ch]")]
    if tool.exists() and all(source.stat().st_mtime < tool.stat().st_mtime for source in sources):
        return tool
    BUILD.mkdir(exist_ok=True)
    objects = []
    for name in ("ff", "ffunicode"):
        objects.append(BUILD / f"{name}.o")
        subprocess.run([os.environ.get("CC", "cc"), "-O2", "-DFF_USE_MKFS=1", "-c", fatFs / f"{name}.c", "-o", objects[-1]], check=True)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-Wall", "-D_FILE_OFFSET_BITS=64", "-DFF_USE_MKFS=1",
        "-I", FIRMWARE / "third_party", HERE / "card.cpp", *objects, "-o", tool], check=True)
    return tool

def isAttached(image):
    """Whether macOS has this image open as a disk. Two writers would destroy its files."""
    if sys.platform != "darwin":
        return False
    images = subprocess.run(["hdiutil", "info"], capture_output=True, text=True).stdout
    path = str(Path(image).resolve())
    return any(line.startswith("image-path") and line.split(":", 1)[1].strip() == path for line in images.splitlines())

def checkFree(image):
    if isAttached(image):
        raise SystemExit(f"{image} is open as a disk in macOS. Eject it first.")

def parseSize(text):
    size = int(text[:-1]) * {"M": 1 << 20, "G": 1 << 30}[text[-1].upper()]
    if size & (size - 1) or size < 64 << 20:
        raise ValueError # The card of QEMU only has such sizes
    return size

def create(image, size=4 << 30):
    subprocess.run([getTool(), "new", image, str(size // 512)], check=True)

def add(image, file, path=None):
    if path is None:
        folder = FOLDERS.get(Path(file).suffix.lower())
        if folder is None:
            raise SystemExit(f"Not a type of file that the console knows: {file}")
        path = f"{folder}/{Path(file).name}"
    # macOS stores letters like ä as two characters
    subprocess.run([getTool(), "add", image, file, "/" + unicodedata.normalize("NFC", path).strip("/")], check=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image")
    parser.add_argument("files", nargs="*", metavar="file[=folder/name]")
    parser.add_argument("--size", type=parseSize, default=4 << 30, help="a power of two, at least 64M")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--get", nargs=2, metavar=("path-on-card", "file"))
    args = parser.parse_args()
    checkFree(args.image)
    if not Path(args.image).exists():
        if args.list or args.get:
            parser.error(f"There is no {args.image}")
        create(args.image, args.size)
        print(f"Created {args.image}")
    for file in args.files:
        # A name may contain the character itself
        source, _, path = (file, "", None) if Path(file).exists() else file.partition("=")
        if not Path(source).is_file():
            parser.error(f"There is no file {source}")
        add(args.image, source, path or None)
        print(f"Added {source}")
    if args.get:
        subprocess.run([getTool(), "get", args.image, "/" + args.get[0].strip("/"), args.get[1]], check=True)
    if args.list:
        subprocess.run([getTool(), "list", args.image], check=True)

if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
