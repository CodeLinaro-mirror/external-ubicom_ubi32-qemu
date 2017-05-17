/*
 * Ubicom32 Programmable Interrupt Controller support.
 *
 * Copyright (c) 2017 Michael Eager <eager@eagercon.com>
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

#include "hw.h"
#include "qemu-common.h"
#include "cpu.h"

qemu_irq *ubicom32_pic_init_cpu(UBICOM32CPU *cpu);

#define INT_STAT0  0x41

static void ubicom32_pic_cpu_handler(void *opaque, int irq, int level)
{
    UBICOM32CPU *cpu = opaque;
    CPUUBICOM32State *env = &cpu->env;
    int stat_reg_no = INT_STAT0 + (irq / 32);
    uint32_t irq_bit = 1 << irq % 32;
    int regno;

    if (level) {
        env->global_regs[GLOBAL_REG(stat_reg_no)] |= irq_bit;
    } else {
        env->global_regs[GLOBAL_REG(stat_reg_no)] &= ~irq_bit;
    }

    for (regno = INT_STAT0; regno < (INT_STAT0 + 4); regno++) {
      if (env->global_regs[GLOBAL_REG(regno)]) {
             cpu_interrupt(env, CPU_INTERRUPT_HARD);
	     return;
         }
    }
    cpu_reset_interrupt(env, CPU_INTERRUPT_HARD);
}

qemu_irq *ubicom32_pic_init_cpu(UBICOM32CPU *cpu)
{
    return qemu_allocate_irqs(ubicom32_pic_cpu_handler, cpu, NR_IRQS);
}
