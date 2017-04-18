
/*************************************
* Start ASID access macros
*************************************/

#define PGD(thread_num) 	(ocp_mmu[(0x100 + (thread_num << 4)) >> 2] >>  0)
#define PGD_INDEX(thread_num) 	((0x100 + (thread_num << 4)) >> 2)

#define ASID0(thread_num) 	((ocp_mmu[(0x104 + (thread_num << 4)) >> 2] >>  0) & 0x3ff)
#define ASID1(thread_num) 	((ocp_mmu[(0x104 + (thread_num << 4)) >> 2] >> 10) & 0x3ff)
#define ASID2(thread_num) 	((ocp_mmu[(0x104 + (thread_num << 4)) >> 2] >> 20) & 0x3ff)

#define CMP_0_EN(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >> 24) & 1)
#define CMP_1_EN(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >> 25) & 1)
#define CMP_2_EN(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >> 26) & 1)

#define ASID_CMP0(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >>  0) & 0xf)
#define ASID_CMP1(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >>  8) & 0xf)
#define ASID_CMP2(thread_num)	((ocp_mmu[(0x108 + (thread_num << 4)) >> 2] >> 16) & 0xf)

#define ASID_MASK0(thread_num)	((ocp_mmu[(0x10c + (thread_num << 4)) >> 2] >>   0) & 0xf)
#define ASID_MASK1(thread_num)	((ocp_mmu[(0x10c + (thread_num << 4)) >> 2] >>   8) & 0xf)
#define ASID_MASK2(thread_num)	((ocp_mmu[(0x10c + (thread_num << 4)) >> 2] >>  16) & 0xf)

/*************************************
* End ASID access macros
*************************************/

/*************************************
* Start PTEC access macros
*************************************/

#define PTEC_ENABLED		(ocp_mmu[0] & (1 << 4))

#define ATAG_BASE		(ocp_mmu[0x8 >> 2] & (((1 << 25) - 1) << 7))
#define ENTRY_BASE		(ocp_mmu[0xc >> 2] & (((1 << 25) - 1) << 7))

/* This is the equivalent of "ENTRYO_BITS" in the manual, but renamed to be less confusing */

#define PTEC_ENTRIES_LOG2	((ocp_mmu[0x4 >> 2] >> 16) & ((1 << 5) - 1))

#define PTEC_ENTRIES_NUM 	(1 << PTEC_ENTRIES_LOG2)

#define EXTRACT_BITS_FROM_INT32(value, right_shift, bits_num)		(((unsigned int)value >> right_shift) & ((1 << bits_num) - 1))

#define PTEC_TAG0(atag_value)	EXTRACT_BITS_FROM_INT32(atag_value, 26,  6)
#define PTEC_TAG1(atag_value)	EXTRACT_BITS_FROM_INT32(atag_value, 10,  6)
#define PTEC_ASID0(atag_value)	EXTRACT_BITS_FROM_INT32(atag_value, 16, 10)
#define PTEC_ASID1(atag_value)	EXTRACT_BITS_FROM_INT32(atag_value,  0, 10)

#define PTEC_ENTRIES_MASK       ((1 << PTEC_ENTRIES_LOG2) - 1)

typedef enum {

	EXPECTING_PTEC_ATAG_READ,
	EXPECTING_PTEC_ATAG_OR_WAY0_OR_WAY1_READ,
	EXPECTING_PTEC_WAY1_READ,
	EXPECTING_PTEC_WAY1_OR_ATAG_READ

} MMU_PTEC_STATE;


/*************************************
* End PTEC access macros
*************************************/
/*************************************
* Start TLB access macros
*************************************/
typedef uint64_t TLB_ENTRY;

#ifdef USE_NONCACHEABLE_BIT

/*
** The Jupiter hardware (and software) TLB value is in this format:
**
** |vpn|asid|ppn|r|w|x|s|v|
**
** where:
**
** field    description          # of  bits   bit positions
** --------------------------------------------------------
** vpn     virtual page number    19 bits       bits 53:35
** asid    address space ID       10 bits       bits 34:25
** ppn     physical page number   19 bits       bits 24:6
** nocache noncacheable bit        1 bit        bit  5  (unused by sidrefcompare)
** r       read permission         1 bit        bit  4
** w       write permission        1 bit        bit  3
** x       execute permission      1 bit        bit  2
** s       supervisor permission   1 bit        bit  1
** v       valid qualifier         1 bit        bit  0
**
** IMPORTANT NOTE IMPORTANT NOTE IMPORTANT NOTE IMPORTANT NOTE
**
** The "supervisor permission" bit is inverted!
**
** 0 = supervisor mode
** 1 = user mode
**
** IMPORTANT NOTE IMPORTANT NOTE IMPORTANT NOTE IMPORTANT NOTE
*/

