/*
 * Copyright (c) 2017, The Linux Foundation. All rights reserved.
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <stdint.h>

#include "cpu.h"
#include "archrefcompare.h"
#include "ubicom32_mmu.h"

inline uint32_t byteswap (uint32_t val)
{
  return ((val & 0x000000ff) << 24) | ((val & 0x0000ff00) << 8) | ((val & 0x00ff0000) >> 8) | ((val & 0xff000000) >> 24);
}

void add_entry_to_ring_buffer(int paddr);
int find_entry_in_ring_buffer(int paddr, int *value);
const char *print_MMU_PTEC_state(MMU_PTEC_STATE mmu_ptec_state);
void snoop_MMU_read(int address);
int get_PTEC_values(int way, int asid, int vpn, int *ptec_asid, int *ptec_vpn, int *vpn_mask, int *ptec_ppn,
				 int *ptec_read_bit, int *ptec_write_bit, int *ptec_execute_bit, int *ptec_supervisor_bit);
void Check_TLB_Value(TLB_ENTRY tlb_value);
void debug_TLB_entry(int insn_flag, int tlb_index, TLB_ENTRY tlb_value);
void TLB_write(uint32_t address, uint64_t data, int insn_flag);
#if 0
int jupiterMMU_protection_check(TLB_ENTRY *tlb, int index, int read_bit, int write_bit, int execute_bit);
void jupiterMMU_debug_TLB_entry(int insn_flag, int tlb_index, TLB_ENTRY tlb_value);
uint32_t archrefcompare_tlb_check(uint32_t asid, uint32_t vaddr, uint32_t *return_ptec_entry, uint32_t is_read, uint32_t is_ifetch);
#endif

/*************************************
* Start archrefcompare data structures
*************************************/
#if 0
/* Current privilege level. (0 = supervisor mode, 1 = user mode - yes, this is intentional) */
static int privilege_level;
#endif

uint32_t ocp_memory[4096];
void archrefcompare_abort(void);

int check_ptec_flag = 1;
TLB_ENTRY insn_tlb[TLB_ENTRIES_NUM];
TLB_ENTRY data_tlb[TLB_ENTRIES_NUM];

/*************************************
* End archrefcompare data structures
*************************************/

/*************************************
* Start MMU read buffering code
*************************************/

/* When the CPU starts large number of threads before the DDR controller has initialized, the CPU
   will generate a large number of consecutive MMU reads (empiricaly observed over 90).
   The maximum theoretical number of consecutive MMU reads is 32 * 2 * 3 = 192, and the next
   larger power of two is 256. */

#define MMU_READ_BUFFER_ENTRIES 256

typedef struct {

	int paddr, value;

} MMU_READ_BUFFER_ENTRY;

MMU_READ_BUFFER_ENTRY MMU_read_buffer[MMU_READ_BUFFER_ENTRIES];
int MMU_read_buffer_index;

/*
** These routines buffer the data when the "MMU read" occurs. This is required because the jupiterMMU code checks the TLB value
** on a TLB update, and the PTEC value could have been modified between the MMU Read and the TLB Update lines.
*/

void add_entry_to_ring_buffer(int paddr)
{
	uint32_t data;
//	bus::status retval;

//	retval = downstream_bus->read(paddr, data);

//	if (retval != bus::ok) {
//		printf("Error: couldn't read paddr 0x%08x in jupiterMMU::add_entry_to_ring_buffer()\n");
//		archrefcompare_abort();
//	}

	cpu_physical_memory_read(paddr, (uint8_t *)&data, 4);

	data = byteswap(data);

	MMU_read_buffer[MMU_read_buffer_index].paddr = paddr;
	MMU_read_buffer[MMU_read_buffer_index].value = (int)data;

	if (archrefcompare_debug)
		printf("    MMU read (paddr: 0x%08x, value: 0x%08x) stored at index %d in ring buffer\n", paddr, (int)data, MMU_read_buffer_index);

	MMU_read_buffer_index = (MMU_read_buffer_index + 1) & (MMU_READ_BUFFER_ENTRIES - 1);
}

/*
** Given a paddr, this routine searches through the ring buffer of previously processed "MMU Read" lines, and returns the value which
** was previously read by the MMU from this paddr.
*/

