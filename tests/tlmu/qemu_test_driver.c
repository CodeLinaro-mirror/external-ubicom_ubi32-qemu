/*
 * QEMU/TLMu driver for GCC/GDB testing.
 *
 * This driver can be used in place of qemu-system-ubicom32el to execute
 * Ubi32 programs and return status.
 *
 *
 * Copyright (c) 2107 Michael J. Eager <eager@eagercon.com>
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
 */

#define TLMULIB "libtlmu-ubicom32el.so"
#define TLMUNAME "UBICOM32"
#define CPUVERSION "ubicom32v6"

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <pthread.h>

#include "tlmu.h"


struct ubicom32_board_t {
    const char *name;
    const char *cpu_name;
    uint32_t chip_id;
    uint32_t hrt0_base;
    uint32_t hrt1_base;
    uint32_t nrt_base;
    uint32_t flash_base;
    uint32_t flash_size;
    uint32_t ocm_base;
    uint32_t ocm_size;
    uint32_t ddr_base;
    uint32_t ddr_size;
    uint32_t ocp_base;
    uint32_t ocp_size;
    uint32_t io_base;
    uint32_t io_size;
    uint32_t ether_base;
    uint32_t ether_size;
    uint32_t timer_offset;
    uint32_t mailbox_offset;
    uint32_t mmu_offset;
    uint32_t pll_offset;
    uint32_t num_threads;
    uint32_t num_timers;
    uint32_t num_interrupts;
    uint32_t has_mmu;
    uint32_t mapped_base;
    uint32_t mapped_size;
    uint32_t reset_vector;
    uint32_t num_dranges;
    uint32_t num_iranges;
    uint32_t *valid_insn;
} ubicom32_board_config;


unsigned char *flash_memory;
unsigned char *ocm_memory;
unsigned char *ddr_memory;


int ubicom32_parse_mapfile_option (const char *name, const char *value)
{
    unsigned int larg = strtoul (value, NULL, 0);

    if (strcmp (name, "name") == 0)
      ubicom32_board_config.name = strdup(value);
    else if (strcmp (name, "cpu_name") == 0)
      ubicom32_board_config.cpu_name = strdup(value);
    else if (strcmp (name, "chip_id") == 0)
      ubicom32_board_config.chip_id = larg;
    else if (strcmp (name, "hrt0_base") == 0)
      ubicom32_board_config.hrt0_base = larg;
    else if (strcmp (name, "hrt1_base") == 0)
      ubicom32_board_config.hrt1_base = larg;
    else if (strcmp (name, "nrt_base") == 0)
      ubicom32_board_config.nrt_base = larg;
    else if (strcmp (name, "flash_base") == 0)
      ubicom32_board_config.flash_base = larg;
    else if (strcmp (name, "flash_size") == 0)
      ubicom32_board_config.flash_size = larg;
    else if (strcmp (name, "ocm_base") == 0)
      ubicom32_board_config.ocm_base = larg;
    else if (strcmp (name, "ocm_size") == 0)
      ubicom32_board_config.ocm_size = larg;
    else if (strcmp (name, "ddr_base") == 0)
      ubicom32_board_config.ddr_base = larg;
    else if (strcmp (name, "ddr_size") == 0)
      ubicom32_board_config.ddr_size = larg;
    else if (strcmp (name, "ocp_base") == 0)
      ubicom32_board_config.ocp_base = larg;
    else if (strcmp (name, "ocp_size") == 0)
      ubicom32_board_config.ocp_size = larg;
    else if (strcmp (name, "io_base") == 0)
      ubicom32_board_config.io_base = larg;
    else if (strcmp (name, "io_size") == 0)
      ubicom32_board_config.io_size = larg;
    else if (strcmp (name, "ether_base") == 0)
      ubicom32_board_config.ether_base = larg;
    else if (strcmp (name, "ether_size") == 0)
      ubicom32_board_config.ether_size = larg;
    else if (strcmp (name, "timer_offset") == 0)
      ubicom32_board_config.timer_offset = larg;
    else if (strcmp (name, "mailbox_offset") == 0)
      ubicom32_board_config.mailbox_offset = larg;
    else if (strcmp (name, "mmu_offset") == 0)
      ubicom32_board_config.mmu_offset = larg;
    else if (strcmp (name, "pll_offset") == 0)
      ubicom32_board_config.pll_offset = larg;
    else if (strcmp (name, "num_threads") == 0)
      ubicom32_board_config.num_threads = larg;
    else if (strcmp (name, "num_timers") == 0)
      ubicom32_board_config.num_timers = larg;
    else if (strcmp (name, "num_interrupts") == 0)
      ubicom32_board_config.num_interrupts = larg;
    else if (strcmp (name, "has_mmu") == 0)
      ubicom32_board_config.has_mmu = larg;
    else if (strcmp (name, "mapped_base") == 0)
      ubicom32_board_config.mapped_base = larg;
    else if (strcmp (name, "mapped_size") == 0)
      ubicom32_board_config.mapped_size = larg;
    else if (strcmp (name, "has_mmu") == 0)
      ubicom32_board_config.has_mmu = larg;
    else if (strcmp (name, "reset_vector") == 0)
      ubicom32_board_config.reset_vector = larg;
    else if (strcmp (name, "num_dranges") == 0)
      ubicom32_board_config.num_dranges = larg;
    else if (strcmp (name, "num_iranges") == 0)
      ubicom32_board_config.num_iranges = larg;
    else
    {
      printf ("Error:  unrecognized Ubicom32 configuration option: %s\n", name);
      return 1;
    }

    return 0;
}

