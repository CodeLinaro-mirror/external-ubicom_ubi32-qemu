int archrefcompare_get_next_instruction(int *thread, uint32_t *pc);
int archrefcompare_verify_changes(void);
void archrefcompare_init(int debug);
void ubicom32_archrefcompare_init(int debug);

extern int archrefcompare;
extern int archrefcompare_debug;
extern int archrefcompare_pc_miscompare_check_flag;

#ifdef IN_ARCHREFCOMPARE

typedef struct {
	uint32_t value, mask;
} DATA_VALUE;

/*
** The typical state change types are:
**
** backdoor memory update:       action = MODIFY, change_type = MEMORY_TYPE
** TLB update:                   action = MODIFY, change_type = ITLB_TYPE/DTLB_TYPE
** controlled register update:   action = MODIFY, change_type = REGISTER_TYPE
** memory/register verification: action = VERIFY, change_type = REGISTER_TYPE/MEMORY_TYPE
*/

typedef enum {

	MODIFY,
	VERIFY

} ACTION;

typedef enum {

	REGISTER_TYPE,
	MEMORY_TYPE,
	DTLB_TYPE,
	ITLB_TYPE,
	NC_READ_TYPE,
	NC_CLEAR_TYPE

} CHANGE_TYPE;

typedef enum {

	PROCESS_TLB,
	PROCESS_ALL

} PROCESS_TYPE;

typedef struct STATE_CHANGE_TAG {

	struct STATE_CHANGE_TAG *prev, *next;

	uint64_t cycle;				/* This value is the cycle on which this action should take effect.
						   If an instruction executions on cycle N, all actions for cycle N will be executed
						   before the instruction is executed. */

	ACTION action;				/* The action to perform on aforementioned cycle, either MODIFY or VERIFY. */

	CHANGE_TYPE type;			/* The operand type of the action, either REGISTER_TYPE, MEMORY_TYPE, DTLB_TYPE or ITLB_TYPE. */

	int thread;
	uint32_t index, index2, value, mask;
	uint64_t value64;			/* This value64 is only used for TLB updates which require a 64-bit value. */

} STATE_CHANGE;


void TLB_write(uint32_t index, uint64_t value, int insn_flag);
void snoop_MMU_read(uint32_t paddr);
void archrefcompare_abort(void) __attribute__ ((__noreturn__));
void NC_Read_Store(int thread_num, uint32_t vaddr, uint32_t paddr);
void Data_Value_Convert(char *string, DATA_VALUE *data);
void EOT_DRAM_Check(void);
void EOT_OCM_Check(void);
static int get_register_value(CPUUBICOM32State *state, int register_num);
static int set_register_value(CPUUBICOM32State *state, int register_num, uint32_t value);
static int check_register_value(CPUUBICOM32State *state, int register_num, uint32_t value, uint32_t mask);
static INSN_FORMAT insn_identify_format(uint32_t opcode);
static int is_verifiable_register(int register_num);
static int is_verifiable_source_register(int register_num);
static int is_verifiable_address(uint32_t paddr, int write_flag);
static char *get_register_name(int register_num);
static int identify_register_number(char *register_name, UBICOM32_REGISTER *register_num);
static int hex_to_int(char *buffer, uint32_t *value);
static int hex_to_int_plus_mask(char *buffer, uint32_t *value, uint32_t *mask);
int identify_thread_and_register(char *reg_name, unsigned int *thread_num, UBICOM32_REGISTER *register_num);
int NC_Read_Check(int thread_num, uint32_t vaddr, uint32_t *paddr, uint32_t *value);
void NC_Read_Clear(int thread_num, int asid, uint32_t vaddr);
void NC_Read_Restore_Value(int thread_num);
void NC_Read_Rollback_Value(int thread_num);
void NC_Read_Generate_Rollback_And_Restore(int thread_num, uint64_t cycle, int write_flag, uint32_t source1_vaddr, uint32_t dest_vaddr, int size);
void NC_Read_Handler(int thread_num, uint32_t opcode, uint64_t cycle);
static void state_change_init_change_list(void);
static STATE_CHANGE *state_change_add_change(uint64_t cycle, ACTION action, CHANGE_TYPE type, int thread, int index, uint32_t value, uint64_t mask);
static STATE_CHANGE *state_change_add_change_index2(uint64_t cycle, ACTION action, CHANGE_TYPE type, int thread, int index, int index2, uint32_t value, uint64_t mask);
static STATE_CHANGE *state_change_add_change64(uint64_t cycle, ACTION action, CHANGE_TYPE type, int thread, int index, uint64_t value64, uint64_t mask64);
void state_change_remove_and_free(STATE_CHANGE *state_change);
static void state_change_process_changes(uint64_t cycle, PROCESS_TYPE process_type);
static int state_change_find_pc(uint64_t *cycle, int *thread_num, uint32_t *pc_value);
static int state_change_verify(STATE_CHANGE *state_change);
static void state_change_modify(STATE_CHANGE *state_change);
static int state_change_verify_changes(uint64_t cycle);
static void state_change_apply_changes(uint64_t cycle);
static void state_change_dump(void);
static int parse_trace_file_line(char *line_buf, uint64_t *cycle);
static int is_next_line_sequence_point(void);
void process_undefined_registers(int opcode, uint64_t cycle);
void archrefcompare_open_file(const char *filename);
CPUArchState *archrefcompare_step (void);

#endif