int find_entry_in_ring_buffer(int paddr, int *value)
{
	int i, temp_index;
//	bus::status retval;
	uint32_t data;

	temp_index = (MMU_read_buffer_index - 1) & (MMU_READ_BUFFER_ENTRIES - 1);

	for (i=0; i<MMU_READ_BUFFER_ENTRIES; i++) {

		if (MMU_read_buffer[temp_index].paddr == paddr) {

			*value = MMU_read_buffer[temp_index].value;

			cpu_physical_memory_read(paddr, (uint8_t *)&data, 4);

			data = byteswap(data);

			if (*value != data) {
				printf("    Note: PTEC data (atag or entry) was modified between \"MMU Read\" and \"TLB Update\" lines\n");
				printf("          paddr: 0x%08x: value at MMU read: 0x%08x, value at TLB Update: 0x%08x\n", paddr, *value, (int)data);
			}

			if (archrefcompare_debug)
				printf("        Previous MMU Read (0x%x = 0x%x) found in ring buffer at index %d\n", paddr, *value, temp_index);

			return 1;
		}

		temp_index = (temp_index - 1) & (MMU_READ_BUFFER_ENTRIES - 1);
	}

	if (archrefcompare_debug)
		printf("        Note: PTEC address (0x%08x) was never read by hardware MMU (does not match previous %d MMU Reads in trace file)\n",
			paddr, MMU_READ_BUFFER_ENTRIES);

	return 0;
}

/*************************************
* End MMU read buffering code
*************************************/

/*************************************
* Start check PTEC check code
*************************************/

/*
** The PTEC checking code herein performs two primary functions:
**
** o Performs a sanity check on the order of MMU read accesses.
**   It ensures the MMU reads the atag, way0, and way1 arrays in the correct order.
**
** o It keeps track of the current PTEC index accesse by the MMU for later use by other routines.
**/

/* This is the equivalent of "ENTRY_BITS" in the manual, but renamed to be less confusing */

/* The current state of the PTEC-tracking state machine */
MMU_PTEC_STATE mmu_ptec_state;

/* The last MMU PTEC index accessed (deduced from MMU Read lines in mp.trace) */
int last_ptec_index;

/*
** Print the current state of the MMU state machine.
*/

const char *print_MMU_PTEC_state(MMU_PTEC_STATE mmu_ptec_state)
{
	switch (mmu_ptec_state) {

		case EXPECTING_PTEC_ATAG_READ:

			return "PTEC atag read";
			break;

		case EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ:

			return "PTEC atag or entry way0 or entry way 1 read";
			break;

		case EXPECTING_PTEC_WAY1_READ:

			return "PTEC way 1 read";
			break;

		case EXPECTING_PTEC_WAY1_OR_ATAG_READ:

			return "PTEC way 1 or atag read";
			break;
	}

	return "UNKNOWN state";
}

/*
** When an "MMU Read" line is processed in archrefcompare, this function is called. It decodes the access
** (determines whether it's an atag, way 0, or way 1 access) and advances the state machine which tracks the MMU state.
**/

