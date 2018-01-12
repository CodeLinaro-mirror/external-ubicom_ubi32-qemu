/*
 *  QEMU Ubicom32 CPU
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

#include "cpu.h"
#include "qemu-common.h"
#include "qemu-config.h"
#include "qemu-debug.h"
#include "hw/hw.h"

/* FIXME: Should be dynamic - see ubicom32_board_t:num_threads.  */
CPUUBICOM32State *threads[NUM_CONTEXTS];
uint32_t ubicom32_global_registers[192];

static void init_globals(uint32_t *ptr, uint32_t init_val, uint32_t num_regs)
{
    while(num_regs--) {
	*ptr++ = init_val;
    }
}

/* Reset Ubicom32 global data.  */

void ubicom32_cpu_reset_global (void)
{
    if (qemu_loglevel_mask(CPU_LOG_RESET)) {
	qemu_log("CPU Reset Global\n");
    }

    /*
     * Set up mt_en, mt_active, mt_hpri, mt_dbg_active
     */
    ubicom32_global_registers[0x4e - 0x40] = 0x1;
    ubicom32_global_registers[0x53 - 0x40] = 0x1;
    ubicom32_global_registers[0x54 - 0x40] = 0x1;
    ubicom32_global_registers[0x51 - 0x40] = 0x1;

    /*
     * Reset i_rangeX_hi registers to 0xfffffffc
     */
    init_globals(&ubicom32_global_registers[0x80 - 0x40], 0xfffffffc, 8);

    /*
     * Reset i_rangeX_en to 0xfff
     */
    init_globals(&ubicom32_global_registers[0x90 - 0x40], 0xfff, 8);

    /*
     * Reset d_rangeX_hi registers to 0xfffffffc
     */
    init_globals(&ubicom32_global_registers[0x98 - 0x40], 0xfffffffc, 8);

    /*
     * Reset d_rangeX_en to 0xfff
     */
    init_globals(&ubicom32_global_registers[0xa8 - 0x40], 0xfff, 8);

    /*
     * Reset i_rangeX_user_en to 0xfff
     */
    init_globals(&ubicom32_global_registers[0xb0 - 0x40], 0xfff, 8);

    /*
     * Reset d_rangeX_user_en to 0xfff
     */
    init_globals(&ubicom32_global_registers[0xb8 - 0x40], 0xfff, 8);
}


/* CPUClass::reset() */

static void ubicom32_cpu_reset (CPUState *s)
{
    UBICOM32CPU *cpu = UBICOM32_CPU(s);
    CPUUBICOM32State *env = &cpu->env;

    if (qemu_loglevel_mask(CPU_LOG_RESET)) {
	qemu_log("CPU Reset (CPU %d)\n", env->cpu_index);
	log_cpu_state(env, 0);
    }

    memset(env, 0, offsetof(CPUUBICOM32State, breakpoints));

    tlb_flush(env, 1);

    /*
     * Set rosr from cpu->env.cpu_index
     */
    env->thread_regs[0x2e] = env->cpu_index << 2;

    /*
     * Set pc to reset_vector if set, otherwise flash base address.
     */
    if (env->def->reset_vector) {
      env->thread_regs[0x34] = env->def->reset_vector;
    } else {
      env->thread_regs[0x34] = env->def->flash_base;
    }

    /*
     * Setup chip_id from cpu->env.dev
     */
    env->global_regs[0x40 - 0x40] = env->def->chip_id;

    /*
     * Setup cc_sr_index;
     */
/* FIXME: Is this the correct chip ID? */
    if (env->def->chip_id == 0x00030002) {
	/*
	 * 7k. CSR is the cc reg.
	 */
	env->cc_sr_index = 0x2d;
    } else {
	/*
	 * 7k. CSR is the cc reg.
	 */
	env->cc_sr_index = 0x39;
    }
}

#if 0
static inline int ubicom32_feature(CPUUBICOM32State *env, int feature)
{
    return (cpu->env.features & (1u << feature)) != 0;
}
#endif

static inline void set_feature(UBICOM32CPU *cpu, int feature)
{
    cpu->feature |= feature;
}

