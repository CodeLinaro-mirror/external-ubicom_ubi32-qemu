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

#define MPT_DIVISOR 16

void ubicom32_ocp_timer_init (const struct ubicom32_board_t *def)
{
    memset(&ubicom32_timer, 0, sizeof(ubicom32_timer));
    ubicom32_timer.sys_com = calloc (def->num_timers, sizeof (uint32_t));
    ubicom32_timer.wd_cfg = 0x4D3C2B1A;
}


uint64_t ubicom32_ocp_timer_read (void *opaque, target_phys_addr_t addr, unsigned size)
{
    struct ocp_info *ocp = opaque;
    uint64_t val;

    switch (addr)
    {
	case MPT_VAL:
		val = qemu_get_clock_ns(vm_clock) / MPT_DIVISOR;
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
		val = qemu_get_clock_ns(vm_clock);
		break;
	default:
		if ((addr - SYS_COM)/4 <= ocp->def->num_timers)
		    val = ubicom32_timer.sys_com[(addr - SYS_COM)/4];
		else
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

void ubicom32_ocp_timer_write (void *opaque, target_phys_addr_t addr,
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
		    put_bytes (&ubicom32_timer.sys_com[(addr - SYS_COM)/4], val, addr % 4, size);
		/* Ignore writes to undefined timers */
    }
}
