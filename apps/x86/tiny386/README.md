# tiny386

The processor and the chips of the PC, from [tiny386](https://github.com/hchunhui/tiny386), commit `10003c3`, under the BSD 3-clause license in `LICENSE`. `vga.c`, `ide.c`, `pci.c`, `i8042.c`, `i8254.c`, `i8259.c` and `pcspk.c` are based on TinyEMU and QEMU there, and keep the notes at their beginning.

The changes for the console:

- All memory of the PC, also that of the graphics card, is behind `guestmem.h`, as it is in a file on the card. A pointer is valid for 1 KB, and only until the next access.
- `i386.c` has PAE, which current kinds of Linux need, and the register of the APIC base. A smaller TLB, and the instructions of MMX and SSE in a function of their own (`simd_exec`), so that it can stay in the flash.
- `ide.c` only has one disk or CD, which `host.h` reads. The CD drive also knows "set features".
- `vga.c` does not draw: `../src/display.cpp` does, and gets marks of what has changed. Linux does not take the card for that of QEMU, so it stays in the text mode.
- `pc.c` and `misc.c` only have what is needed here. The time of the PC follows the instructions, not the clock, as the console is much slower than systems expect. All state is in one block (`pc_state`), which can be saved. For Windows 95, 98 and ME, `pc.c` sets up less memory and describes the disk in the CMOS.
- `misc.c` accepts images of floppy disks with a few extra bytes.
- `i8042.c` reports the mouse more often than a guest expects, as its time passes slowly here, and `ps2_mouse_poll` sends the rest of a movement.
- Sound, network, serial ports and DMA are left out, as well as parts for other devices.
