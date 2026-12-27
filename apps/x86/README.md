# PC emulator

This runs PC systems from MS-DOS and Windows 95 to current kinds of Linux with 32 bits. It is an experiment: small systems can be used, and large ones start, but take hours or days, as almost all of their memory is on the SD card. It is a separate `.tiger` program in the same slot as Doom: it sets up the display and the buttons on its own, uses the SD driver of the firmware, and returns to it through the watchdog note.

The processor and the chips come from [tiny386](https://github.com/hchunhui/tiny386), with the changes listed in [its folder](tiny386/README.md), and the BIOS is [SeaBIOS](bios/README.md). The emulated machine has:

- An i686 processor with a coprocessor, PAE, MMX, SSE and SSE2
- 512 MB of memory, or 64 MB for Windows 95, 98 and ME, in a file on the card, which needs 530 MB of free space. The first start creates it, which can take a while. About 102 KB of it are in the memory of the console at a time, so programs that use much of it are slow. Memory that is not used costs nothing. Pages that are often read but not changed are also copied to the flash behind this program, which is much faster than the card.
- A VGA card with 2 MB, and VESA modes up to 800 x 600 with 16 bits
- A PS/2 mouse and keyboard, one IDE disk or CD drive or a floppy drive, the timer, both interrupt controllers, PCI, and a clock that starts on January 1, 2026 each time, as the console has none. There is no sound, serial port or network.

The time of the PC follows the instructions, as if it had 10 million per second. Its clock is therefore slow while it works, but systems do not give up waiting for something. While it has nothing to do, it follows the real time.

## Using it

Copy `x86.tiger` from the [latest release](https://github.com/codetiger/GameTiger/releases/latest) to the folder `apps` on the SD card. The console finds it there on its own.
Place raw `.img` files of bootable hard disks, or `.iso` files of CDs, in `/x86/disks` on the SD card.
The entry *PC Emulator* of the main firmware lists them, in the same list as
the games of the other emulators. B goes back to the menu. Opening an image
copies `x86.tiger` to the flash, unless it is still there, shows the keys, and
starts the application with the CRC-32 of the path of the image in a watchdog
register (`firmware/src/engine/applink.h`). When the application ends, the list
opens again.

Images of floppy disks with up to 2.88 MB work as well. A CD is alone in its PC, so systems on it cannot be installed. **Changes are written to the image**, so keep a copy, and shut the system down as on a real PC (`shutdown` or `sync` in ELKS).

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

When leaving, *Start* goes back to the PC, and *Go on from here next time* keeps the memory in `/x86/tmp/ram.bin`. The next start of the same image then goes on at the same place, unless the image or this program was changed in between.

## Windows 95

![Windows 95 starts, shows the properties of My Computer and shuts down](../../docs/images/windows-95.gif)

Recorded with the emulator on a computer, without the waiting times. Windows is not included, so you need your own copy and license.

1. Install it on a computer, for example in QEMU, into an image for a hard disk with less than 500 MB. A slow processor (`-cpu pentium -icount shift=3`) avoids errors at the start.
2. Shut Windows down, and copy the image to `/x86/disks` on the card.
3. The first start here finds the hardware of this PC, and takes a few times as long as later ones. It can also be done on a computer.

The PC recognizes Windows 95, 98 and ME by the start of their disk. They get 64 MB of memory, and find the disk in the settings of the BIOS. Only Windows 95 was tried.

To stop, use *Shut Down* in Windows and wait for "It's now safe to turn off your computer", or leave with *Go on from here next time*.

## Building

```sh
PICO_SDK_PATH=/path/to/pico-sdk ./build.sh   # writes build/x86.tiger, for the folder apps on the card
tests/run.sh                                 # on the computer
```

`tests/pc_test.cpp` can also start an image on the computer, type into it, and save a picture of its graphics. The number is the limit in million instructions for each step:

```sh
tests/run.sh /tmp/pc
/tmp/pc/pc_test alpine.img 15000 "login:" "root
" "~#" "uname -a
"
/tmp/pc/pc_test opengem.img 60 /tmp/opengem.ppm
```

## How it works

| File | Contents |
|---|---|
| `tiny386` | The processor and the chips. `i386.c` runs from the RAM of the console, except for its rarer parts, and all others from the flash. |
| `bios` | The BIOS |
| `main.cpp` | The loop that runs the PC, and shows its screen |
| `guestmem.cpp` | Connects tiny386 to the memory, and remembers the last pages it used |
| `display.cpp` | Finds the text or the colors in the memory of the graphics card |
| `picture.cpp` | Fits graphics to the display, and finds the pointer: it is where the program draws after the mouse was moved |
| `ram.cpp` | The memory, with a cache of pages with 1 KB (`CACHE_PAGES` in `CMakeLists.txt`). Pages with a single value or color are not written to the card. Where each page is stands in a table in the same file, as it is too large for the console. A cache of 16 KB has the parts of the table in use, in short lines, as systems use pages all over their memory. Changed pages first go to a log of 8 MB, four at a time, as cards are about 10 times faster at that than at writing single pages. |
| `spareflash.cpp` | The rest of the flash of this program, for `ram.cpp` |
| `storage.cpp` | The image of the disk |
| `input.cpp`, `platform.cpp` | The keyboard, the buttons and the display |
| `tests/ui_test.cpp` | Draws the screens on the computer. With a folder, it saves pictures of them there. |
| `font.py` | Writes the font with 4 x 8 pixels |

## Images

The console runs about half a million instructions per second, and with a fast card, reading a page of memory takes about 0.7 ms, writing one 7 ms, and writing four in order 2.5 ms. The times for larger systems are calculated from that, and were counted on a computer with the same cache. Windows 95 also runs on the console.

| System | Instructions | Pages read from the card | Starts in about |
|---|---|---|---|
| MS-DOS 4.0 | 8 million | 850 | 15 seconds |
| [ELKS](https://github.com/ghaerr/elks/releases) 0.9.2, `hd32mbr-minix.img` | 36 million | 1,400 | 1 minute |
| Windows 95 (OSR 2.5) | 160 million | 140,000, and 37,000 written | 10 minutes |
| [Alpine Linux](https://alpinelinux.org) 3.25, *virt* for x86 | 10.5 billion | 12 million, and 8 million written | 12 hours |

- *Go on from here next time* is worth it for the large ones, as they go on in a moment. It also works while they start.
- Large systems write a lot into their memory: Alpine about 9 GB while it starts, which wears the card out. Use one without anything important on it.
- [BasicLinux 3.50](https://distro.ibiblio.org/baslinux/) works as well. Use the disk image for QEMU (`BL3-5qemu.img`).
- MS-DOS 4.0 was built from [Microsoft's source](https://github.com/microsoft/MS-DOS). For the mouse, DOS needs a driver such as [CuteMouse](https://cutemouse.sourceforge.net). `SMARTDRV` makes little sense, as the memory is on the card too.
- [OpenGEM](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.3/) is a desktop with windows for DOS, and comes with FreeDOS. Its folder `GEMAPPS` has to be in the main folder of the disk, as it does not find its settings and colors otherwise.
- The CD of Ubuntu 10.04 (*desktop*, i386) starts up to its first window after 53 billion instructions with tiny386 on a computer, which would take many days here.
