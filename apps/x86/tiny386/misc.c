/* The clock with its memory, and the floppy drive, which the BIOS reaches through its own ports */
#include <errno.h>
#include <string.h>
#include <time.h>
#include "host.h"
#include "misc.h"

/* The console has no clock, so the PC always starts at the same time */
#define CLOCK_START 1767225600 /* 2026-01-01 */

struct CMOS {
	uint8_t data[128];
	int index;
	int irq;
	uint32_t irq_timeout;
	uint32_t irq_period;
	void *pic;
	void (*set_irq)(void *pic, int irq, int level);
};

static int bin2bcd(int a)
{
	return ((a / 10) << 4) | (a % 10);
}

static void cmos_update_time(CMOS *s)
{
	struct tm tm;
	time_t ti = CLOCK_START + pc_nanoseconds() / 1000000000;

	gmtime_r(&ti, &tm);
	s->data[0] = bin2bcd(tm.tm_sec);
	s->data[2] = bin2bcd(tm.tm_min);
	s->data[4] = bin2bcd(tm.tm_hour);
	s->data[6] = bin2bcd(tm.tm_wday);
	s->data[7] = bin2bcd(tm.tm_mday);
	s->data[8] = bin2bcd(tm.tm_mon + 1);
	s->data[9] = bin2bcd(tm.tm_year % 100);
	s->data[0x32] = bin2bcd((tm.tm_year / 100) + 19);
}

CMOS *cmos_init(long mem_size, int irq, void *pic, void (*set_irq)(void *pic, int irq, int level))
{
	CMOS *c = pc_alloc(sizeof(CMOS));
	memset(c, 0, sizeof(CMOS));
	c->irq = irq;
	c->pic = pic;
	c->set_irq = set_irq;

	cmos_update_time(c);
	c->data[10] = 0x26;
	c->data[11] = 0x02;
	c->data[12] = 0x00;
	c->data[13] = 0x80;
	if (mem_size >= 1024 * 1024) {
		if (mem_size >= 64 * 1024 * 1024) {
			mem_size -= 16 * 1024 * 1024;
			c->data[0x35] = mem_size >> 24;
			c->data[0x34] = mem_size >> 16;
		} else {
			mem_size -= 1024 * 1024;
			c->data[0x31] = mem_size >> 18;
			c->data[0x30] = mem_size >> 10;
		}
	}
	return c;
}

#define CMOS_FREQ 32768
#define RTC_REG_A               10
#define RTC_REG_B               11
#define RTC_REG_C               12
#define RTC_REG_D               13
#define REG_A_UIP 0x80
#define REG_B_SET 0x80
#define REG_B_PIE 0x40
#define REG_B_AIE 0x20
#define REG_B_UIE 0x10

static uint32_t cmos_get_timer(CMOS *s)
{
	return pc_nanoseconds() * CMOS_FREQ / 1000000000;
}

static void cmos_update_timer(CMOS *s)
{
	int period_code;

	period_code = s->data[RTC_REG_A] & 0x0f;
	if ((s->data[RTC_REG_B] & REG_B_PIE) &&
	    period_code != 0) {
		if (period_code <= 2)
			period_code += 7;
		s->irq_period = 1 << (period_code - 1);
		s->irq_timeout = (cmos_get_timer(s) + s->irq_period) &
			~(s->irq_period - 1);
	}
}

void cmos_update_irq(CMOS *s)
{
	uint32_t d;
	if (s->data[RTC_REG_B] & REG_B_PIE) {
		d = cmos_get_timer(s) - s->irq_timeout;
		if ((int32_t)d >= 0) {
			/* this is not what the real RTC does. Here we sent the IRQ
			   immediately */
			s->data[RTC_REG_C] |= 0xc0;
			s->set_irq(s->pic, s->irq, 1);
			s->set_irq(s->pic, s->irq, 0);
			/* update for the next irq */
			s->irq_timeout += s->irq_period;
		}
	}
}

uint8_t cmos_ioport_read(CMOS *cmos, int addr)
{
	if (addr == 0x70)
		return 0xff;
	cmos_update_time(cmos);
	uint8_t val = cmos->data[cmos->index];
	return val;
}

