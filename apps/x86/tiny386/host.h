#ifndef HOST_H
#define HOST_H
#include <stdbool.h>
#include <stdint.h>

// What the PC needs from the console
uint32_t host_disk_sectors(void);
bool host_disk_read(uint32_t sector, uint8_t *data, uint32_t count);
bool host_disk_write(uint32_t sector, const uint8_t *data, uint32_t count);
// The two parts of the BIOS
extern const uint8_t host_bios[], host_vga_bios[];
extern const uint32_t host_bios_size, host_vga_bios_size;

// The time of the PC since its start
uint32_t get_uticks(void);
uint64_t pc_nanoseconds(void);

// All of the state of the PC is in one block, which can be saved. Pointers in it stay valid for
// the same version of the program.
void *pc_alloc(uint32_t size);
void *pc_state(uint32_t *size);
#endif
