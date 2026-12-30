"""Puts programs (.tiger files) into the flash of a firmware, so that it needs no card for them.

Usage: bundle.py firmware.uf2 [--apps apps.json] [--output out.uf2] [--cache folder]

Without --apps it writes the empty table, which the usual firmware has: the build of the
firmware runs it so. With --apps it fetches the programs that the file lists, and writes
a firmware with them:

    {"apps": [
        {"repo": "https://github.com/GameTiger-console/micropython"},    the latest release
        {"repo": "https://github.com/GameTiger-console/doom", "release": "v1.0.0"},
        {"path": "my-program.tiger"}                                     a file, relative to apps.json
    ]}

A release has to bring one .tiger file, or "file" names it. GITHUB_TOKEN is used if it is
set, as GitHub limits requests without one. The files stay in --cache, by release.

The programs go into the free part of the firmware's area, and the rest to the end of the
slot, which then ends earlier, see AppBundle in sdk/src/engine/applink.h. A firmware with
large programs therefore has less space for games from the card.
"""
import argparse
import itertools
import json
import os
import struct
import sys
import urllib.request
import zlib
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent

# sdk/src/engine/applink.h
FLASH_START = 0x10000000
APP_ADDRESS = 0x10200000
APP_SLOT_END = 0x106E0000
APP_BUNDLE_ADDRESS = 0x1017F000
APP_BUNDLE_MAGIC = 0x444E4254
APP_BUNDLE_MAX = 16
APP_MAGIC = 0x50414754
APP_VERSION = 3
APP_HEADER_SIZE = 256
APP_INFO_MAGIC = 0x4E4F4349
SECTOR = 4096
BLOCK = 65536

UF2_MAGIC = (0x0A324655, 0x9E5D5157, 0x0AB16F30)
UF2_FAMILY = 0x2000  # The flag for a family id
UF2_PAYLOAD = 256


def readUf2(path):
    """The pages of a UF2 file by address, and its family id"""
    data = Path(path).read_bytes()
    pages, family = {}, None
    for start in range(0, len(data), 512):
        block = data[start:start + 512]
        magic0, magic1, flags, address, size, _, _, familyId = struct.unpack("<8I", block[:32])
        if (magic0, magic1) != UF2_MAGIC[:2] or struct.unpack("<I", block[508:512])[0] != UF2_MAGIC[2]:
            sys.exit(f"{path} is not a UF2 file")
        if size != UF2_PAYLOAD or address % UF2_PAYLOAD:
            sys.exit(f"{path} has blocks of another size")
        pages[address] = block[32:32 + size]
        family = familyId if flags & UF2_FAMILY else family
    return pages, family


def writeUf2(path, pages, family):
    addresses = sorted(pages)
    with open(path, "wb") as file:
        for number, address in enumerate(addresses):
            header = struct.pack("<8I", *UF2_MAGIC[:2], UF2_FAMILY, address, UF2_PAYLOAD, number, len(addresses), family)
            file.write(header + pages[address].ljust(476, b"\0") + struct.pack("<I", UF2_MAGIC[2]))


def addData(pages, address, data):
    """Whole sectors, so that nothing old stays in them"""
    data = data + b"\xff" * (-len(data) % SECTOR)
    for offset in range(0, len(data), UF2_PAYLOAD):
        pages[address + offset] = data[offset:offset + UF2_PAYLOAD]


def checkProgram(name, data):
    """The header and the entry of the menu of a .tiger file. Returns its name and the size
    that is copied to the slot."""
    if len(data) < APP_HEADER_SIZE:
        sys.exit(f"{name} is not a program for GameTiger")
    magic, version, address, size, checksum, infoSize = struct.unpack("<6I", data[:24])
    if magic != APP_MAGIC:
        sys.exit(f"{name} is not a program for GameTiger")
    if version != APP_VERSION or address != APP_ADDRESS:
        sys.exit(f"{name} is of version {version}, and this firmware needs {APP_VERSION}: it needs a newer release")
    if len(data) != size + infoSize or zlib.crc32(data[APP_HEADER_SIZE:size]) != checksum:
        sys.exit(f"{name} is damaged")
    if struct.unpack("<I", data[size:size + 4])[0] != APP_INFO_MAGIC:
        sys.exit(f"{name} has no entry for the menu")
    return data[24:48].split(b"\0")[0].decode(), size


def request(url, accept):
    headers = {"Accept": accept, "User-Agent": "GameTiger-bundle"}
    if os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60) as response:
        return response.read()


def fetch(entry, base, cache):
    """The .tiger file of an entry of apps.json: where it comes from, and its path"""
    if not isinstance(entry, dict) or ("path" in entry) == ("repo" in entry):
        sys.exit(f"Each entry of the list needs either \"repo\" or \"path\": {entry}")
    if "path" in entry:
        path = (base / entry["path"]).resolve()
        if not path.is_file():
            sys.exit(f"There is no {path}")
        return path.name, path
    repo = entry["repo"].rstrip("/").removesuffix(".git")
    parts = repo.split("/")
    if len(parts) < 2 or "github.com" not in repo:
        sys.exit(f"{repo} is not a repository on GitHub")
    owner, name = parts[-2], parts[-1]
    release = entry.get("release", "latest")
    url = f"https://api.github.com/repos/{owner}/{name}/releases/" + ("latest" if release == "latest" else "tags/" + release)
    try:
        info = json.loads(request(url, "application/vnd.github+json"))
    except OSError as error:
        sys.exit(f"Cannot find the release {release} of {repo}: {error}")
    assets = [asset for asset in info.get("assets", []) if asset["name"] == entry.get("file", asset["name"]) and asset["name"].endswith(".tiger")]
    if len(assets) != 1:
        sys.exit(f"The release {info.get('tag_name', release)} of {repo} has {len(assets)} .tiger files" + (", name one with \"file\"" if assets else ""))
    asset = assets[0]
    cached = cache / f"{owner}-{name}-{info['tag_name']}-{asset['name']}"
    if not cached.is_file():
        print(f"Fetching {asset['name']} {info['tag_name']} from {repo}")
        cache.mkdir(parents=True, exist_ok=True)
        try:
            cached.write_bytes(request(asset["url"], "application/octet-stream"))
        except OSError as error:
            sys.exit(f"Cannot fetch {asset['name']} of {repo}: {error}")
    return f"{asset['name']} {info['tag_name']}", cached


