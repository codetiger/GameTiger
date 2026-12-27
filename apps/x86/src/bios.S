// The BIOS of the PC and of its graphics card, see bios/README.md
#ifdef __APPLE__ // For the tests
#define NAME(name) _##name
.section __TEXT,__const
#else
#define NAME(name) name
.section .rodata.bios, "a"
#endif
.globl NAME(host_bios), NAME(host_vga_bios), NAME(host_bios_size), NAME(host_vga_bios_size)
.balign 4
NAME(host_bios):
.incbin "bios/bios.bin"
bios_end:
NAME(host_vga_bios):
.incbin "bios/vgabios.bin"
vga_bios_end:
.balign 4
NAME(host_bios_size):
.long bios_end - NAME(host_bios)
NAME(host_vga_bios_size):
.long vga_bios_end - NAME(host_vga_bios)
#ifndef __APPLE__
.section .note.GNU-stack, "", %progbits
#endif
