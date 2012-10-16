/*
 * QEMU/UBICOM32 pseudo-board
 *
 *  Copyright (c) 2009 Ubicom Inc.
 *  Written by Nat Gurumoorthy
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * The pseudo board has timers.
 * The console io is simulated via the mailbox interface sitting in the OCP block.
 * The 8k has a mmu block while the 7k does not.
 */
#include "sysemu.h"
#include "boards.h"
#include "qemu-log.h"
#include "cpu.h"
#include "loader.h"
#include "memory.h"
#include "exec-memory.h"

static struct _loaderparams {
    int ram_size;
    const char *kernel_filename;
    const char *kernel_cmdline;
    //const char *initrd_filename;
} loaderparams;

static void load_kernel (CPUUBICOM32State *env)
{
    int64_t entry, kernel_low, kernel_high;
    long kernel_size;
    //long initrd_size;
    //ram_addr_t initrd_offset;

    kernel_size = load_elf(loaderparams.kernel_filename, NULL, NULL,
                           (uint64_t *)&entry, (uint64_t *)&kernel_low,
                           (uint64_t *)&kernel_high, 1, ELF_MACHINE, 0);
    if (kernel_size < 0) {
        fprintf(stderr, "qemu: could not load kernel '%s'\n",
                loaderparams.kernel_filename);
        exit(1);
    }
    
    /*
     * Ubicom32 will not have a initrd for the time being.
     */
}
static void main_cpu_reset(void *opaque)
{
    CPUUBICOM32State *env = (CPUUBICOM32State *)opaque;

    cpu_reset(env);
/* FIXME -- anything else needed to reset cpu? */
    // env->halted = 0;
}

static void secondary_cpu_reset(void *opaque)
{
    main_cpu_reset(opaque);
}


static
void ubicom32_board_common_init (ram_addr_t ram_size,
			   	 const char *boot_device,
				 const char *kernel_filename, const char *kernel_cmdline,
			   	 const char *initrd_filename, const struct ubicom32_board_t *def, 
				 const char *cpu_model)
{
    UBICOM32CPU * cpu = NULL;
    CPUUBICOM32State *env = NULL;
/* FIXME - multiple memory regions? */
    MemoryRegion *address_space_mem = get_system_memory();
    MemoryRegion *ram = g_new(MemoryRegion, 1);
    uint32_t i;
    ram_addr_t hrt0_offset;
    //ram_addr_t hrt1_offset;
    //ram_addr_t nrt_offset;
    ram_addr_t flash_offset;
    ram_addr_t ocm_offset;
    ram_addr_t ddr_offset;
    char *filename;
    int bios_size;

    for (i=0; i < def->num_threads; i++) {
	cpu = cpu_ubicom32_init(cpu_model);

	if (!cpu) {
	    fprintf(stderr, "qemu: Unable to find Unicom32 CPU %s definition\n", cpu_model);
	    exit(1);
	}

	env = &cpu->env;
	
	threads[i] = env;
	
	if (i == 0) {
	    qemu_register_reset(main_cpu_reset, cpu);
	} else {
	    qemu_register_reset(secondary_cpu_reset, cpu);
	    env->halted = 1;
	}
    }

}

static
void ubicom32_board_ip7k_init (ram_addr_t ram_size,
			 const char *boot_device,
			 const char *kernel_filename, const char *kernel_cmdline,
			 const char *initrd_filename, const char *cpu_model)
{
    CPUUBICOM32State *env = NULL;
/* FIXME - multiple memory regions? */
    MemoryRegion *address_space_mem = get_system_memory();
    MemoryRegion *ram = g_new(MemoryRegion, 1);
    uint32_t i;
    ram_addr_t hrt0_offset;
    //ram_addr_t hrt1_offset;
    //ram_addr_t nrt_offset;
    ram_addr_t flash_offset;
    ram_addr_t ocm_offset;
    ram_addr_t ddr_offset;
    char *filename;
    int bios_size;
    const struct ubicom32_board_t *def = ubicom32_find_board_by_name("ip7k");

    ubicom32_board_common_init (ram_size, boot_device, kernel_filename, kernel_cmdline, 
			        initrd_filename, def, "ubicom32v5");

    /*
     * Allocate various pieces of memory.
     */
#if 0
/* FIXME -- check. */
    hrt0_offset = qemu_ram_alloc(1024);
    //hrt1_offset = qemu_ram_alloc(64);
    //nrt_offset = qemu_ram_alloc(64);
    flash_offset = qemu_ram_alloc(def->flash_size);
    ocm_offset = qemu_ram_alloc(def->ocm_size);
    ddr_offset = qemu_ram_alloc(def->ddr_size);
#else
    memory_region_init_ram(ram, "hrt0", 1024);
    memory_region_init_ram(ram, "flash", def->flash_size);
    memory_region_init_ram(ram, "ocm", def->ocm_size);
    memory_region_init_ram(ram, "ddr", def->ddr_size);
#endif
    
#if 0
/* FIXME - Translate to current metaphor. */
    cpu_register_physical_memory(def->hrt0_base, 1024, hrt0_offset | IO_MEM_RAM);
    //cpu_register_physical_memory(def->hrt1_base, 64, hrt1_offset | IO_MEM_RAM);
    //cpu_register_physical_memory(def->nrt_base, 64, nrt_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->flash_base, def->flash_size, flash_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->ocm_base, def->ocm_size, ocm_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->ddr_base, def->ddr_size, ddr_offset | IO_MEM_RAM);
#else
    /* FIXME */
    memory_region_add_subregion(address_space_mem, 0, ram);
#endif

    /*
     * Get the off chip peripherals allocated and initialized.
     */
    
    ubicom32_ocp_init(env, def);
    
    /* load the BIOS image. */
    filename = qemu_find_file(QEMU_FILE_TYPE_BIOS, bios_name);
    if (bios_name) {
	bios_size = load_image_targphys(bios_name,def->flash_base,
					def->flash_size);
    } else {
	bios_size = -1;
    }
    
    /*
     * Load kernel if there is onle.
     */
    if (kernel_filename) {
	loaderparams.ram_size = ram_size;
	loaderparams.kernel_filename = kernel_filename;
	loaderparams.kernel_cmdline = kernel_cmdline;
	//loaderparams.initrd_filename = initrd_filename;
	load_kernel(env);
    }
}