void snoop_MMU_read(int address)
{
	int ptec_index, ptec_size;

	add_entry_to_ring_buffer(address);

	ptec_size = 1 << (PTEC_ENTRIES_LOG2 + 2);

	/* Check if the MMU read is an atag read */

	if ((address >= ATAG_BASE) && (address < (ATAG_BASE + ptec_size))) {

		ptec_index  = (address - ENTRY_BASE) >> 2;
		ptec_index &= PTEC_ENTRIES_MASK;
		last_ptec_index = ptec_index;

		if (archrefcompare_debug)
			printf("    Note: MMU read is PTEC atag at index 0x%x\n", ptec_index);

		if ((mmu_ptec_state != EXPECTING_PTEC_ATAG_READ) && (mmu_ptec_state != EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ) &&
		    (mmu_ptec_state != EXPECTING_PTEC_WAY1_OR_ATAG_READ)) {
			printf("jupiterMMU: Unexpected PTEC atag read; was expecting a %s\n", print_MMU_PTEC_state(mmu_ptec_state));
			printf("Possible bug in either archrefcompare or trace file, or test may require PTEC checking disabled (-p option)\n");
			archrefcompare_abort();
		}

		mmu_ptec_state = EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ;
	}

	/* Check if the MMU read is an entry way 0 read */

	if ((address >= ENTRY_BASE) && (address < (ENTRY_BASE + ptec_size))) {
		ptec_index  = (address - ENTRY_BASE) >> 2;
		ptec_index &= PTEC_ENTRIES_MASK;

		if (archrefcompare_debug)
			printf("    Note: MMU read is PTEC entry way 0 at index: 0x%x\n", ptec_index);

		if (mmu_ptec_state != EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ) {
			printf("jupiterMMU: Unexpected PTEC way 0 read; was expecting a %s\n", print_MMU_PTEC_state(mmu_ptec_state));
			printf("Possible bug in either archrefcompare or trace file, or test may require PTEC checking disabled (-p option)\n");
			archrefcompare_abort();
		}

		if (ptec_index != last_ptec_index) {
			printf("jupiterMMU: PTEC way 0 read index (0x%x) does not match previous PTEC atag read index (0x%x)\n", ptec_index, last_ptec_index);
			archrefcompare_abort();
		}

		mmu_ptec_state = EXPECTING_PTEC_WAY1_OR_ATAG_READ;
	}

	/* Check if the MMU read is an entry way 1 read */

	if ((address >= (ENTRY_BASE + ptec_size)) && (address < (ENTRY_BASE + (ptec_size * 2)))) {
		ptec_index  = (address - ENTRY_BASE) >> 2;
		ptec_index &= PTEC_ENTRIES_MASK;

		if (archrefcompare_debug)
			printf("    Note: MMU read is PTEC entry way 1 at index: 0x%x\n", ptec_index);

		if ((mmu_ptec_state != EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ) && (mmu_ptec_state != EXPECTING_PTEC_WAY1_OR_ATAG_READ)) {
			printf("jupiterMMU: Unexpected PTEC way 1 read; was expecting a %s\n", print_MMU_PTEC_state(mmu_ptec_state));
			printf("Possible bug in either archrefcompare or trace file, or test may require PTEC checking disabled (-p option)\n");
			archrefcompare_abort();
		}

		if (ptec_index != last_ptec_index) {
			printf("jupiterMMU: PTEC way 1 read index (0x%x) does not match previous PTEC atag read index (0x%x)\n", ptec_index, last_ptec_index);
			archrefcompare_abort();
		}

		mmu_ptec_state = EXPECTING_PTEC_ATAG_READ;
	}
}

/*
** Given a way, ASID, and VPN, this routine reads the PTEC and returns the attributes of the PTEC entry.
*/

int get_PTEC_values(int way, int asid, int vpn, int *ptec_asid, int *ptec_vpn, int *vpn_mask, int *ptec_ppn,
				 int *ptec_read_bit, int *ptec_write_bit, int *ptec_execute_bit, int *ptec_supervisor_bit)

