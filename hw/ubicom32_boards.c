/*
 * QEMU/UBICOM32 pseudo-board
 *
 *  Copyright (c) 2009 Ubicom Inc.
 *  Written by Nat Gurumoorthy
 *  Modified 2012 by Michael Eager.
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
#include "ubicom32_ocp.h"
#include "qemu-config.h"

static struct _loaderparams {
    int ram_size;
    const char *kernel_filename;
    const char *kernel_cmdline;
    //const char *initrd_filename;
} loaderparams;

struct _verilog_load {
    FILE * fp;
    uint32_t remaining;
    char *ptr;
    char buffer[4096];
} v_load;

static void read_vlog_data(void)
{
    if (v_load.remaining) {
	/*
	 * There is some unused data in the buffer. Move it to the head
	 * of the buffer.
	 */
	memcpy(v_load.buffer, v_load.ptr, v_load.remaining);

	v_load.ptr = v_load.buffer + v_load.remaining;
    } else {
	v_load.ptr = v_load.buffer;
    }

    /*
     * Read data from file.
     */
    v_load.remaining += fread(v_load.ptr, 1, (4096 - v_load.remaining), v_load.fp);
    v_load.ptr = v_load.buffer;
}

static void load_verilog(const char *verilog_filename)
{
    uint32_t data;
    uint32_t address = 0xffffffff;
    /*
     * Open the verilog file and start consuming the data.
     */
    v_load.fp = fopen(verilog_filename, "rb");
    if (!v_load.fp) {
	printf("Unable top open %s for verilog input. Bye.\n", verilog_filename);
	exit(1);
    }

    /*
     * Read the first 4k of data.
     */
    v_load.ptr = v_load.buffer;
    v_load.remaining = 0;
    read_vlog_data();

    while (v_load.remaining) {
	/*
	 * Scan the buffer looking for @, /, or 0-9, a-f, A-F.
	 */
	if (('0' <= *v_load.ptr &&  *v_load.ptr <= '9') ||
	    ('a' <= *v_load.ptr &&  *v_load.ptr <= 'f') ||
	    ('A' <= *v_load.ptr &&  *v_load.ptr <= 'F')) {
	    /*
	     * Start of a hexadecimal string. There should be at least 8 bytes in the buffer.
	     */
	    if (v_load.remaining < 8) {
		/*
		 * get more data
		 */
		read_vlog_data();
	    }

	    sscanf(v_load.ptr, "%8x", &data);
	    v_load.ptr += 8;
	    v_load.remaining -= 8;

	    if (v_load.remaining == 0) {
		read_vlog_data();

		if (v_load.remaining == 0) {
		    break;
		}
	    }

	    if (address == 0xffffffff) {
		/*
		 * No valid address to put the data into. Ignore the input.
		 */
		printf("No valid address to put data into. Skipping.\n");
		continue;
	    }

	    /*
	     * Store the data to the given address.
	     */
	    stl_phys(address, data);
	    address += 4;
	} else if (*v_load.ptr == '@') {
	    /*
	     * Start of a @ + hexadecimal string. There should be at least 9 bytes in the buffer.
	     */
	    if (v_load.remaining < 9) {
		/*
		 * get more data
		 */
		read_vlog_data();
		if (v_load.remaining == 0) {
		    break;
		}
	    }

	    sscanf(&v_load.ptr[1], "%8x", &address);
	    v_load.ptr += 9;
	    v_load.remaining -= 9;
	    if (v_load.remaining == 0) {
		read_vlog_data();

		if (v_load.remaining == 0) {
		    break;
		}
	    }
	} else if (*v_load.ptr == '/') {
	    int found_new_line = 0;
	    /*
	     * Start of a comment string. There should be at least 2 bytes in the buffer.
	     */
	    if (v_load.remaining < 2) {
		/*
		 * get more data
		 */
		read_vlog_data();
		if (v_load.remaining == 0) {
		    break;
		}
	    }

	    /*
	     * Hunt looking for \n.
	     */
	find_new_line:
	    while (v_load.remaining) {
		v_load.remaining--;
		if (*v_load.ptr++ == '\n') {
		    found_new_line = 1;
		    break;
		}
	    }

	    if (v_load.remaining == 0) {
		read_vlog_data();

		if (v_load.remaining == 0) {
		    break;
		}
		if (found_new_line == 0) {
		    goto find_new_line;
		}
	    }
	} else {
	    v_load.remaining--;
	    v_load.ptr++;
	    if (v_load.remaining == 0) {
		read_vlog_data();

		if (v_load.remaining == 0) {
		    break;
		}
	    }
	}
    }
}

