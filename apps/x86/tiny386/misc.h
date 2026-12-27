#ifndef MISC_H
#define MISC_H

#include <stdint.h>

typedef struct CMOS CMOS;
CMOS *cmos_init(long mem_size, int irq, void *pic, void (*set_irq)(void *pic, int irq, int level));
void cmos_update_irq(CMOS *s);
uint8_t cmos_ioport_read(CMOS *cmos, int addr);
void cmos_ioport_write(CMOS *cmos, int addr, uint8_t val);

uint8_t cmos_set(void *cmos, int addr, uint8_t val);

typedef struct EMULINK EMULINK;
EMULINK *emulink_init();

/* The image that was chosen, see host.h. -1 if it does not have the size of a floppy disk. */
int emulink_attach_floppy(EMULINK *e);
uint32_t emulink_status_read(void *s);
void emulink_cmd_write(void *s, uint32_t val);
void emulink_data_write(void *s, uint32_t val);
int emulink_data_write_string(void *s, uint8_t *buf, int size, int count);
int emulink_data_read_string(void *s, uint8_t *buf, int size, int count);

#endif /* MISC_H */
