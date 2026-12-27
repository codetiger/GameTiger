/* The PC: one disk, a graphics card, a keyboard, a mouse and timers. Based on pc.c of tiny386,
   without sound, network and serial ports. */
#include <stdlib.h>
#include <string.h>
#include "guestmem.h"
#include "host.h"
#include "pc.h"

#ifdef PICO_ON_DEVICE
#define STATE_SIZE 11776
#else
#define STATE_SIZE 13824 /* pointers are larger */
#endif
static uint64_t arena[STATE_SIZE / 8];
#define the_pc (*(PC *) arena) /* the first in it */

void *pc_alloc(uint32_t size)
{
	uint32_t start = the_pc.used;
	the_pc.used = (start + size + 7) & ~7u;
	if (the_pc.used > STATE_SIZE)
		abort();
	return (uint8_t *) arena + start;
}

void *pc_state(uint32_t *size)
{
	*size = STATE_SIZE;
	return arena;
}

PC *pc_get(void)
{
	return &the_pc;
}

/* The time of the PC follows its instructions, as if it was a computer with PC_MIPS. With the real
   time, the interrupts of its clock would come so often that the console did nothing else. */
#define time_ns the_pc.time_ns
#define time_cycle the_pc.time_cycle

uint64_t pc_nanoseconds(void)
{
	return time_ns + (uint32_t) (cpui386_get_cycle(the_pc.cpu) - time_cycle) * (uint64_t) (1000 / PC_MIPS);
}

uint32_t get_uticks(void)
{
	return pc_nanoseconds() / 1000;
}

static void advance(uint32_t ns)
{
	time_ns = pc_nanoseconds() + ns;
	time_cycle = cpui386_get_cycle(the_pc.cpu);
}

#ifndef pc_log
#define pc_log(c)
#endif

static u8 pc_io_read(void *o, int addr)
{
	PC *pc = o;
	u8 val;

	switch(addr) {
	case 0x20: case 0x21: case 0xa0: case 0xa1:
		val = i8259_ioport_read(pc->pic, addr);
		return val;
	case 0x42:
	case 0x40: case 0x41: case 0x43:
		val = i8254_ioport_read(pc->pit, addr);
		return val;
	case 0x70: case 0x71:
		val = cmos_ioport_read(pc->cmos, addr);
		return val;
	case 0x1f0: case 0x1f1: case 0x1f2: case 0x1f3:
	case 0x1f4: case 0x1f5: case 0x1f6: case 0x1f7:
		val = ide_ioport_read(pc->ide, addr - 0x1f0);
		return val;
	case 0x170: case 0x171: case 0x172: case 0x173:
	case 0x174: case 0x175: case 0x176: case 0x177:
		val = ide_ioport_read(pc->ide2, addr - 0x170);
		return val;
	case 0x3f6:
		val = ide_status_read(pc->ide);
		return val;
	case 0x376:
		val = ide_status_read(pc->ide2);
		return val;
	case 0x3b4: case 0x3b5: case 0x3ba:	/* the CRTC and status, monochrome */
	case 0x3c0: case 0x3c1: case 0x3c2: case 0x3c3:
	case 0x3c4: case 0x3c5: case 0x3c6: case 0x3c7:
	case 0x3c8: case 0x3c9: case 0x3ca: case 0x3cb:
	case 0x3cc: case 0x3cd: case 0x3ce: case 0x3cf:
	case 0x3d0: case 0x3d1: case 0x3d2: case 0x3d3:
	case 0x3d4: case 0x3d5: case 0x3d6: case 0x3d7:
	case 0x3d8: case 0x3d9: case 0x3da: case 0x3db:
	case 0x3dc: case 0x3dd: case 0x3de: case 0x3df:
		val = vga_ioport_read(pc->vga, addr);
		return val;
	case 0x92:
		return pc->port92;
	case 0x60:
		val = kbd_read_data(pc->i8042, addr);
		return val;
	case 0x64:
		val = kbd_read_status(pc->i8042, addr);
		return val;
	case 0x61:
		val = pcspk_ioport_read(pc->pcspk);
		return val;
	case 0xcfc: case 0xcfd: case 0xcfe: case 0xcff:
		val = i440fx_read_data(pc->i440fx, addr - 0xcfc, 0);
		return val;
	case 0xf1f4:
		val = 0;
		emulink_data_read_string(pc->emulink, &val, 1, 1);
		return val;
	default:
		return 0xff;
	}
}