{
	int asid_shifts, page_shift, ptec_index, atag_paddr, entry_paddr, ptec_atag, ptec_entry;
	int vpn_atag_bits, vpn_entry_bits, vpn_index_bits, extra_page_shifts;

	if ((way < 0) || (way > 2)) {
		printf("internal error: get_PTEC_entry passed illegal way %d\n", way);
		abort();
	}

	if (archrefcompare_debug)
		printf("Checking way %d...\n", way);

	/*
	** This section of code calculates the PTEC index from the ASID and VPN and checks it against the previous MMU accesses.
	** Sometimes this check fails because the TLB Update occurs late, and the MMU Read for the next TLB Update has already occured.
	** Therfore, we only print a note when this check fails instead of aborting.
	*/

	/* For 16k page mode, the VPN needs to be shifted right one because the LSB is always zero. */

	asid_shifts = (PTEC_ENTRIES_LOG2 > 10) ? (PTEC_ENTRIES_LOG2 - 10) : 0;
	page_shift = (PAGE_MASK == 3);

	ptec_index = ((asid << asid_shifts) ^ (vpn >> page_shift)) & PTEC_ENTRIES_MASK;

	if (archrefcompare_debug)
		printf("    ptec_index:0x%x = ((asid:0x%x << asid_shifts:%d) ^ (vpn:0x%x >> page_shift:%d)) & ((1 << PTEC_ENTRIES_LOG2:%d) - 1)\n",
			ptec_index, asid, asid_shifts, vpn, page_shift, PTEC_ENTRIES_LOG2);

	if (ptec_index == last_ptec_index) {
		if (archrefcompare_debug)
			printf("    Calculated PTEC index (0x%x) matches last empirically observed PTEC index (0x%x)\n", ptec_index, last_ptec_index);
	} else {
		printf("    Note: Calculated PTEC index (0x%x) does not match last empirically observed PTEC index (0x%x)\n", ptec_index, last_ptec_index);
		printf("          This may be caused by a delayed TLB Update and is probably harmless\n");
	}

	/*
	** This section of code reads the PTEC atag and entry bits for the specified way.
	*/

	atag_paddr = ATAG_BASE + (ptec_index << 2);

	if (archrefcompare_debug)
		printf("    Reading PTEC ATAG from paddr 0x%08x (ATAG_BASE:0x%x, ptec_index:0x%x)\n", atag_paddr, ATAG_BASE, ptec_index);

	if (!find_entry_in_ring_buffer(atag_paddr, &ptec_atag))
		return 0;

	entry_paddr = ENTRY_BASE + (ptec_index << 2);

	if (way) {
		ptec_atag = EXTRACT_BITS_FROM_INT32(ptec_atag, 0, 16);
		entry_paddr += 1 << (PTEC_ENTRIES_LOG2 + 2);
	} else
		ptec_atag = EXTRACT_BITS_FROM_INT32(ptec_atag, 16, 16);

	if (archrefcompare_debug)
		printf("    Reading PTEC way %d from paddr %08x (ENTRY_BASE:0x%x, ptec_index:0x%x)\n", way, entry_paddr, ENTRY_BASE, ptec_index);

	if (!find_entry_in_ring_buffer(entry_paddr, &ptec_entry))
		return 0;

	/*
	** This section of code actually extracts all the attributes from the previously-read PTEC values.
	*/

	*ptec_asid = EXTRACT_BITS_FROM_INT32(ptec_atag, 0, 10);

	/* Not all the VPN bits are compared due to the RTAG_MASK, so build a compare mask for convenience.
	   Compare all the index and tag bits, but only compare the rtag bits using the RTAG_MASK. */

	*vpn_mask = (RTAG_MASK << (PTEC_ENTRIES_LOG2 + 6)) | ((1 << (PTEC_ENTRIES_LOG2 + 6)) - 1);

	/* VPN from the PTEC: | RTAG_MASK bits from rtag | 6 bits from the ptec atag | PTEC_ENTRIES_LOG2 bits | */

	/* In 16k page mode, the VPN is shifted right one bit before building the tag and rtag (because the LSB is always zero).
	   Therefore, when we rebuild the VPN from the tag and rtag in 16k page mode, the VPN needs to be shifted left one bit. */

	extra_page_shifts = (PAGE_MASK == 3);

#ifdef USE_NONCACHEABLE_BIT
	vpn_entry_bits = ((ptec_entry >> 6) & RTAG_MASK) << (PTEC_ENTRIES_LOG2 + 6 + extra_page_shifts);        /* high bits from the ptec_entry */
#else
	vpn_entry_bits = ((ptec_entry >> 5) & RTAG_MASK) << (PTEC_ENTRIES_LOG2 + 6 + extra_page_shifts);        /* high bits from the ptec_entry */
#endif
	vpn_atag_bits  = ((ptec_atag >> 10) & ((1 << 6) - 1)) << (PTEC_ENTRIES_LOG2 + extra_page_shifts);	/* low bits from the ptec_atag */
	vpn_index_bits = ((ptec_index ^ (*ptec_asid << asid_shifts)) & PTEC_ENTRIES_MASK) << page_shift;

	/* Build the final VPN from the partial bits from the entry, atag, and PTEC index bits */

	*ptec_vpn = vpn_entry_bits | vpn_atag_bits | vpn_index_bits;

	if (archrefcompare_debug) {

		printf("    vpn_mask:0x%x = (RTAG_MASK:0x%x << (PTEC_ENTRIES_LOG2:%d + 6)) | ((1 << (PTEC_ENTRIES_LOG2:%d + 6)) - 1)\n",
			*vpn_mask, RTAG_MASK, PTEC_ENTRIES_LOG2, PTEC_ENTRIES_LOG2);

		printf("    ptec_vpn:0x%x = vpn_entry_bits:0x%x | vpn_atag_bits:0x%x | vpn_index_bits:0x%x, calculated as:\n",
			*ptec_vpn, vpn_entry_bits, vpn_atag_bits, vpn_index_bits);

		printf("        extra_page_shifts:%d = (PAGE_MASK:%d == 3)\n", extra_page_shifts, PAGE_MASK);
#ifdef USE_NONCACHEABLE_BIT
		printf("        vpn_entry_bits:0x%x = ((ptec_entry:0x%x >> 6) & RTAG_MASK:0x%x) << (PTEC_ENTRIES_LOG2:%d + 6 + extra_page_shifts:%d)\n",
			vpn_entry_bits, ptec_entry, RTAG_MASK, PTEC_ENTRIES_LOG2, extra_page_shifts);
#else
		printf("        vpn_entry_bits:0x%x = ((ptec_entry:0x%x >> 5) & RTAG_MASK:0x%x) << (PTEC_ENTRIES_LOG2:%d + 6 + extra_page_shifts:%d)\n",
			vpn_entry_bits, ptec_entry, RTAG_MASK, PTEC_ENTRIES_LOG2, extra_page_shifts);
#endif
		printf("        vpn_atag_bits:0x%x = ((ptec_atag:0x%x >> 10) & ((1 << 6) - 1)) << (PTEC_ENTRIES_LOG2:0x%x + extra_page_shifts:%d)\n",
			vpn_atag_bits, ptec_atag, PTEC_ENTRIES_LOG2, extra_page_shifts);

		printf("        vpn_index_bits:0x%x = ((ptec_index:0x%x ^ (ptec_asid:0x%x << asid_shifts:%d)) & PTEC_ENTRIES_MASK:0x%x) << page_shift:%d\n",
			vpn_index_bits, ptec_index, *ptec_asid, asid_shifts, PTEC_ENTRIES_MASK, page_shift);
	}

	/* Extract all the other attributes from the PTEC. */

	*ptec_ppn = EXTRACT_BITS_FROM_INT32(ptec_entry, 12, 20) >> page_shift;

	*ptec_read_bit       = EXTRACT_BITS_FROM_INT32(ptec_entry, 4, 1);
	*ptec_write_bit      = EXTRACT_BITS_FROM_INT32(ptec_entry, 3, 1);
	*ptec_execute_bit    = EXTRACT_BITS_FROM_INT32(ptec_entry, 2, 1);
	*ptec_supervisor_bit = EXTRACT_BITS_FROM_INT32(ptec_entry, 1, 1);

	return 1;
}

