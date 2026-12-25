"""Prepare PNG pictures for a game in Python.

Usage: pictures.py game.pictures            Writes game.pic, for the simulator
       pictures.py game.pictures --pack     Also puts game.py and the pictures into
                                            game.game, a single file for the SD card

Each line of the list game.pictures has a name for the game, a PNG file, and the width
and height of one frame. Without a size, the whole file is one frame. The files are
searched from the folder of the list. The frames are read from left to right, and then
row by row. Several lines with the same name add their frames to one sheet. For example:

    # name   file             width height
    hero     hero/run.png     32    32
    sky      sky.png

Transparent borders are left out, but the game does not notice that.
"""
import argparse
import struct
import sys
from pathlib import Path

from PIL import Image

HEADER = struct.Struct("<III")
SHEET = struct.Struct("<16s8HII")  # As in firmware/src/python/pictures.h
MAX_COLORS = 255


def readList(path):
    """Returns the frames of each name, as RGBA images."""
    sheets = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        words = line.split("#")[0].split()
        if not words:
            continue
        where = f"{path.name}, line {number}: "
        if len(words) not in (2, 4) or not all(word.isdigit() for word in words[2:]):
            sys.exit(where + "expected a name, a file, and the width and height of a frame")
        if len(words[0].encode()) > 15:
            sys.exit(where + "names have up to 15 letters")
        image = Image.open(path.parent / words[1]).convert("RGBA")
        width, height = (int(words[2]), int(words[3])) if len(words) == 4 else image.size
        if not (0 < width <= 320 and 0 < height <= 240):
            sys.exit(where + "a frame has up to 320 x 240 pixels")
        if image.width % width or image.height % height:
            sys.exit(where + f"{image.width} x {image.height} pixels cannot be divided into frames of {width} x {height}")
        frames = sheets.setdefault(words[0], [])
        for y in range(0, image.height, height):
            for x in range(0, image.width, width):
                frames.append(image.crop((x, y, x + width, y + height)))
        if any(frame.size != frames[0].size for frame in frames):
            sys.exit(where + "all frames of a name need the same size")
    if not sheets:
        sys.exit(f"{path.name} has no pictures")
    return sheets


def toDisplay(color):
    return color[0] >> 3 | color[1] >> 2 << 5 | color[2] >> 3 << 11


def convert(name, frames):
    """Returns the numbers for the sheet, its colors and its pixels."""
    # Pixels are drawn or not, nothing in between
    solid = [frame.getchannel("A").point(lambda alpha: 255 if alpha >= 128 else 0) for frame in frames]
    boxes = [mask.getbbox() for mask in solid if mask.getbbox()]
    if not boxes:
        sys.exit(f"{name} is empty")
    box = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
    width, height = box[2] - box[0], box[3] - box[1]

    strip = Image.new("RGB", (width, height * len(frames)))
    for i, frame in enumerate(frames):
        strip.paste(frame.convert("RGB").crop(box), (0, i * height))
    if len(strip.getcolors(strip.width * strip.height)) > MAX_COLORS:
        print(f"{name}: reduced to {MAX_COLORS} colors")
        strip = strip.quantize(MAX_COLORS, dither=Image.Dither.NONE).convert("RGB")
    colors, pixels = [0], bytearray()
    numbers = {}
    data = strip.tobytes()
    masks = b"".join(mask.crop(box).tobytes() for mask in solid)
    for i, mask in enumerate(masks):
        if not mask:
            pixels.append(0)
            continue
        color = toDisplay(data[i * 3:i * 3 + 3])
        if color not in numbers:
            numbers[color] = len(colors)
            colors.append(color)
        pixels.append(numbers[color])
    return (*frames[0].size, box[0], box[1], width, height, len(frames), len(colors)), colors, bytes(pixels)


def build(sheets):
    position = HEADER.size + SHEET.size * len(sheets)
    table, data = b"", b""
    for name, frames in sheets.items():
        numbers, colors, pixels = convert(name, frames)
        part = struct.pack(f"<{len(colors)}H", *colors) + pixels
        part += b"\0" * (-len(part) % 4)
        table += SHEET.pack(name.encode(), *numbers, position, position + 2 * len(colors))
        position += len(part)
        data += part
    data += b"\0" * 512  # See colors in pictures.h
    position += 512
    return HEADER.pack(int.from_bytes(b"GTP1", "little"), position, len(sheets)) + table + data


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("list", type=Path, help="the list of pictures, game.pictures")
    parser.add_argument("--pack", action="store_true", help="also write game.game for the SD card")
    options = parser.parse_args()
    pictures = build(readList(options.list))
    output = options.list.with_suffix(".pic")
    output.write_bytes(pictures)
    print(f"{output}: {len(pictures)} bytes")
    if options.pack:
        script = options.list.with_suffix(".py").read_bytes()
        script += b"\0" * (4 - len(script) % 4)
        output = options.list.with_suffix(".game")
        output.write_bytes(script + pictures)
        print(f"{output}: {len(script) + len(pictures)} bytes")


if __name__ == "__main__":
    main()
