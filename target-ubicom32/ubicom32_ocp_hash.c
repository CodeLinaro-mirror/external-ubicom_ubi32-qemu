/*
 *  UBICOM32 OCP hash block emulation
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

/* Two hash blocks are defined.
 *
 * See description in UBI32 Network Processor Implementation Specification
 * and UBI32 Network Processor Chip Implementation Specification.
 *
 * Computation delay (hash hazard) is not emulated.  Result is available
 * immediately after write to HASH_DATA_LAST.
 */

#define DEBUG 0

#include <stdint.h>
#include "memory.h"
#include "ubicom32_ocp.h"

#define rot_left(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define sub_qphf(A,B) (((A) ^ (B)) ^ rot_left ((A) & (B), 1))

/* Ubi32 Hash Block -- Note:  BIG endian data. */
struct ubicom32_hash_t {
    uint32_t seed;			/* HASHn_SEED        - 0x00 */
    uint32_t data_first;		/* HASHn_DATA_FIRST  - 0x04 */
    uint32_t data_middle;		/* HASHn_DATA_MIDDLE - 0x08 */
    uint32_t data_last;			/* HASHn_DATA_LAST   - 0x0c */
    uint32_t mask;			/* HASHn_MASK        - 0x10 */
    uint32_t result;			/* HASHn_RESULT      - 0x14 */
    uint32_t reserved[2];		/* HASHn_RESERVED    - 0x18 */
    unsigned char mix[16];		/* HASHn_MIX0        - 0x20 */
    unsigned char fin_inner[8];		/* HASHn_FIN_INNER0  - 0x30 */
    unsigned char fin_outer[8];		/* HASHn_FIN_OUTER0  - 0x38 */
    uint32_t unused[64 - 16];		/* UNUSED 	     - 0x40 */
};
static union {
    struct ubicom32_hash_t fld;
    unsigned char bytes[0x100];
} ubicom32_hash[2];

#define HASH_SEED		0x00
#define HASH_DATA_FIRST		0x04
#define HASH_DATA_MIDDLE	0x08
#define HASH_DATA_LAST		0x0c
#define HASH_MASK		0x10
#define HASH_RESULT		0x14
#define HASH_RESERVED		0x18
#define HASH_MIX		0x20
#define HASH_FIN_INNER		0x30
#define HASH_FIN_OUTER		0x38

/* Hash computation intermediate values. */
static struct hash_internal_t {
    uint32_t hash_data;
    uint32_t hash_data_in;
    uint32_t hash_5tuple;
    uint32_t hash_mix_cnt;
    uint32_t hash_fin;
    uint32_t idx;
} hash[2];

MemoryRegion ubicom32_ocp_hash0;
MemoryRegion ubicom32_ocp_hash1;

#if 0
static uint32_t rot_left (uint32_t in, uint32_t dist)
{
    volatile uint32_t ret = (((in) << (dist)) | ((in) >> (32 - (dist))));
    return ret;
}

static uint32_t sub_qphf (uint32_t A, uint32_t B)
{
    volatile uint32_t ret = (A ^ B) ^ rot_left (A & B, 1);
    return ret;
}
#endif

static uint32_t hash_finish (struct hash_internal_t *hi, struct ubicom32_hash_t *uh)
{
    int i;

    hi->hash_fin = hi->hash_5tuple;

    for (i = 0; i < 5; i++) {
	hi->hash_fin = sub_qphf (hi->hash_fin, rot_left (hi->hash_fin, uh->fin_inner[i]))
		^ rot_left (hi->hash_fin, uh->fin_outer[i]);
    }
    return (hi->hash_fin & uh->mask);
}

/* FIXME -- ENDIANITY */

static uint64_t ubicom32_ocp_hash_read (void *opaque, int block_no, target_phys_addr_t addr, unsigned size)
{
    unsigned char *src;
    uint64_t val = 0;

#if DEBUG
    printf ("ubicom32_ocp_hash_read (block = %d, addr = 0x%8.8x, size = %d", block_no, addr, size);
#endif

    src = &ubicom32_hash[block_no].bytes[addr];
    while (size--)
        val = (val >> 8) | (*src++ << 24);

#if DEBUG
    printf ("\t -- return 0x%8.8lx\n", val);
#endif

    return val;
}