void parse_mapfile (char *path)
{
  FILE *mapfile;
  char line[200];
  /* int num = 0; */
  char name[100], value[100];
  char *p;

  if ((mapfile = fopen (path, "r")) == NULL)
    {
      printf ("Cannot open mapfile %s\n", path);
      exit (1);
    }
  
  while (fgets (line, sizeof (line), mapfile))
    {
      line[strlen (line) - 1] = '\0';
      /* printf ("%d: %s\n", ++num, line); */
      for (p = line; *p && isblank(*p); p++) /* skip leading blanks */ ;
      if (*p == '#') continue;
      if (*p == '[') continue;
      if (*p == '\0') continue;
      sscanf (line, "%s = %s", name, value);
      p = value;
      if (*p == '"') 
	{
	  p++;
	  value[strlen (value) - 1] = '\0';
	}
      /* printf ("name = '%s', value = '%s'", name, p); */
      if (name[0] == '\0') continue;

      if (ubicom32_parse_mapfile_option (name, p)) 
	exit (1);
    }

  fclose (mapfile);
}
  
void allocate_memory (void)
{
  printf ("flash_base = 0x%8.8x, flash_size = 0x%8.8x\n", 
	  ubicom32_board_config.flash_base,
	  ubicom32_board_config.flash_size);
  flash_memory = calloc (ubicom32_board_config.flash_size, 1);
  if (flash_memory == NULL)
    {
      printf ("Unable to allocate 0x%8.8x bytes for flash memory\n",
	      ubicom32_board_config.flash_size);
      exit (1);
    }

  printf ("ocm_base = 0x%8.8x, ocm_size = 0x%8.8x\n", 
	  ubicom32_board_config.ocm_base,
	  ubicom32_board_config.ocm_size);
  ocm_memory = calloc (ubicom32_board_config.ocm_size, 1);
  if (ocm_memory == NULL)
    {
      printf ("Unable to allocate 0x%8.8x bytes for ocm memory\n",
	      ubicom32_board_config.ocm_size);
      exit (1);
    }

  printf ("ddr_base = 0x%8.8x, ddr_size = 0x%8.8x\n", 
	  ubicom32_board_config.ddr_base,
	  ubicom32_board_config.ddr_size);
  ddr_memory = calloc (ubicom32_board_config.ddr_size, 1);
  if (ddr_memory == NULL)
    {
      printf ("Unable to allocate 0x%8.8x bytes for ddr memory\n",
	      ubicom32_board_config.ddr_size);
      exit (1);
    }
}

void write_memory (void *opaque, int debug, int64_t clk, 
		   uint64_t addr, const void *data, int len)
{
  uint64_t offset;

  /* printf ("write_memory (debug = %d, addr = 0x%8.8lx, len = %d)\n",
	  debug, addr, len); */

  if (addr >= ubicom32_board_config.flash_base && 
      addr < (ubicom32_board_config.flash_base + 
	      ubicom32_board_config.flash_size))
    {
      offset = addr - ubicom32_board_config.flash_base;
      memcpy (flash_memory + offset, data, len);
    }
  else 
  if (addr >= ubicom32_board_config.ocm_base && 
      addr < (ubicom32_board_config.ocm_base + 
	      ubicom32_board_config.ocm_size))
    {
      offset = addr - ubicom32_board_config.ocm_base;
      memcpy (ocm_memory + offset, data, len);
    }
  else 
  if (addr >= ubicom32_board_config.ddr_base && 
      addr < (ubicom32_board_config.ddr_base + 
	      ubicom32_board_config.ddr_size))
    {
      offset = addr - ubicom32_board_config.ddr_base;
      memcpy (ddr_memory + offset, data, len);
    }
  else 
    {
      printf ("illegal memory write @ 0x%8.8lx\n", addr);
    }
}

