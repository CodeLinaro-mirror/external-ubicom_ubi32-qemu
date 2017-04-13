/*
 *  UBICOM32 Machine
 *
 *  Copyright (c) 2009 Ubicom Inc.
 *  Written by Natarajan Gurumoorthy
 *  Modified by Michael Eager <eager@eagercon.com> based on OpenRISC
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see <http://www.gnu.org/licenses/>.
 */

#include "hw/hw.h"
#include "hw/boards.h"
#include "cpus.h"

static const VMStateDescription vmstate_cpu = {
    .name = "cpu",
    .fields = (VMStateField[]) {
        VMSTATE_UINT32_ARRAY(thread_regs, CPUUBICOM32State, 64),
        VMSTATE_UINT32(pc, CPUUBICOM32State),
        VMSTATE_UINT32(thread_number, CPUUBICOM32State),
        VMSTATE_UINT32(cc_sr_index, CPUUBICOM32State),
        VMSTATE_END_OF_LIST()
    }
};

void cpu_save(QEMUFile *f, void *opaque)
{
    vmstate_save_state(f, &vmstate_cpu, opaque);
}

int cpu_load(QEMUFile *f, void *opaque, int version_id)
{
    return vmstate_load_state(f, &vmstate_cpu, opaque, version_id);
}

void Ubicom32_dump_env (CPUUBICOM32State *env)
{
   int i;

   printf ("   Ubicom32 state:  Current PC = 0x%8.8x\n", env->current_pc);
   for (i = 0; i < 16; i++)
     printf ("\tD%2.2d = 0x%8.8x%c", i, env->thread_regs[REGISTER_D0 + i], ((i + 1) % 4) ? ' ' : '\n');
   for (i = 0; i < 8; i++)
     printf ("\tA%2.2d = 0x%8.8x%c", i, env->thread_regs[REGISTER_A0 + i], ((i + 1) % 4) ? ' ' : '\n');
   printf ("\tACC0 = 0x%8.8x:%8.8x, ACC1 = 0x%8.8x:%8.8x\n", env->thread_regs[REGISTER_ACC0_HI],
     env->thread_regs[REGISTER_ACC0_LO], env->thread_regs[REGISTER_ACC1_HI], env->thread_regs[REGISTER_ACC1_LO]);
   printf ("\tPC = 0x%8.8x, PREVIOUS_PC = 0x%8.8x, UCSR = 0x%8.8x\n",
     env->thread_regs[REGISTER_PC], env->thread_regs[REGISTER_PREVIOUS_PC], env->thread_regs[REGISTER_UCSR]);
   printf ("\tCHIPID = 0x%8.8x, MT_TRAP_EN = 0x%8.8x, MT_TRAP = 0x%8.8x\n",
     env->global_regs[GLOBAL_REG(REGISTER_CHIP_ID)], env->global_regs[GLOBAL_REG(REGISTER_MT_TRAP_EN)],
     env->global_regs[GLOBAL_REG(REGISTER_MT_TRAP)]);
}
