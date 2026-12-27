#!/usr/bin/env python3
"""Turn tests of https://github.com/SingleStepTests/80386 (v1_ex_real_mode) into the input of cpu_test.

Usage: singlestep.py folder count output.bin    (count: tests of each file)
The tests were recorded from a real 386EX. They and 80386.csv say which results are not defined.
"""
import csv
import gzip
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

REGISTERS = 20


def chunks(data, start, end):
    while start < end:
        kind, size = data[start:start + 4], struct.unpack_from("<I", data, start + 4)[0]
        yield kind, start + 8, start + 8 + size
        start += 8 + size


def registers(data, start, values):
    mask = struct.unpack_from("<I", data, start)[0]
    values = list(values)
    for i in range(REGISTERS):
        if mask >> i & 1:
            start += 4
            values[i] = struct.unpack_from("<I", data, start)[0]
    return values


def convert(arguments):
    path, count, revoked, flags = arguments
    data = gzip.open(path).read()
    general = [0xffffffff] * REGISTERS
    general[17] = flags | 0xffff0000
    out = []
    for kind, start, end in chunks(data, 0, len(data)):
        if kind == b"RM32": general = [a & b for a, b in zip(general, registers(data, start, [0xffffffff] * REGISTERS))]
        if kind != b"TEST" or len(out) == count: continue
        before = after = [0] * REGISTERS
        mask, memory, flags_at = general, {b"INIT": b"", b"FINA": b""}, 0xffffffff
        isRevoked = False
        for part, first, last in chunks(data, start + 4, end):
            if part in memory:
                for name, a, b in chunks(data, first, last):
                    if name == b"RG32":
                        if part == b"INIT": before = after = registers(data, a, before)
                        else: after = registers(data, a, before)
                    elif name == b"RM32": mask = [x & y for x, y in zip(mask, registers(data, a, [0xffffffff] * REGISTERS))]
                    elif name == b"RAM ": memory[part] = data[a + 4:b]
            elif part == b"EXCP": flags_at = struct.unpack_from("<BI", data, first)[1]
            elif part == b"HASH": isRevoked = data[first:last].hex() in revoked
        if isRevoked: continue
        name = path.name.split(".MOO")[0]
        # What a port without a device returns, the flags after AAM 0, and a jump into itself
        if name == "66E5" or (name == "D4" and flags_at != 0xffffffff) or (name.startswith("660F8") and before[16] == after[16]): continue
        first, last = memory[b"INIT"], memory[b"FINA"]
        out.append(struct.pack("<16s61IHH", name.encode(), *before, *after, *mask, flags_at, len(first) // 5, len(last) // 5) + first + last)
    return b"".join(out)


if __name__ == "__main__":
    folder, count = Path(sys.argv[1]), int(sys.argv[2])
    listed = folder.parent / "revocation_list.txt"
    revoked = set(listed.read_text().split()) if listed.exists() else set()
    masks = {}
    for row in csv.DictReader(open(folder.parent / "80386.csv")):
        masks[row["op"] + ("." + row["ex"] if row["ex"] else "")] = int(row["f_umask"] or "0xffff", 16)
    jobs = []
    for path in sorted(folder.glob("*.MOO.gz")):
        name = path.name.split(".MOO")[0]
        for prefix in ("67", "66"):
            if len(name.split(".")[0]) > 2: name = name.removeprefix(prefix)
        jobs.append((path, count, revoked, masks.get(name, masks.get(name.split(".")[0], masks.get(name + ".0", 0xffff)))))
    with ProcessPoolExecutor(6) as pool, open(sys.argv[3], "wb") as output:
        for part in pool.map(convert, jobs): output.write(part)