void read_memory (void *opaque, int debug, int64_t clk, 
		  uint64_t addr, void *data, int len)
{
  uint64_t offset;

  /* printf ("read_memory (debug = %d, addr = 0x%8.8lx, len = %d)\n",
	  debug, addr, len); */

  if (addr >= ubicom32_board_config.flash_base && 
      addr < (ubicom32_board_config.flash_base + 
	      ubicom32_board_config.flash_size))
    {
      offset = addr - ubicom32_board_config.flash_base;
      memcpy (data, flash_memory + offset, len);
    }
  else 
  if (addr >= ubicom32_board_config.ocm_base && 
      addr < (ubicom32_board_config.ocm_base + 
	      ubicom32_board_config.ocm_size))
    {
      offset = addr - ubicom32_board_config.ocm_base;
      memcpy (data, ocm_memory + offset, len);
    }
  else 
  if (addr >= ubicom32_board_config.ddr_base && 
      addr < (ubicom32_board_config.ddr_base + 
	      ubicom32_board_config.ddr_size))
    {
      offset = addr - ubicom32_board_config.ddr_base;
      memcpy (data, ddr_memory + offset, len);
    }
  else 
    {
      printf ("illegal memory read @ 0x%8.8lx\n", addr);
    }
}

int bus_access (void *opaque, int64_t clk, int rw, 
		uint64_t addr, void *data, int len)
{
  if (rw) 
    write_memory (opaque, 0, clk, addr, data, len);
  else
    read_memory (opaque, 0, clk, addr, data, len);
  return 1;
}

void bus_access_dbg (void *opaque, int64_t clk, int rw, 
		    uint64_t addr, void *data, int len)
{
  if (rw) 
    write_memory (opaque, 1, clk, addr, data, len);
  else
    read_memory (opaque, 1, clk, addr, data, len);
}

void sync(void *opaque, int64_t time_ns)
{
}

void *run_tlmu (void *p)
{
  struct tlmu *instance = p;
  tlmu_run (instance);
  return NULL;
}

int main (int argc, char **argv)
{
  int argno;
  char *mapfile = NULL;
  struct tlmu emul;
  int err;
  pthread_t tid;

  /* Initialize TLMu and load library.  */
  tlmu_init (&emul, TLMUNAME);
  err = tlmu_load (&emul, TLMULIB);
  if (err) 
    {
      fprintf (stderr, "failed to load tlmu lib %s\n", TLMULIB);
      exit (err);
    }
  

  /* Use bare CPU core only.  */
  tlmu_append_arg (&emul, "-M");
  tlmu_append_arg (&emul, "tlm-mach");

  /* Count instructions.  */
  tlmu_append_arg (&emul, "-icount");
  tlmu_append_arg (&emul, "1");

  /* Enable tracing.  */
  tlmu_append_arg (&emul, "-d");
  tlmu_append_arg (&emul, "in_asm,exec,cpu");

  /* Specify CPU model.  */
  tlmu_append_arg (&emul, "-cpu");
  tlmu_append_arg (&emul, CPUVERSION);

  for (argno = 1; argno < argc; argno++) 
    {
      /* printf ("argv[%d] = '%s'\n", argno, argv[argno]); */

      /* Append each command line argument to TLMu args. */
      tlmu_append_arg (&emul, argv[argno]);

      if (strcmp (argv[argno], "-readconfig") == 0)
	{
	  mapfile = argv[argno+1];
	}
    }

  parse_mapfile (mapfile);

  allocate_memory();

  /* Register instance pointer for callbacks.  */
  tlmu_set_opaque (&emul, &emul);

  /* Register memory bus access callbacks. */
  tlmu_set_bus_access_cb (&emul, bus_access); 
  tlmu_set_bus_access_dbg_cb (&emul, bus_access_dbg); 

  tlmu_set_sync_cb (&emul, sync);

  /* Set TLM memory map. */
  tlmu_map_ram (&emul, "flash", ubicom32_board_config.flash_base,
	ubicom32_board_config.flash_size, 0);	/* Flash ROM */
  tlmu_map_ram (&emul, "ocm", ubicom32_board_config.ocm_base,
	ubicom32_board_config.ocm_size, 1);	/* OCM RAM */
  tlmu_map_ram (&emul, "ddr", ubicom32_board_config.ddr_base,
	ubicom32_board_config.ddr_size, 1);	/* DDR RAM */

  /* Tell TLMu to run program on CPU.  */
  tlmu_set_boot_state (&emul, TLMU_BOOT_RUNNING);

  /* Run QEMU/TLMu.  */
  pthread_create (&tid, NULL, run_tlmu, &emul);

  /* Wait for completion. */
  pthread_join (tid, NULL);
  


  return 0;
}