def place(programs, firmwareEnd):
    """Fills the free part of the firmware's area as much as possible, and puts the rest
    at the end of the slot. Returns the address of each program, and the end of the slot."""
    free = APP_BUNDLE_ADDRESS - firmwareEnd
    sizes = [len(data) + (-len(data) % SECTOR) for _, data in programs]
    best = ()
    for count in range(len(programs), 0, -1):
        for chosen in itertools.combinations(range(len(programs)), count):
            if sum(sizes[i] for i in chosen) <= free and sum(sizes[i] for i in chosen) > sum(sizes[i] for i in best):
                best = chosen
    addresses = [0] * len(programs)
    address = firmwareEnd
    for i in best:
        addresses[i], address = address, address + sizes[i]
    rest = [i for i in range(len(programs)) if i not in best]
    behind = sum(sizes[i] for i in rest)
    slotEnd = APP_SLOT_END - (behind + (-behind % BLOCK))
    address = slotEnd
    for i in rest:
        addresses[i], address = address, address + sizes[i]
    return addresses, slotEnd


def bundle(pages, apps, base, cache):
    programs, names = [], set()
    for entry in apps:
        source, path = fetch(entry, base, cache)
        data = path.read_bytes()
        name, size = checkProgram(source, data)
        if name in names:
            sys.exit(f"{name} is twice in the list")
        names.add(name)
        programs.append((source, data, name, size))
    if len(programs) > APP_BUNDLE_MAX:
        sys.exit(f"A firmware can bring up to {APP_BUNDLE_MAX} programs")
    firmware = [address for address in pages if address < APP_BUNDLE_ADDRESS]
    firmwareEnd = (max(firmware) + UF2_PAYLOAD + SECTOR - 1) // SECTOR * SECTOR
    addresses, slotEnd = place([(p[0], p[1]) for p in programs], firmwareEnd)

    # Each program has to fit into the slot, in front of its last block
    slotBlocks = (slotEnd - APP_ADDRESS) // BLOCK
    for source, data, name, size in programs:
        blocks = (size + BLOCK - 1) // BLOCK
        if blocks + 1 > slotBlocks:
            sys.exit(f"The slot is too small for {name}: leave out other programs")
    for (source, data, name, size), address in zip(programs, addresses):
        addData(pages, address, data)
        where = "in the firmware's area" if address < APP_BUNDLE_ADDRESS else "behind the slot"
        # A program can keep games behind itself, in front of the last two blocks
        free = (slotBlocks - 2 - (size + BLOCK - 1) // BLOCK) * BLOCK
        print(f"{name}: {source}, {len(data) // 1024} KB at 0x{address:08x} {where}, {max(free, 0) // 1024} KB free behind it in the slot")
    print(f"The slot has {slotBlocks * BLOCK // 1024} KB of {(APP_SLOT_END - APP_ADDRESS) // 1024} KB")
    return [(address, len(p[1])) for p, address in zip(programs, addresses)], slotEnd


def main():
    parser = argparse.ArgumentParser(description="Put programs into the flash of a firmware")
    parser.add_argument("firmware", type=Path, help="GameTiger.uf2")
    parser.add_argument("--apps", type=Path, help="apps.json with the programs")
    parser.add_argument("--output", type=Path, help="the new firmware, by default the same file")
    parser.add_argument("--cache", type=Path, help="for the fetched files (default: apps next to the output)")
    args = parser.parse_args()
    pages, family = readUf2(args.firmware)
    table = pages.get(APP_BUNDLE_ADDRESS, b"")
    if len(table) >= 8 and struct.unpack("<2I", table[:8]) != (APP_BUNDLE_MAGIC, 0) and table[:4] != b"\xff" * 4:
        sys.exit(f"{args.firmware} already brings programs: give it the firmware without them")
    for address in list(pages):
        if address >= APP_BUNDLE_ADDRESS and address < APP_BUNDLE_ADDRESS + SECTOR or address >= APP_ADDRESS:
            del pages[address] # An earlier table or bundle
    if any(address >= APP_BUNDLE_ADDRESS for address in pages):
        sys.exit(f"{args.firmware} writes behind the firmware's area")
    entries, slotEnd = [], APP_SLOT_END
    output = args.output or args.firmware
    if args.apps:
        apps = json.loads(args.apps.read_text()).get("apps", [])
        entries, slotEnd = bundle(pages, apps, args.apps.resolve().parent, args.cache or output.resolve().parent / "apps")
    table = struct.pack("<4I", APP_BUNDLE_MAGIC, len(entries), slotEnd, 0)
    table += b"".join(struct.pack("<2I", *entry) for entry in entries).ljust(8 * APP_BUNDLE_MAX, b"\0")
    addData(pages, APP_BUNDLE_ADDRESS, table)
    writeUf2(output, pages, family)
    print(f"{output}: {len(entries)} programs" if args.apps else f"{output}: with the empty table")


if __name__ == "__main__":
    main()
