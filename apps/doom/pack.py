#!/usr/bin/env python3
"""Makes a .tiger file, which the GameTiger firmware starts from the microSD card.

Usage: pack.py program.bin output.tiger [data file and its address]...

The program is linked to 0x10200000. Its first 256 bytes, which are for the boot
stage of the SDK, are replaced by the header in firmware/src/engine/applink.h.
"""

import struct
import sys
import zlib

ADDRESS = 0x10200000
HEADER_SIZE = 256
MAX_SIZE = 5111808 - 65536  # Without the last block of the slot
KEYS = "\n".join([
    "Arrows\tWalk and turn",
    "A\tShoot, Enter",
    "B\tOpen doors, Back",
    "B + arrows\tRun, step aside",
    "Select\tNext weapon",
    "Select + B\tMap",
    "Start\tMenu, Save",
    "Hold Select\tLeave the game",
])


def main():
    if len(sys.argv) < 3 or len(sys.argv) % 2 == 0:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        data = bytearray(file.read())
    for path, address in zip(sys.argv[3::2], sys.argv[4::2]):
        offset = int(address, 0) - ADDRESS
        if offset < len(data):
            sys.exit(f"{path} would overwrite what is in front of it, which ends at {ADDRESS + len(data):#x}")
        data += b"\xff" * (offset - len(data))
        with open(path, "rb") as file:
            data += file.read()
    if len(data) > MAX_SIZE:
        sys.exit(f"{len(data)} bytes are too many, there is space for {MAX_SIZE}")
    stack, start = struct.unpack_from("<II", data, HEADER_SIZE)
    if not (0x20000000 < stack <= 0x20042000 and ADDRESS < start < ADDRESS + len(data)):
        sys.exit("The program is not linked to the slot for games")
    keys = KEYS.encode("ascii")
    header = struct.pack("<5I236s", 0x50414754, 1, ADDRESS, len(data), zlib.crc32(data[HEADER_SIZE:]), keys)
    if len(header) != HEADER_SIZE or len(keys) >= 236:
        sys.exit("The text for the keys is too long")
    data[:HEADER_SIZE] = header
    with open(sys.argv[2], "wb") as file:
        file.write(data)
    print(f"{sys.argv[2]}: {len(data)} bytes")


if __name__ == "__main__":
    main()
