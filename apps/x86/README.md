# PC emulator

This runs old PC systems, such as MS-DOS, also with graphics and a mouse, [BasicLinux](https://distro.ibiblio.org/baslinux/) with a 32-bit kernel, and [ELKS](https://github.com/ghaerr/elks), a small Linux for 16-bit PCs. It is a separate `.tiger` program in the same slot as Doom: it sets up the display and the buttons on its own, uses the SD driver of the firmware, and returns to it through the watchdog note.

The emulated machine is a PC AT:

- An 80386 with everything that systems use: protected mode, paging, tasks and the virtual 8086 mode. There is no coprocessor, so systems have to calculate with floating point on their own, as Linux can. The debug registers exist, but breakpoints have no effect. It also has `BSWAP`, `XADD` and `CMPXCHG` of the 486, as even BasicLinux uses them by mistake, but nothing newer.
- 4 MB of memory, in a file on the card. Less than 200 KB of it are in the memory of the console at a time. Pages that are often read but not changed are also copied to the flash behind this program, which is much faster than the card.
- A VGA card with 256 KB: text with 80 x 25 characters, and the graphics modes of the BIOS up to 640 x 480 with 16 colors or 320 x 200 with 256. Programs that set up other modes with the registers, such as mode X, can look wrong.
- A PS/2 mouse, through its port and through the BIOS
- A keyboard, one IDE disk, the timer, both interrupt controllers, and a clock that starts at noon of January 1, 2026 each time, as the console has none. There is a floppy drive as well, which is always empty, as MS-DOS does not start on a PC without one. There is no sound, serial port, network or PCI.

## Using it

Copy `x86.tiger` to the folder `apps` on the SD card. The console finds it there on its own.
Place raw `.img` files of bootable hard disks in `/x86/disks` on the SD card.
The entry *386 Emulator* of the main firmware lists them, in the same list as
the games of the other emulators. B goes back to the menu. Opening an image
copies `x86.tiger` to the flash, unless it is still there, shows the keys, and
starts the application with the CRC-32 of the path of the image in a watchdog
register (`firmware/src/engine/applink.h`). When the application ends, the list
opens again.

Images of floppy disks with 360 KB to 2.88 MB work as well. **Changes are written to the image**, so keep a copy, and shut the system down as on a real PC (`shutdown` or `sync` in ELKS).

| Key | With the keyboard | Without it |
|---|---|---|
| Arrows | Choose a key | Arrows |
| A | Press the key. Shift, Ctrl, Alt and Fn stay until the next one. | Enter |
| B | Delete | Delete |
| Start | Enter | Space |
| Select | Hide the keyboard | Show the keyboard |
| Hold Select | Leave | Leave |

Once a program or driver uses the mouse, *Select* also switches to it, between hiding and showing the keyboard. Programs with graphics start with it:

| Key | With the mouse |
|---|---|
| Arrows | Move the pointer, faster after a moment |
| A, B | Left and right button |
| Start | Zoom in or out |
| Select | Use the arrows as keys again |

The display has 320 x 240 pixels, so larger pictures are shown with half their size. The zoom shows a part with the real size, which follows the pointer.

`Fn` changes the upper three rows of the keyboard until the next key: F1 to F12, Insert, Delete, Home, End, Page Up and Page Down.

With the keyboard, 40 of the 80 columns and the lines around the cursor are visible, with larger letters. Without it, the whole screen is.

When leaving, *Start* goes back to the PC, and *Go on from here next time* keeps the memory in `/x86/tmp/ram.bin`. The next start of the same image then goes on at the same place, unless the image was changed in between.

## Building

```sh
PICO_SDK_PATH=/path/to/pico-sdk ./build.sh   # writes build/x86.tiger, for the folder apps on the card
tests/run.sh                                 # on the computer
```

`tests/boot_test.cpp` can also start an image on the computer, and type into it:

```sh
c++ -std=c++17 -O2 -Isrc -I../../firmware/third_party -I../../firmware/src -I../../firmware/assets tests/boot_test.cpp -o /tmp/boot
/tmp/boot elks.img 60 "login:" root
```

In real mode, the CPU gives the same results as a real 386EX in all but 27 of 1.76 million tests. Those are rare cases, such as a stack that wraps around in the middle of `PUSHA`. To check that again, download [these tests](https://github.com/SingleStepTests/80386) (600 MB):

```sh
python3 tests/singlestep.py folder 1000 /tmp/tests.bin && tests/run.sh /tmp/tests.bin
```

Protected mode was checked with [test386.asm](https://github.com/barotto/test386.asm), which passes completely.

## How it works

| File | Contents |
|---|---|
| `cpu.cpp`, `cpu_memory.h` | The CPU. All of it runs from the RAM of the console. |
| `system.cpp` | The rarer parts of the CPU, such as interrupts, tasks and loading segments, from the flash |
| `machine.cpp` | The chips of the PC, and its BIOS, which is C++ code that a special instruction calls |
| `vga.cpp` | The VGA card. Its memory is behind that of the PC in the same file, with the four planes next to each other. |
| `videobios.cpp` | The part of the BIOS for the screen, with fonts made from the one of the firmware |
| `picture.cpp` | Fits graphics to the display, and finds the pointer: it is where the program draws after the mouse was moved |
| `ram.cpp` | The memory, with a cache of pages with 1 KB (`CACHE_PAGES` in `CMakeLists.txt`). Pages with a single value or color are not written to the card. |
| `spareflash.cpp` | The rest of the flash of this program, for `ram.cpp` |
| `storage.cpp` | The image of the disk |
| `input.cpp`, `platform.cpp` | The keyboard, the buttons and the display |
| `tests/ui_test.cpp` | Draws the screens on the computer. With a folder, it saves pictures of them there. |
| `font.py` | Writes the font with 4 x 8 pixels |

`examples/make_tiny_os.py` creates a small image for tests, with a program in its first sector that only uses the BIOS.

## Images

- [ELKS](https://github.com/ghaerr/elks/releases) starts in about 10 seconds. Use `hd32mbr-minix.img`, and log in as `root`.
- [BasicLinux 3.50](https://distro.ibiblio.org/baslinux/) has Linux 2.2 for a 386. Use the disk image for QEMU (`BL3-5qemu.img`). It starts faster with fewer lines in `/etc/rc`: remove those with `e2fsck`, `insmod` and `udhcpc`, as there is no network. It starts in about a minute, half of which it needs to unpack itself, so *Go on from here next time* is worth it.
- MS-DOS and FreeDOS start in a moment. Checked with MS-DOS 4.0, built from [Microsoft's source](https://github.com/microsoft/MS-DOS) in this emulator, and with FreeDOS 1.3. The number of heads and sectors comes from the table of partitions, so images from other emulators work as well. For the mouse, they need a driver such as [CuteMouse](https://cutemouse.sourceforge.net). `SMARTDRV` makes little sense, as the memory is on the card too.
- [OpenGEM](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.3/) is a desktop with windows for DOS, and comes with FreeDOS. It starts in about 20 seconds. Its folder `GEMAPPS` has to be in the main folder of the disk, as it does not find its settings and colors otherwise.
- Alpine and other current kinds of Linux do not start. They need a CPU that is newer than a 386, and far more memory.