static void ubicom32_cpu_realize(Object *obj, Error **errp)
{
    UBICOM32CPU *cpu = UBICOM32_CPU(obj);

    qemu_init_vcpu(&cpu->env);
    cpu_reset(CPU(cpu));
}

static void ubicom32_cpu_initfn(Object *obj)
{
    UBICOM32CPU *cpu = UBICOM32_CPU(obj);
    static int inited;

    cpu_exec_init(&cpu->env);

#ifndef CONFIG_USER_ONLY
    cpu_ubicom32_mmu_init(cpu);
#endif

    if (tcg_enabled() && !inited) {
        inited = 1;
        ubicom32_translate_init();
    }
}

/* CPU models */
/* FIXME -- Add processor specific features. */
static void ubicom32v5_initfn(Object *obj)
{
    //UBICOM32CPU *cpu = UBICOM32_CPU(obj);

    /* set_feature(cpu, UBICOM32_FEATURE_XXXX); */
}

static void ubicom32v6_initfn(Object *obj)
{
    //UBICOM32CPU *cpu = UBICOM32_CPU(obj);

    /* set_feature(cpu, UBICOM32_FEATURE_XXXX); */
}

typedef struct UBICOM32CPUInfo {
    const char *name;
    void (*initfn)(Object *obj);
} UBICOM32CPUInfo;

static const UBICOM32CPUInfo ubicom32_cpus[] = {
    { .name = "ubicom32v5",  .initfn = ubicom32v5_initfn },
    { .name = "ubicom32v6",  .initfn = ubicom32v6_initfn },
    { .name = "ubicom32v61",  .initfn = ubicom32v6_initfn },
};

static void ubicom32_cpu_class_init(ObjectClass *oc, void *data)
{
    UBICOM32CPU *occ = UBICOM32_CPU_CLASS(oc);
    CPUClass *cc = CPU_CLASS(occ);

    occ->parent_reset = cc->reset;
    cc->reset = ubicom32_cpu_reset;
}

static void cpu_register(const UBICOM32CPUInfo *info)
{
    TypeInfo type_info = {
        .name = info->name,
        .parent = TYPE_UBICOM32_CPU,
        .instance_size = sizeof(UBICOM32CPU),
        .instance_init = info->initfn,
        .class_size = sizeof(UBICOM32CPU),
    };

    type_register_static(&type_info);
}

static const TypeInfo ubicom32_cpu_type_info = {
    .name = TYPE_UBICOM32_CPU,
    .parent = TYPE_CPU,
    .instance_size = sizeof(UBICOM32CPU),
    .instance_init = ubicom32_cpu_initfn,
    .abstract = false,
    .class_size = sizeof(UBICOM32CPU),
    .class_init = ubicom32_cpu_class_init,
};

static void ubicom32_cpu_register_types(void)
{
    int i;

    type_register_static(&ubicom32_cpu_type_info);
    for (i = 0; i < ARRAY_SIZE(ubicom32_cpus); i++) {
        cpu_register(&ubicom32_cpus[i]);
    }
}

static void main_cpu_reset(void *opaque)
{
/* FIXME -- anything else needed to reset cpu? */
    UBICOM32CPU *cpu = opaque;
    cpu_reset(CPU(cpu));
}

static void secondary_cpu_reset(void *opaque)
{
    UBICOM32CPU *cpu = (UBICOM32CPU *) opaque;
    CPUUBICOM32State *env = &cpu->env;

    main_cpu_reset(opaque);
    env->stopped = 1;
    env->halted = 1;
}

static UBICOM32CPU *cpu_ubicom32_init_one (const char *cpu_name)
{
    UBICOM32CPU *cpu;
    static int tcg_inited = 0;

    if (!object_class_by_name(cpu_name)) {
        return NULL;
    }
    cpu = UBICOM32_CPU(object_new(cpu_name));
    cpu->env.cpu_model_str = cpu_name;

    cpu->env.def = &ubicom32_board_config;

    /* Point to global registers. */
    cpu->env.global_regs = ubicom32_global_registers;

    /* Set number of regs for GDB. */
    switch (cpu->env.def->chip_id) {
/* FIXME: put in correct number of regs. */
      case UBICOM32_7K_CHIP_ID:
      case UBICOM32_8K_CHIP_ID:
      case UBICOM32_AKRONITE_CHIP_ID:
	cpu->env.num_gdb_regs = 103;
	break;

      default:
	assert(0);
    }

    ubicom32_cpu_realize(OBJECT(cpu), NULL);

    if (!tcg_inited) {
	ubicom32_tcg_init();
	tcg_inited = 1;
    }

    threads[cpu->env.cpu_index] = &cpu->env;

    return cpu;
}