/*
** When a value is loaded into a TLB entry, this routine is called to check the value against the PTEC.
*/

void Check_TLB_Value(TLB_ENTRY tlb_value)
{
	int tlb_asid, tlb_vpn, tlb_ppn, tlb_read_bit, tlb_write_bit, tlb_execute_bit, tlb_supervisor_bit;
	int ptec_asid, ptec_vpn, vpn_mask, ptec_ppn, ptec_read_bit, ptec_write_bit, ptec_execute_bit, ptec_supervisor_bit;
	int match_way0, match_way1, read_flag;

	tlb_asid           = TLB_ENTRY_ASID(tlb_value);
	tlb_vpn            = TLB_ENTRY_VPN(tlb_value);
	tlb_ppn            = TLB_ENTRY_PPN(tlb_value);
	tlb_read_bit       = TLB_ENTRY_READ_BIT(tlb_value);
	tlb_write_bit      = TLB_ENTRY_WRITE_BIT(tlb_value);
	tlb_execute_bit    = TLB_ENTRY_EXECUTE_BIT(tlb_value);
	tlb_supervisor_bit = TLB_ENTRY_SUPERVISOR_BIT(tlb_value);

	match_way0 = match_way1 = 1;

	read_flag = get_PTEC_values(0, tlb_asid, tlb_vpn, &ptec_asid, &ptec_vpn, &vpn_mask, &ptec_ppn, &ptec_read_bit, &ptec_write_bit,
				    &ptec_execute_bit, &ptec_supervisor_bit);

	if (read_flag) {

		if ((ptec_asid != tlb_asid) || ((ptec_vpn & vpn_mask) != (tlb_vpn & vpn_mask)) || (ptec_ppn != tlb_ppn)) {

			match_way0 = 0;

			if (archrefcompare_debug)
				printf("    TLB does not match PTEC way 0 translation: RTAG_MASK: 0x%x, ASID/VPN/PPN: TLB: 0x%x/0x%x/0x%x, way 0: 0x%x/0x%x/0x%x\n",
					RTAG_MASK, tlb_asid, tlb_vpn, tlb_ppn, ptec_asid, ptec_vpn, ptec_ppn);
		}

		if ((ptec_read_bit != tlb_read_bit) || (ptec_write_bit != tlb_write_bit) || (ptec_execute_bit != tlb_execute_bit) ||
		    (ptec_supervisor_bit != tlb_supervisor_bit)) {

			match_way0 = 0;

			if (archrefcompare_debug)
				printf("    TLB does not match PTEC way 0 permissions: TLB: %d%d%d%d, PTEC way 0: %d%d%d%d\n",
					tlb_read_bit, tlb_write_bit, tlb_execute_bit, tlb_supervisor_bit,
					ptec_read_bit, ptec_write_bit, ptec_execute_bit, ptec_supervisor_bit);
		}

	} else {
		match_way0 = 0;

		if (archrefcompare_debug)
			printf("    Way 0 check aborted; hardware MMU never read PTEC way 0\n");
	}

	if (archrefcompare_debug && match_way0)
		printf("    TLB load matched PTEC way 0\n");

	read_flag = get_PTEC_values(1, tlb_asid, tlb_vpn, &ptec_asid, &ptec_vpn, &vpn_mask, &ptec_ppn, &ptec_read_bit, &ptec_write_bit,
				    &ptec_execute_bit, &ptec_supervisor_bit);

	if (read_flag) {

		if ((ptec_asid != tlb_asid) || ((ptec_vpn & vpn_mask) != (tlb_vpn & vpn_mask)) || (ptec_ppn != tlb_ppn)) {

			match_way1 = 0;

			if (archrefcompare_debug)
				printf("    TLB does not match PTEC way 1 translation: RTAG_MASK: 0x%x, ASID/VPN/PPN: TLB: 0x%x/0x%x/0x%x, way 1: 0x%x/0x%x/0x%x\n",
					RTAG_MASK, tlb_asid, tlb_vpn, tlb_ppn, ptec_asid, ptec_vpn, ptec_ppn);
		}

		if ((ptec_read_bit != tlb_read_bit) || (ptec_write_bit != tlb_write_bit) || (ptec_execute_bit != tlb_execute_bit) ||
		    (ptec_supervisor_bit != tlb_supervisor_bit)) {

			match_way1 = 0;

			if (archrefcompare_debug)
				printf("    TLB does not match PTEC way 1 permissions: TLB: %d%d%d%d, PTEC way 0: %d%d%d%d\n",
					tlb_read_bit, tlb_write_bit, tlb_execute_bit, tlb_supervisor_bit,
					ptec_read_bit, ptec_write_bit, ptec_execute_bit, ptec_supervisor_bit);
		}

	} else {
		match_way1 = 0;

		if (archrefcompare_debug)
			printf("    Aborted way 1 check; hardware MMU never read PTEC way 1\n");
	}


	if (match_way0 && match_way1) {

		printf("TLB load matched both way 0 and way 1\n");
		printf("Possible bug in either test code, archrefcompare, trace file, or test may require TLB value checking disabled (-t option)\n");
		archrefcompare_abort();

	} else if (!match_way0 && !match_way1) {

		printf("TLB load did not match either PTEC way 0 or way 1\n");
		printf("Possible bug in either archrefcompare or trace file, or test may require TLB value checking disabled (-t option)\n");
		archrefcompare_abort();

	} else if (archrefcompare_debug)

		printf("    TLB load matched only PTEC way %d\n", match_way1);
}

