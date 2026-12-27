#!/usr/bin/env python3
"""Pack a GameTiger x86 binary into the .tiger app slot format."""
import pathlib
import struct
import sys
import zlib

ADDRESS = 0x10200000
HEADER_SIZE = 256
MAX_SIZE = 4864 * 1024 - 64 * 1024
KEYS = ("Arrows\tChoose a key\nA\tPress the key\nB\tDelete\nStart\tEnter\n"
        "Select\tKeyboard, mouse\nHold Select\tLeave")


def pack(source: pathlib.Path, target: pathlib.Path) -> None:
    data = bytearray(source.read_bytes())
    if len(data) < HEADER_SIZE + 8 or len(data) > MAX_SIZE:
        raise ValueError("binary does not fit the application slot")
    stack, start = struct.unpack_from("<II", data, HEADER_SIZE)
    if not (0x20000000 < stack <= 0x20042000 and ADDRESS < start < ADDRESS + len(data)):
        raise ValueError("binary is not linked to the application slot")
    keys = KEYS.encode("ascii")
    if len(keys) >= 236:
        raise ValueError("key help exceeds header")
    data[:HEADER_SIZE] = struct.pack("<5I236s", 0x50414754, 1, ADDRESS,
                                     len(data), zlib.crc32(data[HEADER_SIZE:]), keys)
    target.write_bytes(data)
    print(f"{target}: {len(data)} bytes")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: pack.py program.bin output.tiger")
    pack(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]))
