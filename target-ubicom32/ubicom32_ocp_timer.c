/*
 *  UBICOM32 timer emulation
 *
 *  Copyright (c) 2017 Eager Consulting
 *  Michael Eager <eager@eagercon.com>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see <http://www.gnu.org/licenses/>.
 */


#include <stdint.h>
#include "hw/boards.h"
#include "qemu-timer.h"
#include "memory.h"
#include "ubicom32_ocp.h"

/* Ubi32 Timer */
struct ubicom32_io_timer {
    uint32_t rt_com;
    uint32_t tkey;
    uint32_t wd_com;
    uint32_t wd_cfg;
    uint32_t *sys_com;
} ubicom32_timer;

#define MPT_VAL 0x00
#define RT_COM  0x04
#define TKEY    0x08
#define WD_COM  0x0c
#define WD_CFG  0x10
#define SYS_VAL 0x14
#define SYS_COM 0x18

#define MPT_CLOCK_DIVISOR 16

static struct QEMUTimer *sysval_timer;
static int next_syscom;
static int sys_clock_divisor = 1;
static MemoryRegion ubicom32_ocp_timer;

/* Set QEMU timer to next SYS_COM timer value.  */
static void
ubicom32_ocp_timer_set (struct ocp_info *ocp)
{
  int i;
  uint32_t now; 
  uint32_t next = -1;

  now = qemu_get_clock_ns(vm_clock) / sys_clock_divisor;
  next_syscom = -1;

  /* Find compare which will trigger next.  */
  for (i = 0; i < ocp->def->num_timers; i++)
  {
	if ((now < ubicom32_timer.sys_com[i]) 
	    &&  ubicom32_timer.sys_com[i] < next)
	{
	  next = ubicom32_timer.sys_com[i];
	  next_syscom = i;
	}
  }

  if (next_syscom != -1)
  {
    qemu_mod_timer(sysval_timer, next * sys_clock_divisor);
  }
}

static void 
ubicom32_sysval_timer_cb (void *opaque)
{
    struct ocp_info *ocp = opaque;

    qemu_irq_raise(ocp->ubi_irq[32 + next_syscom]);
    ubicom32_ocp_timer_set(ocp);
}


static uint64_t 
ubicom32_ocp_timer_read (void *opaque, target_phys_addr_t addr, unsigned size)
{
    struct ocp_info *ocp = opaque;
    uint64_t val;

    switch (addr)
    {
	case MPT_VAL:
		val = qemu_get_clock_ns(vm_clock) / (MPT_CLOCK_DIVISOR * sys_clock_divisor);
		break;
	case RT_COM:
		val = ubicom32_timer.rt_com;
		break;
	case TKEY:
		val = ubicom32_timer.tkey;
		break;
	case WD_COM:
		val = ubicom32_timer.wd_com;
		break;
	case WD_CFG:
		val = ubicom32_timer.wd_cfg;
		break;
	case SYS_VAL:
		val = qemu_get_clock_ns(vm_clock) / sys_clock_divisor;
		break;
	default:
		if ((addr - SYS_COM)/4 <= ocp->def->num_timers)
		    val = ubicom32_timer.sys_com[(addr - SYS_COM)/4];
		else
		    /* Read from undefined compare register returns zero.  */
		    val = 0;
    }
    return val;
}

static void put_bytes (uint32_t *target, uint64_t val, unsigned offset, unsigned size)
{
#ifdef TARGET_WORDS_BIGENDIAN
    unsigned char *dest = (unsigned char *)target + (3 - offset);
    while (size--) {
        *dest-- = val & 0x000000ff;
        val >>= 8;
    }
#else
    unsigned char *dest = (unsigned char *)target + offset;
    while (size--) {
        *dest++ = val & 0x000000ff;
        val >>= 8;
    }
#endif
}

static void
ubicom32_ocp_timer_write (void *opaque, target_phys_addr_t addr,
			      uint64_t val, unsigned size)
{
    struct ocp_info *ocp = opaque;

    switch (addr)
    {
	case MPT_VAL:	/* Read only register */
		break;
	case RT_COM:
		put_bytes (&ubicom32_timer.rt_com, val, addr % 4, size);
		break;
	case TKEY:
		put_bytes (&ubicom32_timer.tkey, val, addr % 4, size);
		break;
	case WD_COM:
		if (ubicom32_timer.tkey == 0xA1B2C3D4)
		  put_bytes (&ubicom32_timer.wd_com, val, addr % 4, size);
		break;
	case WD_CFG:
		if (ubicom32_timer.tkey == 0xA1B2C3D4)
		  put_bytes (&ubicom32_timer.wd_cfg, val, addr % 4, size);
		break;
	case SYS_VAL:	/* Read only register */
		break;
	default:
		if ((addr - SYS_COM) < ocp->def->num_timers * 4)
		{
		    put_bytes (&ubicom32_timer.sys_com[(addr - SYS_COM)/4], val, addr % 4, size);
		    ubicom32_ocp_timer_set(ocp);
		}
		/* Ignore writes to undefined timer compare registers.  */
    }
}

static const MemoryRegionOps ubicom32_ocp_timer_ops = {
    .read = ubicom32_ocp_timer_read,
    .write = ubicom32_ocp_timer_write,
    .endianness = DEVICE_NATIVE_ENDIAN,
};

void ubicom32_ocp_timer_init (MemoryRegion *address_space, const struct ubicom32_board_t *def)
{
    memory_region_init_io (&ubicom32_ocp_timer, &ubicom32_ocp_timer_ops, &ubicom32_ocp_info, "OCP_TIMER", 0x100);
    memory_region_add_subregion(address_space, def->ocp_base + def->timer_offset, &ubicom32_ocp_timer);

    memset(&ubicom32_timer, 0, sizeof(ubicom32_timer));
    ubicom32_timer.sys_com = calloc (def->num_timers, sizeof (uint32_t));
    sysval_timer = qemu_new_timer_ns (vm_clock, &ubicom32_sysval_timer_cb, &ubicom32_ocp_info);
    if (use_icount) 
    {
      sys_clock_divisor = 1;
    } else {
      sys_clock_divisor = 10000;
    }
    ubicom32_timer.wd_cfg = 0x4D3C2B1A;
}