static u16 pc_io_read16(void *o, int addr)
{
	PC *pc = o;
	u16 val;

	switch(addr) {
	case 0x1ce: case 0x1cf:
		val = vbe_read(pc->vga, addr - 0x1ce);
		return val;
	case 0x1f0:
		val = ide_data_readw(pc->ide);
		return val;
	case 0x170:
		val = ide_data_readw(pc->ide2);
		return val;
	case 0xcf8:
		val = i440fx_read_addr(pc->i440fx, 0, 1);
		return val;
	case 0xcfc: case 0xcfe:
		val = i440fx_read_data(pc->i440fx, addr - 0xcfc, 1);
		return val;
	default:
		return 0xffff;
	}
}

static u32 pc_io_read32(void *o, int addr)
{
	PC *pc = o;
	u32 val;
	switch(addr) {
	case 0x1f0:
		val = ide_data_readl(pc->ide);
		return val;
	case 0x170:
		val = ide_data_readl(pc->ide2);
		return val;
	case 0xcf8:
		val = i440fx_read_addr(pc->i440fx, 0, 2);
		return val;
	case 0xcfc:
		val = i440fx_read_data(pc->i440fx, 0, 2);
		return val;
	case 0xf1f0:
		val = emulink_status_read(pc->emulink);
		return val;
	default:
	}
	return 0xffffffff;
}

static int pc_io_read_string(void *o, int addr, uint8_t *buf, int size, int count)
{
	PC *pc = o;
	switch(addr) {
	case 0x1f0:
		return ide_data_read_string(pc->ide, buf, size, count);
	case 0x170:
		return ide_data_read_string(pc->ide2, buf, size, count);
	case 0xf1f4:
		return emulink_data_read_string(pc->emulink, buf, size, count);
	}
	return 0;
}

static void pc_io_write(void *o, int addr, u8 val)
{
	PC *pc = o;
	switch(addr) {
	case 0x80: case 0xed:
		/* used by linux, for io delay */
		return;
	case 0x20: case 0x21: case 0xa0: case 0xa1:
		i8259_ioport_write(pc->pic, addr, val);
		return;
	case 0x40: case 0x41: case 0x42: case 0x43:
		i8254_ioport_write(pc->pit, addr, val);
		return;
	case 0x70: case 0x71:
		cmos_ioport_write(pc->cmos, addr, val);
		return;
	case 0x1f0: case 0x1f1: case 0x1f2: case 0x1f3:
	case 0x1f4: case 0x1f5: case 0x1f6: case 0x1f7:
		ide_ioport_write(pc->ide, addr - 0x1f0, val);
		return;
	case 0x170: case 0x171: case 0x172: case 0x173:
	case 0x174: case 0x175: case 0x176: case 0x177:
		ide_ioport_write(pc->ide2, addr - 0x170, val);
		return;
	case 0x3f6:
		ide_cmd_write(pc->ide, val);
		return;
	case 0x376:
		ide_cmd_write(pc->ide2, val);
		return;
	case 0x3b4: case 0x3b5: case 0x3ba:	/* the CRTC and status, monochrome */
	case 0x3c0: case 0x3c1: case 0x3c2: case 0x3c3:
	case 0x3c4: case 0x3c5: case 0x3c6: case 0x3c7:
	case 0x3c8: case 0x3c9: case 0x3ca: case 0x3cb:
	case 0x3cc: case 0x3cd: case 0x3ce: case 0x3cf:
	case 0x3d0: case 0x3d1: case 0x3d2: case 0x3d3:
	case 0x3d4: case 0x3d5: case 0x3d6: case 0x3d7:
	case 0x3d8: case 0x3d9: case 0x3da: case 0x3db:
	case 0x3dc: case 0x3dd: case 0x3de: case 0x3df:
		vga_ioport_write(pc->vga, addr, val);
		return;
	case 0x402:
		/* messages of the BIOS */
		pc_log(val);
		return;
	case 0x92:
		if (val & 1)
			pc->reset_request = 1;
		pc->port92 = val & ~1;
		return;
	case 0x60:
		kbd_write_data(pc->i8042, addr, val);
		return;
	case 0x64:
		kbd_write_command(pc->i8042, addr, val);
		return;
	case 0x61:
		pcspk_ioport_write(pc->pcspk, val);
		return;
	case 0x8900:
		switch (val) {
		case 'S': if (pc->shutdown_state == 0) pc->shutdown_state = 1; break;
		case 'h': if (pc->shutdown_state == 1) pc->shutdown_state = 2; break;
		case 'u': if (pc->shutdown_state == 2) pc->shutdown_state = 3; break;
		case 't': if (pc->shutdown_state == 3) pc->shutdown_state = 4; break;
		case 'd': if (pc->shutdown_state == 4) pc->shutdown_state = 5; break;
		case 'o': if (pc->shutdown_state == 5) pc->shutdown_state = 6; break;
		case 'w': if (pc->shutdown_state == 6) pc->shutdown_state = 7; break;
		case 'n': if (pc->shutdown_state == 7) pc->shutdown_state = 8; break;
		default : pc->shutdown_state = 0; break;
		}
		return;
	case 0xcfc: case 0xcfd: case 0xcfe: case 0xcff:
		i440fx_write_data(pc->i440fx, addr - 0xcfc, val, 0);
		return;
	case 0xf1f4:
		emulink_data_write_string(pc->emulink, &val, 1, 1);
		return;
	default:
		return;
	}
}