static
void ubicom32_board_ip8k_init (ram_addr_t ram_size,
			       const char *boot_device,
			       const char *kernel_filename, const char *kernel_cmdline,
			       const char *initrd_filename, const char *cpu_model)
{
    CPUUBICOM32State *env = NULL;
/* FIXME - multiple memory regions? */
    MemoryRegion *address_space_mem = get_system_memory();
    MemoryRegion *ram = g_new(MemoryRegion, 1);
    uint32_t i;
    ram_addr_t hrt0_offset;
    //ram_addr_t hrt1_offset;
    //ram_addr_t nrt_offset;
    ram_addr_t flash_offset;
    ram_addr_t ocm_offset;
    ram_addr_t ddr_offset;
    char *filename;
    int bios_size;
    const struct ubicom32_board_t *def = ubicom32_find_board_by_name("ip8k");

    ubicom32_board_common_init (ram_size, boot_device, kernel_filename, kernel_cmdline, 
			        initrd_filename, def, "ubicom32v5");
    
    /*
     * Allocate various pieces of memory.
     */
#if 0
    hrt0_offset = qemu_ram_alloc(64);
    hrt1_offset = qemu_ram_alloc(64);
    nrt_offset = qemu_ram_alloc(64);
    flash_offset = qemu_ram_alloc(def->flash_size);
    ocm_offset = qemu_ram_alloc(def->ocm_size);
    ddr_offset = qemu_ram_alloc(def->ddr_size);
#else
    memory_region_init_ram(ram, "hrt0", 64);
    memory_region_init_ram(ram, "hrt1", 64);
    memory_region_init_ram(ram, "nrt", 64);
    memory_region_init_ram(ram, "flash", def->flash_size);
    memory_region_init_ram(ram, "ocm", def->ocm_size);
    memory_region_init_ram(ram, "ddr", def->ddr_size);
#endif
    
#if 0
/* FIXME - Translate to current metaphor. */
    /* Translate to current metaphor. */
    cpu_register_physical_memory(def->hrt0_base, 64, hrt0_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->hrt1_base, 64, hrt1_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->nrt_base, 64, nrt_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->flash_base, def->flash_size, flash_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->ocm_base, def->ocm_size, ocm_offset | IO_MEM_RAM);
    cpu_register_physical_memory(def->ddr_base, def->ddr_size, ddr_offset | IO_MEM_RAM);
#else
    /* FIXME */
    memory_region_add_subregion(address_space_mem, 0, ram);
#endif

    /*
     * Get the off chip peripherals allocated and initialized.
     */
    
    ubicom32_ocp_init(env, def);
    
    /* load the BIOS image. */
    if (bios_name) {
/* FIXME -- filename not used. */
        filename = qemu_find_file(QEMU_FILE_TYPE_BIOS, bios_name);
	bios_size = load_image_targphys(bios_name,def->flash_base,
					def->flash_size);
    } else {
	bios_size = -1;
    }
    
    /*
     * Load kernel if there is onle.
     */
    if (kernel_filename) {
	loaderparams.ram_size = ram_size;
	loaderparams.kernel_filename = kernel_filename;
	loaderparams.kernel_cmdline = kernel_cmdline;
	//loaderparams.initrd_filename = initrd_filename;
	load_kernel(env);
    }
}


static QEMUMachine ubicom32_ip7k_machine = {
    .name = "ubicom32_ip7k",
    .desc = "ubicom32 ip7k platform",
    .init = ubicom32_board_ip7k_init,
    .max_cpus = 10,
};

static QEMUMachine ubicom32_ip8k_machine = {
    .name = "ubicom32_ip8k",
    .desc = "ubicom32 ip8k platform",
    .init = ubicom32_board_ip8k_init,
    .max_cpus = 12,
    .is_default = 1,
};

static void ubicom32_machine_init(void)
{
    qemu_register_machine(&ubicom32_ip7k_machine);
    qemu_register_machine(&ubicom32_ip8k_machine);
}

machine_init(ubicom32_machine_init);