void cmos_ioport_write(CMOS *cmos, int addr, uint8_t val)
{
	if (addr == 0x70)
		cmos->index = val & 0x7f;
	else {
		CMOS *s = cmos;
		switch(s->index) {
		case RTC_REG_A:
			s->data[RTC_REG_A] = (val & ~REG_A_UIP) |
				(s->data[RTC_REG_A] & REG_A_UIP);
			cmos_update_timer(s);
			break;
		case RTC_REG_B:
			s->data[s->index] = val;
			cmos_update_timer(s);
			break;
		default:
			s->data[s->index] = val;
			break;
		}
	}
}

uint8_t cmos_set(void *cmos, int addr, uint8_t val)
{
	CMOS *s = cmos;
	if (addr < 128)
		s->data[addr] = val;
	return val;
}

struct fdfmt {
	uint8_t sectors;
	uint8_t tracks;
	uint8_t heads;
};

static const struct fdfmt fmt[] = {
	/* 1.44 MB 3.5 */
	{ 18, 80, 2 }, /* 3.5 2880 */
	{ 20, 80, 2 }, /* 3.5 3200 */
	{ 21, 80, 2 },
	{ 21, 82, 2 },
	{ 21, 83, 2 },
	{ 22, 80, 2 },
	{ 23, 80, 2 },
	{ 24, 80, 2 },
	/* 2.88 MB 3.5 */
	{ 36, 80, 2 },
	{ 39, 80, 2 },
	{ 40, 80, 2 },
	{ 44, 80, 2 },
	{ 48, 80, 2 },
	/* 720 KB 3.5 */
	{  9, 80, 2 }, /* 3.5 1440 */
	{ 10, 80, 2 },
	{ 10, 82, 2 },
	{ 10, 83, 2 },
	{ 13, 80, 2 },
	{ 14, 80, 2 },
	/* 1.2 MB 5.25 */
	{ 15, 80, 2 },
	{ 18, 80, 2 }, /* 5.25 2880 */
	{ 18, 82, 2 },
	{ 18, 83, 2 },
	{ 20, 80, 2 }, /* 5.25 3200 */
	/* 720 KB 5.25 */
	{  9, 80, 2 }, /* 5.25 1440 */
	{ 11, 80, 2 },
	/* 360 KB 5.25 */
	{  9, 40, 2 },
	{  9, 40, 1 },
	{ 10, 41, 2 },
	{ 10, 42, 2 },
	/* 320 KB 5.25 */
	{  8, 40, 2 },
	{  8, 40, 1 },
	{  0,  0, 0 },
};

struct EMULINK {
	uint32_t status;
	uint32_t cmd;
	uint32_t args[4];
	int argi;
	int dataleft;

	// fake floppy drive with the image that was chosen
	bool fdd[2];
	int fdfmti[2];
	uint32_t position;
	uint8_t sector[512]; // the one at the position
};

EMULINK *emulink_init()
{
	EMULINK *e = pc_alloc(sizeof(EMULINK));
	memset(e, 0, sizeof(EMULINK));
	e->cmd = -1;
	return e;
}

int emulink_attach_floppy(EMULINK *e)
{
	for (int j = 0; fmt[j].sectors; j++) {
		/* some programs add a description of the image after its last sector */
		uint32_t sectors = (uint32_t) fmt[j].sectors * fmt[j].tracks * fmt[j].heads;
		if (host_disk_sectors() >= sectors && host_disk_sectors() - sectors < 8) {
			e->fdfmti[0] = j;
			e->fdd[0] = true;
			return 0;
		}
	}
	return -1;
}

/* the parts can have any size, but the disk only has whole sectors */
static bool emulink_transfer(EMULINK *e, uint8_t *buf, int len, bool write)
{
	while (len > 0) {
		uint32_t offset = e->position % 512;
		int n = len < 512 - (int) offset ? len : 512 - (int) offset;
		if (offset == 0 && !write && !host_disk_read(e->position / 512, e->sector, 1))
			return false;
		if (write)
			memcpy(e->sector + offset, buf, n);
		else
			memcpy(buf, e->sector + offset, n);
		if (write && offset + n == 512 && !host_disk_write(e->position / 512, e->sector, 1))
			return false;
		e->position += n;
		buf += n;
		len -= n;
	}
	return true;
}