/*************************************
* End check PTEC check code
*************************************/
/*************************************
* Start archrefcompare MMU code
*************************************/

void debug_TLB_entry(int insn_flag, int tlb_index, TLB_ENTRY tlb_value)
{
	int page_shifts, vaddr, paddr;

	page_shifts = (PAGE_MASK == 3) ? 14 : 13;

	vaddr = TLB_ENTRY_VPN(tlb_value) << page_shifts;
	paddr = TLB_ENTRY_PPN(tlb_value) << page_shifts;

	printf(insn_flag ? "insn" : "data");

	printf(" TLB entry: %d: ASID: 0x%03x, VPN: 0x%05x (vaddr: 0x%08x), PPN: 0x%05x (paddr: 0x%08x), R: %d, W: %d, X: %d, S: %d, V: %d\n",
		tlb_index, TLB_ENTRY_ASID(tlb_value), TLB_ENTRY_VPN(tlb_value), vaddr, TLB_ENTRY_PPN(tlb_value), paddr,
		TLB_ENTRY_READ_BIT(tlb_value), TLB_ENTRY_WRITE_BIT(tlb_value), TLB_ENTRY_EXECUTE_BIT(tlb_value),
		TLB_ENTRY_SUPERVISOR_BIT(tlb_value), TLB_ENTRY_VALID_BIT(tlb_value));
}