static void pc_io_write16(void *o, int addr, u16 val)
{
	PC *pc = o;
	switch(addr) {
	case 0x1f0:
		ide_data_writew(pc->ide, val);
		return;
	case 0x170:
		ide_data_writew(pc->ide2, val);
		return;
	case 0x3b4:	/* the CRTC, monochrome: index and data at once */
	case 0x3c0: case 0x3c1: case 0x3c2: case 0x3c3:
	case 0x3c4: case 0x3c5: case 0x3c6: case 0x3c7:
	case 0x3c8: case 0x3c9: case 0x3ca: case 0x3cb:
	case 0x3cc: case 0x3cd: case 0x3ce: case 0x3cf:
	case 0x3d0: case 0x3d1: case 0x3d2: case 0x3d3:
	case 0x3d4: case 0x3d5: case 0x3d6: case 0x3d7:
	case 0x3d8: case 0x3d9: case 0x3da: case 0x3db:
	case 0x3dc: case 0x3dd: case 0x3de:
		vga_ioport_write(pc->vga, addr, val & 0xff);
		vga_ioport_write(pc->vga, addr + 1, (val >> 8) & 0xff);
		return;
	case 0x1ce: case 0x1cf:
		vbe_write(pc->vga, addr - 0x1ce, val);
		return;
	case 0xcfc: case 0xcfe:
		i440fx_write_data(pc->i440fx, addr - 0xcfc, val, 1);
		return;
	default:
		return;
	}
}

static void pc_io_write32(void *o, int addr, u32 val)
{
	PC *pc = o;
	switch(addr) {
	case 0x1f0:
		ide_data_writel(pc->ide, val);
		return;
	case 0x170:
		ide_data_writel(pc->ide2, val);
		return;
	case 0xcf8:
		i440fx_write_addr(pc->i440fx, 0, val, 2);
		return;
	case 0xcfc:
		i440fx_write_data(pc->i440fx, 0, val, 2);
		return;
	case 0xf1f0:
		emulink_cmd_write(pc->emulink, val);
		return;
	case 0xf1f4:
		emulink_data_write(pc->emulink, val);
		return;
	default:
		return;
	}
}

