#ifndef GUESTMEM_H
#define GUESTMEM_H
#include <stdint.h>

// The memory of the PC is in a file on the card, see ram.h. A pointer is valid until the next
// call, and only up to the end of its 1 KB.
#define GUEST_PAGE 1024u
#ifndef GUEST_RAM_SIZE
#define GUEST_RAM_SIZE (512u * 1024u * 1024u)
#endif
// The memory of the graphics card comes after that of the PC
#define VGA_RAM_BASE GUEST_RAM_SIZE
#define VGA_RAM_SIZE (2u * 1024u * 1024u)
#define GUEST_WINDOWS 64u

struct guest_window { uint32_t page; uint8_t *data; };
// The pages that were used last. They are empty after a page has left the cache.
extern struct guest_window guest_reads[GUEST_WINDOWS], guest_writes[GUEST_WINDOWS];
#ifdef PICO_ON_DEVICE
#define HOT(name) __attribute__((section(".time_critical." #name))) name
#else
#define HOT(name) name
#endif
uint8_t *guest_find(uint32_t addr, int is_write);
// Before anything else is used
void guest_init(void);

static inline uint8_t *guest_read(uint32_t addr)
{
	const struct guest_window *w = &guest_reads[(addr >> 10) % GUEST_WINDOWS];
	if (__builtin_expect(w->page == addr >> 10, 1))
		return w->data + (addr & (GUEST_PAGE - 1));
	return guest_find(addr, 0);
}

static inline uint8_t *guest_write(uint32_t addr)
{
	const struct guest_window *w = &guest_writes[(addr >> 10) % GUEST_WINDOWS];
	if (__builtin_expect(w->page == addr >> 10, 1))
		return w->data + (addr & (GUEST_PAGE - 1));
	return guest_find(addr, 1);
}
#endif