static uint64_t ubicom32_ocp_hash0_read (void *opaque, target_phys_addr_t addr, unsigned size)
{
    return ubicom32_ocp_hash_read (opaque, 0, addr, size);
}

static uint64_t ubicom32_ocp_hash1_read (void *opaque, target_phys_addr_t addr, unsigned size)
{
    return ubicom32_ocp_hash_read (opaque, 1, addr, size);
}

void ubicom32_ocp_hash_write (void *opaque, int block_no, target_phys_addr_t addr,
			      uint64_t val, unsigned size)
{
    unsigned char *dest = &ubicom32_hash[block_no].bytes[addr];
    struct hash_internal_t *hi = &hash[block_no];
    struct ubicom32_hash_t *uh = &ubicom32_hash[block_no].fld;

#if DEBUG
    printf ("ubicom32_ocp_hash_write (block = %d, addr = 0x%8.8x, val = 0x%8.8lx, size = %d\n", block_no, addr, val, size);
#endif

    while (size--) {
        *dest++ = val & 0xff;
	val >>= 8;
    }

    if ((addr & ~0x03) == HASH_DATA_FIRST) {
	hi->hash_data = uh->seed;
	hi->hash_data_in = uh->data_first;
	hi->hash_5tuple = sub_qphf (hi->hash_data, hi->hash_data_in)
	      ^ rot_left (hi->hash_data, uh->mix[hi->hash_mix_cnt]);
	hi->hash_mix_cnt = 1;
    }
    else if ((addr & ~0x03) == HASH_DATA_MIDDLE) {
	hi->hash_data = hi->hash_5tuple;
	hi->hash_data_in = uh->data_middle;
	hi->hash_5tuple = sub_qphf (hi->hash_data, hi->hash_data_in)
	      ^ rot_left (hi->hash_data, uh->mix[hi->hash_mix_cnt]);
	hi->hash_mix_cnt += 1;
    }
    else if ((addr & ~0x03) == HASH_DATA_LAST) {
	hi->hash_data = hi->hash_5tuple;
	hi->hash_data_in = uh->data_last;
	hi->hash_5tuple = sub_qphf (hi->hash_data, hi->hash_data_in)
	      ^ rot_left (hi->hash_data, uh->mix[hi->hash_mix_cnt]);
	hi->hash_mix_cnt = 0;

	do {
	    hi->idx = hash_finish(hi, uh);
	} while (hi->idx & 0x80000000);

	uh->result = hi->idx;
    }
}

static void ubicom32_ocp_hash0_write (void *opaque, target_phys_addr_t addr, uint64_t val, unsigned size)
{
    ubicom32_ocp_hash_write (opaque, 0, addr, val, size);
}

static void ubicom32_ocp_hash1_write (void *opaque, target_phys_addr_t addr, uint64_t val, unsigned size)
{
    ubicom32_ocp_hash_write (opaque, 1, addr, val, size);
}

static const MemoryRegionOps ubicom32_ocp_hash0_ops = {
    .read = ubicom32_ocp_hash0_read,
    .write = ubicom32_ocp_hash0_write,
    .endianness = DEVICE_NATIVE_ENDIAN,
};

static const MemoryRegionOps ubicom32_ocp_hash1_ops = {
    .read = ubicom32_ocp_hash1_read,
    .write = ubicom32_ocp_hash1_write,
    .endianness = DEVICE_NATIVE_ENDIAN,
};

void ubicom32_ocp_hash_init (MemoryRegion *address_space, const struct ubicom32_board_t *def)
{
    memory_region_init_io (&ubicom32_ocp_hash0, &ubicom32_ocp_hash0_ops, &ubicom32_ocp_info, "OCP_HASH0", 0x100);
    memory_region_add_subregion(address_space, def->ocp_base + def->hash0_offset, &ubicom32_ocp_hash0);
    memory_region_init_io (&ubicom32_ocp_hash1, &ubicom32_ocp_hash1_ops, &ubicom32_ocp_info, "OCP_HASH1", 0x100);
    memory_region_add_subregion(address_space, def->ocp_base + def->hash1_offset, &ubicom32_ocp_hash1);

    assert (sizeof (ubicom32_hash) == (2 * 0x100));
    memset(ubicom32_hash, 0, sizeof (ubicom32_hash));
    memset(hash, 0, sizeof (hash));
}