static int pc_io_write_string(void *o, int addr, uint8_t *buf, int size, int count)
{
	PC *pc = o;
	switch(addr) {
	case 0x1f0:
		return ide_data_write_string(pc->ide, buf, size, count);
	case 0x170:
		return ide_data_write_string(pc->ide2, buf, size, count);
	case 0xf1f4:
		return emulink_data_write_string(pc->emulink, buf, size, count);
	}
	return 0;
}

static void raise_irq(void *o, PicState2 *s)
{
	cpui386_raise_irq(o);
}

static int read_irq(void *o)
{
	PicState2 *s = o;
	return i8259_read_irq(s);
}

static void set_irq(void *o, int irq, int level)
{
	PicState2 *s = o;
	return i8259_set_irq(s, irq, level);
}

static void set_pci_vga_bar(void *opaque, int bar_num, uint32_t addr, bool enabled)
{
	PC *pc = opaque;
	pc->pci_vga_ram_addr = enabled ? addr : (uword) -1;
}

/* The linear frame buffer, or the usual window of 128 KB */
static u32 iomem_read(PC *pc, uword addr, int size)
{
	uword offset = addr - pc->pci_vga_ram_addr;
	u32 val = 0;
	for (int i = 0; i < size; i++) {
		u8 part;
		if (addr >= pc->pci_vga_ram_addr)
			part = offset + i < VGA_RAM_SIZE ? *guest_read(VGA_RAM_BASE + offset + i) : 0;
		else
			part = addr >= 0xe0000000 ? 0xff : vga_mem_read(pc->vga, addr + i - 0xa0000);
		val |= (u32) part << i * 8;
	}
	return val;
}

static u8 iomem_read8(void *o, uword addr) { return iomem_read(o, addr, 1); }
static u16 iomem_read16(void *o, uword addr) { return iomem_read(o, addr, 2); }
static u32 iomem_read32(void *o, uword addr) { return iomem_read(o, addr, 4); }

static void iomem_write8(void *o, uword addr, u8 val)
{
	PC *pc = o;
	if (addr >= pc->pci_vga_ram_addr)
		vga_vram_write(pc->vga, addr - pc->pci_vga_ram_addr, val, 1);
	else if (addr < 0xe0000000)
		vga_mem_write(pc->vga, addr - 0xa0000, val);
}

static void iomem_write16(void *o, uword addr, u16 val)
{
	PC *pc = o;
	if (addr >= pc->pci_vga_ram_addr)
		vga_vram_write(pc->vga, addr - pc->pci_vga_ram_addr, val, 2);
	else if (addr < 0xe0000000)
		vga_mem_write16(pc->vga, addr - 0xa0000, val);
}

static void iomem_write32(void *o, uword addr, u32 val)
{
	PC *pc = o;
	if (addr >= pc->pci_vga_ram_addr)
		vga_vram_write(pc->vga, addr - pc->pci_vga_ram_addr, val, 4);
	else if (addr < 0xe0000000)
		vga_mem_write32(pc->vga, addr - 0xa0000, val);
}

static bool iomem_write_string(void *o, uword addr, uint8_t *buf, int len)
{
	PC *pc = o;
	if (addr >= pc->pci_vga_ram_addr)
		return vga_vram_copy(pc->vga, addr - pc->pci_vga_ram_addr, buf, len);
	return addr < 0xe0000000 && vga_mem_write_string(pc->vga, addr - 0xa0000, buf, len);
}

static void pc_reset_request(void *p)
{
	PC *pc = p;
	pc->reset_request = 1;
}

static void load_rom(uint32_t addr, const uint8_t *data, uint32_t size)
{
	for (uint32_t i = 0; i < size; i++)
		*guest_write(addr + i) = data[i];
}

static void load_bios_and_reset(PC *pc)
{
	load_rom(0x100000 - host_bios_size, host_bios, host_bios_size);
	load_rom(0xc0000, host_vga_bios, host_vga_bios_size);
	cpui386_reset(pc->cpu);
}