void TLB_write(uint32_t address, uint64_t data, int insn_flag)
{
	TLB_ENTRY *tlb;

	if (address >= TLB_ENTRIES_NUM) {
		printf(insn_flag ? "Tried to write to invalid insn TLB entry %d" : "Tried to write to invalid data TLB entry %d", address);
		archrefcompare_abort();
	}

	/* If the page size is 16k, then we clear the LSB of the VPN (bit 34).
	   The hardware implementation does this for speed to avoid an extra gate when comparing VPNs. */

#ifdef USE_NONCACHEABLE_BIT
	if (PAGE_MASK == 3)
		data = data & ~(1LL << 35);             // Stupid host_int_64 does not support &=
#else
	if (PAGE_MASK == 3)
		data = data & ~(1LL << 34);             // Stupid host_int_64 does not support &=
#endif
	tlb = insn_flag ? insn_tlb : data_tlb;

	if (archrefcompare_debug) {
		printf("        old ");
		debug_TLB_entry(insn_flag, address, tlb[address]);
	}

	tlb[address] = data;

	if (archrefcompare_debug) {
		printf("        new ");
		debug_TLB_entry(insn_flag, address, tlb[address]);
	}

	/* If the value is zero, then it's a TLB invalidate, so don't check it. */

	if (PTEC_ENABLED && data)
		Check_TLB_Value(data);
}

#if 0
int jupiterMMU_protection_check(TLB_ENTRY *tlb, int index, int read_bit, int write_bit, int execute_bit)
{
	TLB_ENTRY tlb_value;

	tlb_value = tlb[index];

	if (read_bit && !TLB_ENTRY_READ_BIT(tlb_value)) {
		printf("jupiterMMU: read protection violation\n");
		return 0;
	}

	if (write_bit && !TLB_ENTRY_WRITE_BIT(tlb_value)) {
		printf("jupiterMMU: write protection violation\n");
		return 0;
	}

	if (execute_bit && !TLB_ENTRY_EXECUTE_BIT(tlb_value)) {
		printf("jupiterMMU: execute protection violation\n");
		return 0;
	}

	if (privilege_level && !TLB_ENTRY_SUPERVISOR_BIT(tlb_value)) {
		printf("jupiterMMU: supervisor protection violation: CPU in user mode accessed TLB requiring supervisor mode\n");
		return 0;
	}

	return 1;
}

void jupiterMMU_debug_TLB_entry(int insn_flag, int tlb_index, TLB_ENTRY tlb_value)
{
	int page_shifts, vaddr, paddr;

	if (!archrefcompare_debug)
		return;

	page_shifts = (PAGE_MASK == 3) ? 14 : 13;

	vaddr = TLB_ENTRY_VPN(tlb_value) << page_shifts;
	paddr = TLB_ENTRY_PPN(tlb_value) << page_shifts;

	printf(insn_flag ? "insn" : "data");

	printf(" TLB entry: %d: ASID: 0x%03x, VPN: 0x%05x (vaddr: 0x%08x), PPN: 0x%05x (paddr: 0x%08x), R: %d, W: %d, X: %d, S: %d, V: %d\n",
		tlb_index, TLB_ENTRY_ASID(tlb_value), TLB_ENTRY_VPN(tlb_value), vaddr, TLB_ENTRY_PPN(tlb_value), paddr,
		TLB_ENTRY_READ_BIT(tlb_value), TLB_ENTRY_WRITE_BIT(tlb_value), TLB_ENTRY_EXECUTE_BIT(tlb_value),
		TLB_ENTRY_SUPERVISOR_BIT(tlb_value), TLB_ENTRY_VALID_BIT(tlb_value));
}