UBICOM32CPU *cpu_ubicom32_init (const char *cpu_name)
{
    int thread_no;
    UBICOM32CPU *cpu = NULL;
    const struct ubicom32_board_t *def = &ubicom32_board_config;

    /* Read board configuration file. */
    ubicom32_read_board_config ();

    for (thread_no=0; thread_no < def->num_threads; thread_no++) {
	cpu = cpu_ubicom32_init_one (def->cpu_name);

	if (!cpu) {
	    fprintf(stderr, "qemu: Unable to find Ubicom32 CPU %s definition\n", def->cpu_name);
	    exit(1);
	}

	if (thread_no == 0) {
	    qemu_register_reset(main_cpu_reset, cpu);
	} else {
	    qemu_register_reset(secondary_cpu_reset, cpu);
	}
    }

    return cpu;
}

bool ubicom32_cpu_has_work(CPUUBICOM32State *env)
{
    int mt_active = ubicom32_global_registers[0x4e - 0x40];
    int mt_dbg_active = ubicom32_global_registers[0x51 - 0x40];
    int mt_en = ubicom32_global_registers[0x53 - 0x40];
    int mt_i_blocked = ubicom32_global_registers[0x69 - 0x40];
    int mt_d_blocked = ubicom32_global_registers[0x6a - 0x40];

    /* A thread can be dispatched if all active flags are one.  */
    int enabled = mt_active & mt_dbg_active & mt_en;

    /* A thread can not be dispatched if blocked.  */
    enabled &= ~(mt_i_blocked | mt_d_blocked);

    enabled &= (1 << env->cpu_index);
    enabled = (enabled != 0);
    if (qemu_debug & DEBUG_CPU_EXEC)
        printf ("ubicom32_cpu_has_work: cpu_index = %d, enabled = %d\n", env->cpu_index,
		enabled);
    env->halted = !enabled;
    return enabled;
}

void ubicom32_update_all_cpu_enable(void)
{
    CPUUBICOM32State *env;

    for (env = first_cpu; env != NULL; env = env->next_cpu) {
	ubicom32_cpu_has_work(env);
    }
}


typedef struct UBICOM32CPUList {
    fprintf_function cpu_fprintf;
    FILE *file;
} UBICOM32CPUList;

/* Sort alphabetically by type name, except for "any". */
gint ubicom32_cpu_list_compare(gconstpointer a, gconstpointer b)
{
    ObjectClass *class_a = (ObjectClass *)a;
    ObjectClass *class_b = (ObjectClass *)b;
    const char *name_a, *name_b;

    name_a = object_class_get_name(class_a);
    name_b = object_class_get_name(class_b);
    if (strcmp(name_a, "any") == 0) {
        return 1;
    } else if (strcmp(name_b, "any") == 0) {
        return -1;
    } else {
        return strcmp(name_a, name_b);
    }
}

static void ubicom32_cpu_list_entry(gpointer data, gpointer user_data)
{
    ObjectClass *oc = data;
    UBICOM32CPUList *s = user_data;

    (*s->cpu_fprintf)(s->file, "  %s\n",
                      object_class_get_name(oc));
}

void cpu_ubicom32_list(FILE *f, fprintf_function cpu_fprintf)
{
    UBICOM32CPUList s = {
        .file = f,
        .cpu_fprintf = cpu_fprintf,
    };
    GSList *list;

    list = object_class_get_list(TYPE_UBICOM32_CPU, false);
    list = g_slist_sort(list, ubicom32_cpu_list_compare);
    (*cpu_fprintf)(f, "Available CPUs:\n");
    g_slist_foreach(list, ubicom32_cpu_list_entry, &s);
    g_slist_free(list);
}

type_init(ubicom32_cpu_register_types)
