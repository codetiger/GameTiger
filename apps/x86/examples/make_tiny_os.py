#!/usr/bin/env python3
"""Create an original single-sector x86 BIOS text monitor in a raw HDD image.

This real-mode monitor has keyboard commands and no filesystem. It needs a PC
BIOS with INT 10h, 16h and 19h, once the emulator can execute guest code.
"""

from pathlib import Path
import sys

SECTOR_SIZE = 512
DISK_SIZE = 2 * 1024 * 1024
LOAD_ADDRESS = 0x7C00


def boot_sector() -> bytes:
    code = bytearray()
    labels: dict[str, int] = {}
    patches: list[tuple[int, str, str]] = []

    def emit(*values: int) -> None:
        code.extend(values)

    def mark(name: str) -> None:
        if name in labels:
            raise ValueError(f"duplicate label: {name}")
        labels[name] = len(code)

    def mov_si(name: str) -> None:
        emit(0xBE, 0, 0)
        patches.append((len(code) - 2, name, "absolute"))

    def call(name: str) -> None:
        emit(0xE8, 0, 0)
        patches.append((len(code) - 2, name, "relative16"))

    def jump(name: str) -> None:
        emit(0xE9, 0, 0)
        patches.append((len(code) - 2, name, "relative16"))

    def jump_if_equal(name: str) -> None:
        emit(0x74, 0)
        patches.append((len(code) - 1, name, "relative8"))

    # The BIOS loads the first hard-disk sector at physical 0000:7C00.
    emit(0xFA)                    # cli
    emit(0x31, 0xC0)              # xor ax, ax
    emit(0x8E, 0xD8)              # mov ds, ax
    emit(0x8E, 0xC0)              # mov es, ax
    emit(0x8E, 0xD0)              # mov ss, ax
    emit(0xBC, 0x00, 0x7C)        # mov sp, 7C00h
    emit(0xFB)                    # sti
    mov_si("banner")
    call("print")

    mark("prompt")
    mov_si("prompt_text")
    call("print")
    emit(0xB4, 0x00, 0xCD, 0x16)  # mov ah, 0; int 16h (read key)
    emit(0x50)                    # push ax (preserve key across print calls)
    emit(0xB4, 0x0E)              # mov ah, 0Eh (teletype)
    emit(0xBB, 0x07, 0x00)        # mov bx, 7 (page 0, light gray)
    emit(0xCD, 0x10)              # int 10h (echo key)
    mov_si("newline")
    call("print")
    emit(0x58)                    # pop ax
    emit(0x24, 0xDF)              # and al, DFh (ASCII uppercase)
    for key, target in (("H", "help"), ("V", "version"),
                        ("C", "clear"), ("R", "reboot")):
        emit(0x3C, ord(key))      # cmp al, key
        jump_if_equal(target)
    mov_si("unknown_text")
    call("print")
    jump("prompt")

    mark("help")
    mov_si("help_text")
    call("print")
    jump("prompt")
    mark("version")
    mov_si("version_text")
    call("print")
    jump("prompt")
    mark("clear")
    emit(0xB8, 0x03, 0x00)        # mov ax, 0003h
    emit(0xCD, 0x10)              # int 10h (clear by setting text mode)
    jump("prompt")
    mark("reboot")
    emit(0xCD, 0x19)              # int 19h (BIOS bootstrap)
    jump("prompt")               # in case a BIOS returns

    mark("print")
    mark("print_next")
    emit(0xAC)                    # lodsb
    emit(0x84, 0xC0)              # test al, al
    jump_if_equal("print_done")
    emit(0xB4, 0x0E)              # mov ah, 0Eh
    emit(0xBB, 0x07, 0x00)        # mov bx, 7
    emit(0xCD, 0x10)              # int 10h
    jump("print_next")
    mark("print_done")
    emit(0xC3)                    # ret

    strings = {
        "banner": b"Tiger Tiny OS\r\nType H for help.\r\n\0",
        "prompt_text": b"> \0",
        "newline": b"\r\n\0",
        "help_text": b"H help  V version  C clear  R reboot\r\n\0",
        "version_text": b"Tiger Tiny OS 0.1 (BIOS text monitor)\r\n\0",
        "unknown_text": b"Unknown command. Type H.\r\n\0",
    }
    for name, value in strings.items():
        mark(name)
        code.extend(value)

    if len(code) > 446:
        raise ValueError("boot program overlaps the MBR partition table")
    for position, target, kind in patches:
        destination = labels[target]
        if kind == "absolute":
            value = LOAD_ADDRESS + destination
            code[position:position + 2] = value.to_bytes(2, "little")
        elif kind == "relative16":
            value = destination - (position + 2)
            code[position:position + 2] = value.to_bytes(2, "little", signed=True)
        else:
            value = destination - (position + 1)
            code[position] = value.to_bytes(1, "little", signed=True)[0]

    sector = bytearray(SECTOR_SIZE)
    sector[:len(code)] = code
    sector[510:512] = b"\x55\xAA"
    return bytes(sector)


def create_image(path: Path) -> None:
    with path.open("wb") as image:
        image.write(boot_sector())
        image.seek(DISK_SIZE - 1)
        image.write(b"\0")
    print(f"Created {path} ({DISK_SIZE // 1024} KiB)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: make_tiny_os.py output.img")
    create_image(Path(sys.argv[1]))