uint32_t archrefcompare_tlb_check(uint32_t asid, uint32_t vaddr, uint32_t *return_ptec_entry, uint32_t is_read, uint32_t is_ifetch)
{
	int i, matches, upper_vaddr_bits;
	int read_bit, write_bit, execute_bit;
	uint32_t paddr, ptec_entry;
	TLB_ENTRY *tlb, tlb_value, matching_tlb_value;

	if (archrefcompare_debug)
		printf("archrefcompare_tlb_check(): asid: %x, vaddr: %08x, is_read: %d, is_ifetch: %d\n", asid, vaddr, is_read, is_ifetch);

	tlb = is_ifetch ? insn_tlb : data_tlb;

	read_bit    = is_read;
	write_bit   = !is_read;
	execute_bit = is_ifetch;

	/* Calculate the upper vaddr bits. */

	upper_vaddr_bits = vaddr >> 13;

	/* The upper_vaddr_bits is always the highest 13 bits, so the LSB must be cleared in 16k page mode. */

	if (PAGE_MASK == 3)
		upper_vaddr_bits &= ~1;

	for (matches=i=0; i<TLB_ENTRIES_NUM; i++) {

		tlb_value = tlb[i];

		if (!TLB_ENTRY_VALID_BIT(tlb_value))
			continue;

		if (archrefcompare_debug)
			printf("checking ");

		jupiterMMU_debug_TLB_entry(execute_bit, i, tlb_value);

		if (TLB_ENTRY_ASID(tlb_value) != asid) {

			if (archrefcompare_debug)
				printf("...this TLB entry does not match (reason: TLB ASID: 0x%x != ASID: 0x%x)\n", TLB_ENTRY_ASID(tlb_value), asid);

			continue;

		} else if (TLB_ENTRY_VPN(tlb_value) != upper_vaddr_bits) {

			if (archrefcompare_debug)
				printf("...this TLB entry does not match (reason: TLB VPN: 0x%x != VPN: 0x%x)\n", TLB_ENTRY_VPN(tlb_value), upper_vaddr_bits);

			continue;

		} else {

			matching_tlb_value = tlb_value;

			if (archrefcompare_debug)
				printf("...this TLB entry matches ASID & VPN\n");
                }

		if (!jupiterMMU_protection_check(tlb, i, read_bit, write_bit, execute_bit)) {
			printf("MMU protection violation\n");
			printf("Should never happen; probably bug in trace file or archrefcompare\n");
			archrefcompare_abort();
		}

		switch (PAGE_MASK) {

			case 1:

				/* The TLB_ENTRY_PPN is always 19 bits regardless of the page size.
				   For 8k mode, we need to OR in the lower 13 bits of the virtual address. */

				paddr = (TLB_ENTRY_PPN(tlb_value) << 13) | (vaddr & ((1 << 13) - 1));
				matches++;
				break;

			case 3:

				/* The TLB_ENTRY_PPN is always 19 bits regardless of the page size.
				   For 16k mode, we need to OR in the lower 14 bits of the virtual address. */

				paddr = (TLB_ENTRY_PPN(tlb_value) << 13) | (vaddr & ((1 << 14) - 1));
				matches++;
				break;

			default:

				/* Page size is reserved (Jupiter manual section 9.1.16) */
				assert(0);
		}
	}

	if (matches != 1) {
		printf("%d TLB matches; should be one match\n", matches);
		abort();
	}

	/* Fake a PTEC entry to be compatible with the rest of QEMU. */
	/* PTEC format (big-endian): | 20 bits PFN | 7 bits rtag | 1 bit read | 1 bit write | 1 bit execute | 1 bit supervisor | 1 bit pad | */

	if (return_ptec_entry) {

		/* The caller only uses the physical page number part of the PTEC entry. */

		if (PAGE_MASK == 3)
			ptec_entry = TLB_ENTRY_PPN(matching_tlb_value) << 13;
		 else
			ptec_entry = TLB_ENTRY_PPN(matching_tlb_value) << 12;

		ptec_entry |=   (TLB_ENTRY_WRITE_BIT(matching_tlb_value) << 4) | (TLB_ENTRY_WRITE_BIT(matching_tlb_value) << 3) |
		        (TLB_ENTRY_EXECUTE_BIT(matching_tlb_value) << 2) | (TLB_ENTRY_SUPERVISOR_BIT(matching_tlb_value << 1));

		*return_ptec_entry = ptec_entry;

		if (archrefcompare_debug)
			printf("...returning paddr: %08x ptec: %08x\n", paddr, *return_ptec_entry);
	}

	return MMU_MISSQW0_TYPE_SERVICED;
}
#endif

/*************************************
* End archrefcompare MMU code
*************************************/