static void load_kernel (CPUUBICOM32State *env)
{
    int64_t entry, kernel_low, kernel_high;
    long kernel_size;
    //long initrd_size;
    //ram_addr_t initrd_offset;
    int big_endian;

#ifdef TARGET_WORDS_BIGENDIAN
    big_endian = 1;
#else
    big_endian = 0;
#endif

    kernel_size = load_elf(loaderparams.kernel_filename, NULL, NULL,
                           (uint64_t *)&entry, (uint64_t *)&kernel_low,
                           (uint64_t *)&kernel_high, big_endian, ELF_MACHINE, 0);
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

static int ubicom32_set_mapfile (QemuOpts *opts, void *opaque)
{
    const char *str;

    if ((str = qemu_opt_get (opts, "name"))) ubicom32_board_config.name = str;
    if ((str = qemu_opt_get (opts, "cpu_name"))) ubicom32_board_config.cpu_name = str;
    ubicom32_board_config.chip_id = qemu_opt_get_number (opts, "chip_id",
							 ubicom32_board_config.chip_id);
    ubicom32_board_config.hrt0_base = qemu_opt_get_number (opts, "hrt0_base",
							   ubicom32_board_config.hrt0_base);
    ubicom32_board_config.hrt1_base = qemu_opt_get_number (opts, "hrt1_base",
							   ubicom32_board_config.hrt1_base);
    ubicom32_board_config.nrt_base = qemu_opt_get_number (opts, "nrt_base",
							  ubicom32_board_config.nrt_base);
    ubicom32_board_config.flash_base = qemu_opt_get_number (opts, "flash_base",
							    ubicom32_board_config.flash_base);
    ubicom32_board_config.flash_size = qemu_opt_get_number (opts, "flash_size",
							    ubicom32_board_config.flash_size);
    ubicom32_board_config.ocm_base = qemu_opt_get_number (opts, "ocm_base",
							  ubicom32_board_config.ocm_base);
    ubicom32_board_config.ocm_size = qemu_opt_get_number (opts, "ocm_size",
							  ubicom32_board_config.ocm_size);
    ubicom32_board_config.ddr_base = qemu_opt_get_number (opts, "ddr_base",
							  ubicom32_board_config.ddr_base);
    ubicom32_board_config.ddr_size = qemu_opt_get_number (opts, "ddr_size",
							  ubicom32_board_config.ddr_size);
    ubicom32_board_config.ocp_base = qemu_opt_get_number (opts, "ocp_base",
							  ubicom32_board_config.ocp_base);
    ubicom32_board_config.ocp_size = qemu_opt_get_number (opts, "ocp_size",
							  ubicom32_board_config.ocp_size);
    ubicom32_board_config.io_base = qemu_opt_get_number (opts, "io_base",
							 ubicom32_board_config.io_base);
    ubicom32_board_config.io_size = qemu_opt_get_number (opts, "io_size",
							 ubicom32_board_config.io_size);
    ubicom32_board_config.ether_base = qemu_opt_get_number (opts, "ether_base",
							    ubicom32_board_config.ether_base);
    ubicom32_board_config.ether_size = qemu_opt_get_number (opts, "ether_size",
							    ubicom32_board_config.ether_size);
    ubicom32_board_config.timer_offset = qemu_opt_get_number (opts, "timer_offset",
							      ubicom32_board_config.timer_offset);
    ubicom32_board_config.mailbox_offset = qemu_opt_get_number (opts, "mailbox_offset",
							        ubicom32_board_config.mailbox_offset);
    ubicom32_board_config.mmu_offset = qemu_opt_get_number (opts, "mmu_offset",
							    ubicom32_board_config.mmu_offset);
    ubicom32_board_config.pll_offset = qemu_opt_get_number (opts, "pll_offset",
							    ubicom32_board_config.pll_offset);
    ubicom32_board_config.hash0_offset = qemu_opt_get_number (opts, "hash0_offset",
							    ubicom32_board_config.hash0_offset);
    ubicom32_board_config.hash1_offset = qemu_opt_get_number (opts, "hash1_offset",
							    ubicom32_board_config.hash1_offset);
    ubicom32_board_config.num_threads = qemu_opt_get_number (opts, "num_threads",
							     ubicom32_board_config.num_threads);
    ubicom32_board_config.num_timers = qemu_opt_get_number (opts, "num_timers",
							    ubicom32_board_config.num_timers);
    ubicom32_board_config.num_interrupts = qemu_opt_get_number (opts, "num_interrupts",
							        ubicom32_board_config.num_interrupts);
    ubicom32_board_config.has_mmu = qemu_opt_get_number (opts, "has_mmu",
							 ubicom32_board_config.has_mmu);
    ubicom32_board_config.mapped_base = qemu_opt_get_number (opts, "mapped_base",
							     ubicom32_board_config.mapped_base);
    ubicom32_board_config.mapped_size = qemu_opt_get_number (opts, "mapped_size",
							    ubicom32_board_config.mapped_size);
    ubicom32_board_config.reset_vector = qemu_opt_get_number (opts, "reset_vector",
							      ubicom32_board_config.reset_vector);
    ubicom32_board_config.num_dranges = qemu_opt_get_number (opts, "num_dranges",
							      ubicom32_board_config.num_dranges);
    ubicom32_board_config.num_iranges = qemu_opt_get_number (opts, "num_iranges",
							      ubicom32_board_config.num_iranges);
    ubicom32_board_config.ddr_check_base = qemu_opt_get_number (opts, "ddr_check_base",
							      ubicom32_board_config.ddr_check_base);
    ubicom32_board_config.ddr_check_size = qemu_opt_get_number (opts, "ddr_check_size",
							      ubicom32_board_config.ddr_check_size);
    return 0;
}

static uint32_t *find_valid_insn (const char *cpu_name)
{
    struct ubicom32_valid_insn_t *valid;

    for (valid = ubicom32_valid_insn; valid->name; valid++) {
        if (strcmp (cpu_name, valid->name) == 0)
	    return valid->valid_insn;
        }
    return NULL;
}

void ubicom32_init_config (void)
{
    static int ubicom32_config_initialized = 0;

    /* Only do this once.  */
    if (ubicom32_config_initialized)
        return;

    qemu_opts_foreach (qemu_find_opts("mapfile"), ubicom32_set_mapfile, 
		       NULL, 0);

    ubicom32_board_config.valid_insn =
	find_valid_insn (ubicom32_board_config.cpu_name);
    if (!ubicom32_board_config.valid_insn) {
        printf ("Invalid Ubicom32 processor version %s\n",
		ubicom32_board_config.cpu_name);
        exit(1);
    }

    ubicom32_cpu_reset_global ();

    ubicom32_config_initialized = 1;
}

/* FIXME
 * There is not a clear distinction between CPU and board initialization.
 */

static
void ubicom32_board_common_init (ram_addr_t ram_size,
			   	 const char *boot_device,
				 const char *kernel_filename, const char *kernel_cmdline,
			   	 const char *initrd_filename)
{
    UBICOM32CPU *cpu = NULL;
    CPUUBICOM32State *env = NULL;
    const struct ubicom32_board_t *def = &ubicom32_board_config;
/* FIXME - multiple memory regions? */
    MemoryRegion *address_space_mem = get_system_memory();
    MemoryRegion *ddr_ram = g_new(MemoryRegion, 1);
    MemoryRegion *flash_ram = g_new(MemoryRegion, 1);
    MemoryRegion *ocm_ram = g_new(MemoryRegion, 1);
    uint32_t i;
    int bios_size;
    QemuOpts *machine_opts;
    const char *verilog_filename;

    /* Read board configuration file. */
    ubicom32_init_config ();
 
    for (i=0; i < def->num_threads; i++) {
	cpu = cpu_ubicom32_init(def->cpu_name);

	if (!cpu) {
	    fprintf(stderr, "qemu: Unable to find Ubicom32 CPU %s definition\n", def->cpu_name);
	    exit(1);
	}

	env = &cpu->env;
	
	env->thread_number = i;
	threads[i] = env;
	
	if (i == 0) {
	    qemu_register_reset(main_cpu_reset, cpu);
	} else {
	    qemu_register_reset(secondary_cpu_reset, cpu);
	    env->stopped = 1;
	}
    }

    memory_region_init_ram(ddr_ram, "ubicom32.ddr_ram", def->ddr_size);
    vmstate_register_ram_global(ddr_ram);
    memory_region_add_subregion(address_space_mem, def->ddr_base, ddr_ram);

    memory_region_init_ram(flash_ram, "ubicom32.flash_ram", def->flash_size);
    vmstate_register_ram_global(flash_ram);
    memory_region_add_subregion(address_space_mem, def->flash_base, flash_ram);

    memory_region_init_ram(ocm_ram, "ubicom32.ocm_ram", def->ocm_size);
    vmstate_register_ram_global(ocm_ram);
    memory_region_add_subregion(address_space_mem, def->ocm_base, ocm_ram);

    /*
     * Get the off chip peripherals allocated and initialized.
     */
    
    ubicom32_ocp_init(address_space_mem, env, def);
    
    /* load the BIOS image. */
    if (bios_name) {
	bios_size = load_image_targphys(bios_name,def->flash_base,
					def->flash_size);
    } else {
	bios_size = -1;
    }
    
    /*
     * Load kernel if there is one.
     */
    if (kernel_filename) {
	loaderparams.ram_size = ram_size;
	loaderparams.kernel_filename = kernel_filename;
	loaderparams.kernel_cmdline = kernel_cmdline;
	//loaderparams.initrd_filename = initrd_filename;
	load_kernel(env);
    }

    /*
     * Load a verilog image it the user has provided it.
     */
    machine_opts = qemu_opts_find(qemu_find_opts("machine"), 0);
    verilog_filename = qemu_opt_get(machine_opts, "verilog");
    if (verilog_filename) {
	load_verilog(verilog_filename);
    }
}

static
void ubicom32_board_init (ram_addr_t ram_size,
			       const char *boot_device,
			       const char *kernel_filename, const char *kernel_cmdline,
			       const char *initrd_filename, const char *cpu_model)
{
    // CPUUBICOM32State *env = NULL;
/* FIXME - multiple memory regions? */
    // MemoryRegion *address_space_mem = get_system_memory();
    // MemoryRegion *ram = g_new(MemoryRegion, 1);
    // uint32_t i;
    // ram_addr_t hrt0_offset;
    //ram_addr_t hrt1_offset;
    //ram_addr_t nrt_offset;
    // ram_addr_t flash_offset;
    // ram_addr_t ocm_offset;
    // ram_addr_t ddr_offset;
    // char *filename;
    // int bios_size;

    ubicom32_board_common_init (ram_size, boot_device, kernel_filename, kernel_cmdline, 
			        initrd_filename);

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
/* FIXME */
//    memory_region_init_ram(ram, "hrt0", 1024);
//    memory_region_init_ram(ram, "flash", def->flash_size);
//    memory_region_init_ram(ram, "ocm", def->ocm_size);
//    memory_region_init_ram(ram, "ddr", def->ddr_size);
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
    // memory_region_add_subregion(address_space_mem, 0, ram);
#endif
}

static QEMUMachine ubicom32_board_machine = {
    .name = "ubicom32",
    .desc = "ubicom32 configurable board platform",
    .init = ubicom32_board_init,
    .max_cpus = 12,
    .is_default = 1,
};

static void ubicom32_machine_init(void)
{
    qemu_register_machine(&ubicom32_board_machine);
}

machine_init(ubicom32_machine_init);