/* Whether the disk starts Windows 95, 98 or ME. Their boot sectors say so. */
static bool has_windows_9x(void)
{
	uint8_t sector[512];
	if (!host_disk_read(0, sector, 1))
		return false;
	for (int i = 0; i < 4; i++) {
		const uint8_t *part = sector + 446 + i * 16;
		if (part[0] != 0x80)
			continue;
		uint32_t start = part[8] | part[9] << 8 | part[10] << 16 | (uint32_t) part[11] << 24;
		return start < host_disk_sectors() && host_disk_read(start, sector, 1) && memcmp(sector + 3, "MSWIN4.", 7) == 0;
	}
	return false;
}

PC *pc_new(enum pc_drive drive)
{
	PC *pc = &the_pc;
	CPU_CB *cb = NULL;
	memset(arena, 0, sizeof(arena));
	pc->used = (sizeof(*pc) + 7) & ~7u;
	/* It has problems with 512 MB of memory, and only takes the fast way to the disk if the
	   CMOS knows it. Windows NT and later must not find it there. */
	bool is_9x = drive == PC_HARD_DISK && has_windows_9x();
	uint32_t ram_size = is_9x ? 64 * 1024 * 1024 : GUEST_RAM_SIZE;
	pc->cpu = cpui386_new(6, ram_size, &cb);
	cpui386_enable_fpu(pc->cpu);
	time_ns = 0;
	time_cycle = cpui386_get_cycle(pc->cpu);

	pc->pic = i8259_init(raise_irq, pc->cpu);
	cb->pic = pc->pic;
	cb->pic_read_irq = read_irq;
	pc->pit = i8254_init(0, pc->pic, set_irq);
	pc->cmos = cmos_init(ram_size, 8, pc->pic, set_irq);
	pc->ide = ide_allocate(14, pc->pic, set_irq);
	pc->ide2 = ide_allocate(15, pc->pic, set_irq);
	pc->emulink = emulink_init();
	if (drive == PC_FLOPPY)
		emulink_attach_floppy(pc->emulink);
	else
		ide_attach(pc->ide, drive == PC_CD);
	if (is_9x)
		ide_fill_cmos(pc->ide, pc->cmos, cmos_set);

	int piix3_devfn;
	pc->i440fx = i440fx_init(&pc->pcibus, &piix3_devfn);
	pc->pci_ide = piix3_ide_init(pc->pcibus, piix3_devfn + 1);
	pc->vga = vga_init();
	pc->pci_vga_ram_addr = -1;
	pc->pci_vga = vga_pci_init(pc->vga, pc->pcibus, pc, set_pci_vga_bar);

	cb->io = pc;
	cb->io_read8 = pc_io_read;
	cb->io_write8 = pc_io_write;
	cb->io_read16 = pc_io_read16;
	cb->io_write16 = pc_io_write16;
	cb->io_read32 = pc_io_read32;
	cb->io_write32 = pc_io_write32;
	cb->io_read_string = pc_io_read_string;
	cb->io_write_string = pc_io_write_string;
	cb->iomem = pc;
	cb->iomem_read8 = iomem_read8;
	cb->iomem_write8 = iomem_write8;
	cb->iomem_read16 = iomem_read16;
	cb->iomem_write16 = iomem_write16;
	cb->iomem_read32 = iomem_read32;
	cb->iomem_write32 = iomem_write32;
	cb->iomem_write_string = iomem_write_string;

	pc->i8042 = i8042_init(&(pc->kbd), &(pc->mouse), 1, 12, pc->pic, set_irq, pc, pc_reset_request);
	pc->pcspk = pcspk_init(pc->pit);
	pc->port92 = 0x2;
	load_bios_and_reset(pc);
	return pc;
}

void pc_step(PC *pc, int instructions)
{
	if (pc->reset_request) {
		pc->reset_request = 0;
		load_bios_and_reset(pc);
	}
	i8254_update_irq(pc->pit);
	cmos_update_irq(pc->cmos);
	kbd_step(pc->i8042);
	vga_step(pc->vga);
	advance(0);
	cpui386_step(pc->cpu, instructions);
}

bool pc_idle(PC *pc)
{
	return cpui386_halted(pc->cpu);
}

void pc_wait(PC *pc, uint32_t us)
{
	advance(us * 1000);
}
