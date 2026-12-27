#ifndef PC_H
#define PC_H
#include <stdbool.h>
#include <stdint.h>
#include "i386.h"
#include "i8042.h"
#include "i8254.h"
#include "i8259.h"
#include "ide.h"
#include "misc.h"
#include "pci.h"
#include "pcspk.h"
#include "vga.h"

/* How fast the PC seems to be to its programs, see pc.c */
#ifndef PC_MIPS
#define PC_MIPS 10
#endif

typedef struct {
	uint32_t used; /* of the block with the state, see host.h */
	uint32_t time_cycle;
	uint64_t time_ns;
	CPUI386 *cpu;
	PicState2 *pic;
	PITState *pit;
	CMOS *cmos;
	IDEIFState *ide, *ide2;
	VGAState *vga;
	KBDState *i8042;
	PS2KbdState *kbd;
	PS2MouseState *mouse;
	PCSpkState *pcspk;
	I440FXState *i440fx;
	PCIBus *pcibus;
	PCIDevice *pci_ide;
	PCIDevice *pci_vga;
	uword pci_vga_ram_addr;
	EMULINK *emulink;
	u8 port92;
	int shutdown_state; /* 8: switched off */
	int reset_request;
} PC;

enum pc_drive { PC_HARD_DISK, PC_CD, PC_FLOPPY };

/* The memory has to be open and empty, see guestmem.h. There is only one PC. */
PC *pc_new(enum pc_drive drive);
void pc_step(PC *pc, int instructions);
/* The same one, also after its state was loaded */
PC *pc_get(void);
/* Whether it only waits for an interrupt. Time only goes on with pc_wait then. */
bool pc_idle(PC *pc);
void pc_wait(PC *pc, uint32_t us);

#endif