uint32_t emulink_status_read(void *s)
{
	EMULINK *e = s;
	return e->status;
}

/* The guest's drive, cylinder, head, sector and count name sectors of an
   image that is there: nothing outside fdd[]; a first sector the disk has
   (a sector number past the track's, or a head it lacks, is not found, as
   on a real drive, rather than read from somewhere else); and no seek past
   the end of the image, which a write would make longer. */
static int emulink_range_ok(EMULINK *e)
{
	if (e->args[0] >= 2 || !e->fdd[e->args[0]])
		return 0;
	const struct fdfmt *f = &(fmt[e->fdfmti[e->args[0]]]);
	int64_t c = e->args[1] >> 16;
	int64_t h = (e->args[1] >> 8) & 0xff;
	int64_t s = e->args[1] & 0xff;
	if (c >= f->tracks || h >= f->heads || s < 1 || s > f->sectors)
		return 0;
	int64_t total = (int64_t) f->sectors * f->tracks * f->heads;
	int64_t lba = (c * f->heads + h) * f->sectors + (s - 1);
	return lba + (int64_t) e->args[2] <= total;
}

static void exec_cmd(EMULINK *e)
{
	switch (e->cmd) {
	case 0:
		e->status = 0xaa55ff00;
		e->cmd = -1;
		break;
	case 0x100:
		e->status = 0;
		if (e->fdd[0])
			e->status |= 0x40;
		if (e->fdd[1])
			e->status |= 0x04;
		e->cmd = -1;
		break;
	case 0x101:
	case 0x102:
		if (e->argi == 3) {
			if (!emulink_range_ok(e)) {
				e->status = -EIO;
				e->cmd = -1;
				break;
			}
			if (e->args[0] < 2) {
				int c = e->args[1] >> 16;
				int h = (e->args[1] >> 8) & 0xff;
				int s = e->args[1] & 0xff;
				const struct fdfmt *f = &(fmt[e->fdfmti[e->args[0]]]);
				int lba = (c * f->heads + h) * f->sectors + (s - 1);
				e->position = 512 * lba;
				e->status = 0;
				e->dataleft = 512 * e->args[2];
			}
		}
		break;
	case -1:
		break;
	}
}

void emulink_cmd_write(void *s, uint32_t val)
{
	EMULINK *e = s;
	e->cmd = val;
	e->argi = 0;
	exec_cmd(e);
}

void emulink_data_write(void *s, uint32_t val)
{
	EMULINK *e = s;
	if (e->argi < 4) {
		e->args[e->argi++] = val;
	}
	exec_cmd(e);
}

int emulink_data_write_string(void *s, uint8_t *buf, int size, int count)
{
	EMULINK *e = s;
	switch (e->cmd) {
	case 0x102: // floppy write
		if (e->args[0] >= 2 || !e->fdd[e->args[0]])
			break;
		if (e->argi == 3) {
			int len = size * count;
			if (len > e->dataleft)
				break;
			if (!emulink_transfer(e, buf, len, true))
				break;
			e->dataleft -= len;
			if (e->dataleft == 0) {
				e->cmd = -1;
				e->status = 0;
				return count;
			}
			return count;
		}
		break;
	}
	e->cmd = -1;
	e->status = -1;
	return count;
}

int emulink_data_read_string(void *s, uint8_t *buf, int size, int count)
{
	EMULINK *e = s;
	switch (e->cmd) {
	case 0x101: // floppy read
		if (e->args[0] >= 2 || !e->fdd[e->args[0]])
			break;
		if (e->argi == 3) {
			int len = size * count;
			if (len > e->dataleft)
				break;
			if (!emulink_transfer(e, buf, len, false))
				break;
			e->dataleft -= len;
			if (e->dataleft == 0) {
				e->cmd = -1;
				e->status = 0;
				return count;
			}
			return count;
		}
		break;
	}
	e->cmd = -1;
	e->status = -1;
	return count;
}