/*
** Note: "tlb" is a long long * (pointer to a 64-bit value) macros should return int
** in case the code prints the value with %d or %x.
*/

/* The upper 19 bits of the virtual page of the TLB entry (19 bits) */
#define TLB_ENTRY_VPN(tlb_value)                ((int)(tlb_value >> 35) & 0x7ffff)

/* The ASID of the TLB entry (10 bits) */
#define TLB_ENTRY_ASID(tlb_value)               ((int)(tlb_value >> 25) & 0x3ff)

/* The physical page page number of the TLB entry (19 bits) */
#define TLB_ENTRY_PPN(tlb_value)                ((int)(tlb_value >> 6) & 0x7ffff)

/* The read permission bit for the TLB entry (1 bit) */
#define TLB_ENTRY_READ_BIT(tlb_value)           ((int)(tlb_value >> 4) & 1)

/* The write permission bit for the TLB entry (1 bit) */
#define TLB_ENTRY_WRITE_BIT(tlb_value)          ((int)(tlb_value >> 3) & 1)

/* The execute permission bit for the TLB entry (1 bit) */
#define TLB_ENTRY_EXECUTE_BIT(tlb_value)        ((int)(tlb_value >> 2) & 1)

/* The supervisor permission bit for the TLB entry (1 bit) */
/* 0 = supervisor mode, 1 = user mode - this is the way the hardware works! */
#define TLB_ENTRY_SUPERVISOR_BIT(tlb_value)     ((int)(tlb_value >> 1) & 1)

/* The valid bit for the TLB entry (1 bit) */
#define TLB_ENTRY_VALID_BIT(tlb_value)          ((int)(tlb_value >> 0) & 1)

#else

/* The upper 19 bits of the virtual page of the TLB entry (19 bits) */
#define TLB_ENTRY_VPN(tlb_value)                ((int)(tlb_value >> 34) & 0x7ffff)

/* The ASID of the TLB entry (10 bits) */
#define TLB_ENTRY_ASID(tlb_value)               ((int)(tlb_value >> 24) & 0x3ff)

/* The physical page page number of the TLB entry (20 bits) */
#define TLB_ENTRY_PPN(tlb_value)                ((int)(tlb_value >> 5) & 0x7ffff)

/* The read permission bit for the TLB entry (1 bit)*/
#define TLB_ENTRY_READ_BIT(tlb_value)           ((int)(tlb_value >> 4) & 1)

/* The write permission bit for the TLB entry (1 bit) */
#define TLB_ENTRY_WRITE_BIT(tlb_value)          ((int)(tlb_value >> 3) & 1)

/* The execute permission bit for the TLB entry (1 bit) */
#define TLB_ENTRY_EXECUTE_BIT(tlb_value)        ((int)(tlb_value >> 2) & 1)

/* The supervisor permission bit for the TLB entry (1 bit) */
/* 0 = supervisor mode, 1 = user mode - this is the way the hardware works! */
#define TLB_ENTRY_SUPERVISOR_BIT(tlb_value)     ((int)(tlb_value >> 1) & 1)

/* The valid bit for the TLB entry (1 bit) */
#define TLB_ENTRY_VALID_BIT(tlb_value)          ((int)(tlb_value >> 0) & 1)

#endif

/*************************************
* Start TLB access macros
*************************************/

/* FIXME -- Move to header. */
/*************************************
* Start other MMU macros
*************************************/

/* Number of hardware TLB entries */
#define TLB_ENTRIES_NUM 64

/* MMU page size - 1 = 8kbytes, 3 = 16kbytes */
#define PAGE_MASK			(ocp_mmu[0] & 3)
#ifdef USE_NONCACHEABLE_BIT
#define RTAG_MASK			((ocp_mmu[4 >> 2] & ((1 << 7) - 1)) >> 1)
#else
#define RTAG_MASK			(ocp_mmu[4 >> 2] & ((1 << 7) - 1))
#endif

/*************************************
* End other MMU macros
*************************************/

extern inline uint32_t byteswap (uint32_t val);

extern uint32_t ocp_mmu[];
