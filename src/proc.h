/*
Copyright 1995-2023 Eric Smith <spacewar@gmail.com>
SPDX-License-Identifier: GPL-3.0-only

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.

Note that permission is NOT granted to redistribute and/or modify
this porogram under the terms of any other version, earlier or
later, of the GNU General Public License.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License version 3 for more details.

You should have received a copy of the GNU General Public License
version 3 along with this program (in the file "gpl-3.0.txt"); if not,
see <https://www.gnu.org/licenses/>.
*/


#define MAX_RAM 1024  // $$$ ugly hack, needs to go!
#define MAX_PF   256  // $$$ ugly hack, needs to go!


#define MAX_SWITCH 4           // maximum number of slide switches
#define MAX_SWITCH_POSITION 3  // max number of positions per switch

// common events:
enum
{
  event_reset,
  event_clear_memory,
  event_power_down,
  event_power_up,
  event_sleep,
  event_wake,
  event_cycle,       // occurs during every simulation cycle
  event_save_starting,
  event_save_completed,
  event_restore_starting,
  event_restore_completed,
  event_remove_chip,

  event_key,        // arg1 is keycode (user), arg2 is new value (bool)
  event_set_flag,   // arg1 selects flag, arg2 is new value (bool)
  event_pulse_flag, // arg1 selects flag

  first_arch_event = 0x100,   // CPU architecture specific events

  first_chip_event = 0x200,   // chip specific events

  // Printer events are applicable to several chips, so we'll define
  // a base for them.
  first_printer_event = 0x0300
};

// Architecture, chip and printer headers add further ids above those bases.
typedef int event_id_t;


typedef uint8_t bank_t;         // bank number
typedef uint32_t bank_mask_t;   // bank bitmask

// sim->proc->max_bank can't be more than this:
#define MAX_MAX_BANK (sizeof (bank_mask_t) * 8)


typedef uint32_t addr_t;

typedef uint16_t rom_word_t;


/* simulator state, common to all architectures (opaque): */
typedef struct sim_t sim_t;


// chip_info_t is used to get information on chips
typedef struct
{
  char        *name;
  chip_type_t type;
  bool        multiple;  // True if there might be more than one chip of this
                         // kind, in which case register #0 should contain the
                         // necessary distinguishing information (e.g.,
                         // address)
} chip_info_t;


// reg_info_t is used to get information on the available architecturally
// visible state of a simulated chip.
typedef struct
{
  char *name;
  int  element_bits;
  int  array_element_count;
  int  display_radix;
} reg_info_t;


typedef bool install_hardware_callback_fn_t (void *ref,
					     chip_type_t chip_type);
					     


// callback function that will be used for display updates
typedef void display_update_callback_fn_t (void *ref,
					   int digit_count,
					   segment_bitmap_t *segments);


typedef void debug_trace_callback_fn_t (void *ref,
					char *msg);


/*
 * Create the sim thread, initially in idle state
 */
sim_t *sim_init  (char *ncd_fn,
		  display_update_callback_fn_t *display_update_callback,
		  void *display_update_callback_ref);

void sim_init_debug_trace_callback (sim_t *sim,
				    debug_trace_callback_fn_t *debug_trace_callback,
				    void *debug_trace_callback_ref);


calcdef_t *sim_get_calcdef (sim_t *sim);

const char *sim_get_ncd_fn (sim_t *sim);


//bool sim_read_object_file (sim_t *sim,
//			   char *fn);

bool sim_read_listing_file (struct sim_t *sim,
			    char *fn);


// Plugin modules:

typedef struct plugin_module_t plugin_module_t;

plugin_module_t *plugin_module_get_by_port (sim_t *sim,
					    int port);

int plugin_module_get_port (plugin_module_t *module);

char *plugin_module_get_path (plugin_module_t *module);

#ifdef NP_NATIVE
typedef struct {
  unsigned origin, bank, offset;
  char name[64];
} sim_private_label;
const sim_private_label *plugin_module_labels(plugin_module_t *module, unsigned *count);
const char *plugin_module_get_digest(plugin_module_t *module);
#endif

char *plugin_module_get_name (plugin_module_t *module);

plugin_module_t *sim_install_module (sim_t *sim,
				     char *fn,
				     int port,
				     bool mem_only);

bool sim_remove_module (sim_t *sim,
			plugin_module_t *module);


/*
 * The following functions all send messages from the GUI thread to
 * the simulator thread, and wait for a reply.
 */

// If data is passed, chip becomes responsible for freeing it, or returning
// it to the GUI via an asynchronous notification.
void sim_event        (sim_t      *sim,
		       chip_t     *chip,  // NULL for all chips
		       event_id_t event,
		       int        arg1,
		       int        arg2,
		       void       *data);

void sim_quit         (sim_t *sim);  // kill the sim thread

void sim_reset        (sim_t *sim);  // resets simulated processor
void sim_clear_memory (sim_t *sim);  // clears all writeable memory
void sim_single_cycle (sim_t *sim);  // executes one "cycle"
void sim_single_inst  (sim_t *sim);  // executes one instruction
void sim_start        (sim_t *sim);  // starts executing instructions (set run flag)
void sim_stop         (sim_t *sim);  // stops executing instructions (clear run flag)

bool sim_running      (sim_t *sim);  // is the simulation running? (get run flag)


// The simulation pause flag is used to stop the simulator for state I/O.  It
// overrides (but does not alter) the run flag.
void sim_set_io_pause_flag (sim_t *sim, bool pause_flag);
bool sim_get_io_pause_flag (sim_t *sim);


uint64_t sim_get_cycle_count (sim_t *siim);

void sim_set_cycle_count (sim_t *sim,
			  uint64_t count);

// Bank switching routines
// $$$ should be replaced by new memory API
int sim_create_bank_group (sim_t *sim);

bool sim_set_bank_group (sim_t   *sim,
			 int     bank_group,
			 addr_t  addr);

// ROM access routines
// $$$ should be replaced by new memory API
int sim_get_max_rom_bank  (sim_t *sim);
int sim_get_rom_page_size (sim_t *sim);
int sim_get_max_rom_addr  (sim_t *sim);
bool sim_create_page      (sim_t           *sim,
			   bank_t          bank,
			   uint8_t         page,
			   bool            ram,
			   plugin_module_t *module);
bool sim_destroy_page     (sim_t           *sim,
			   bank_t          bank,
			   uint8_t         page);
bool sim_get_page_info    (sim_t           *sim,
			   bank_t          bank,
			   uint8_t         page,
			   plugin_module_t **module,
			   bool            *ram,
			   bool            *write_enable);

bool sim_read_rom  (sim_t      *sim,
		    bank_t     bank,
		    addr_t     addr,
		    rom_word_t *val);

bool sim_write_rom (sim_t      *sim,
		    bank_t     bank,
		    addr_t     addr,
		    rom_word_t *val);

bool sim_set_rom_write_enable (sim_t   *sim,
			       bank_t  bank,
			       addr_t  addr,
			       bool    write_enable);
				

// RAM access routines
// $$$ should be replaced by new memory API
addr_t sim_get_max_ram_addr (sim_t *sim);

bool sim_create_ram (sim_t *sim,
		     addr_t addr,
		     addr_t size);

bool sim_read_ram (sim_t *sim,
		   addr_t addr,
		   uint64_t *val);

bool sim_write_ram (sim_t *sim,
		    addr_t addr,
		    uint64_t *val);

// Snapshot I/O also preserves the backing words of legacy Classic RAM holes.
bool sim_read_snapshot_ram (sim_t *sim, addr_t addr, uint64_t *val);
bool sim_write_snapshot_ram (sim_t *sim, addr_t addr, uint64_t *val);


// Pass in NULL for module to get first module.
// Returns NULL if there are no more modules.
plugin_module_t *sim_get_next_module (sim_t *sim, plugin_module_t *module);


// Chip access routines

// Callback function used when chip sends asynchronous commands and/or data
// to GUI.  If data != NULL, callback should free it.
typedef void chip_callback_fn_t (sim_t  *sim,
				 chip_t *chip,
				 void   *ref,
				 void   *data);


chip_t *sim_add_chip (sim_t              *sim,
		      plugin_module_t    *module,
		      chip_type_t        type,
		      int32_t            index,
		      int32_t            flags,
		      chip_callback_fn_t *callback_fn,
		      void               *callback_ref);

bool sim_remove_chip (sim_t  *sim,
		      chip_t *chip);


// Pass in NULL for chip to get first chip.
// Returns NULL if there are no more chips.
chip_t *sim_get_next_chip (sim_t *sim, chip_t *chip);


// Returns NULL if it can't find a chip with the specified name
// (and address for chips that support multiple instances).
chip_t *sim_find_chip (sim_t *sim,
		       const char *name,
		       uint64_t addr);


// Returns NULL if specified chip_num doesn't exist.
const chip_info_t *sim_get_chip_info (sim_t *sim,
				      chip_t *chip);



// Returns n where valid register numbers are in the range 0 .. n-1.
int sim_get_reg_count (sim_t *sim, chip_t *chip);


// Returns register number, or -1 if not found.
int sim_find_register (sim_t *sim,
		       chip_t *chip,
		       const char *name);


// returns NULL if reg_num out of range
const reg_info_t *sim_get_register_info (sim_t *sim,
					 chip_t *chip,
					 int   reg_num);  // 0 and up

// returns false if reg_num or index out of range
bool sim_read_register (sim_t   *sim,
			chip_t  *chip,
			int     reg_num,
			int     index,
			uint64_t *val);

// returns false if reg_num or index out of range
bool sim_write_register (sim_t   *sim,
			 chip_t  *chip,
			 int     reg_num,
			 int     index,
			 uint64_t *val);

// press/release key, state=true for press
void sim_key (sim_t *sim,
	      int keycode,
	      bool state);

bool sim_set_switch (sim_t *sim,
		     uint8_t sw,
		     uint8_t position);

bool sim_get_switch (sim_t *sim,
		     uint8_t sw,
		     uint8_t *position);

void sim_get_display_update (sim_t *sim);

#if 1 || defined(HAS_DEBUGGER)

#define SIM_DEBUG_TRACE     0
#define SIM_DEBUG_RAM_TRACE 1
#define SIM_DEBUG_KEY_TRACE 2

void sim_set_debug_flag (sim_t *sim, int debug_flag, bool val);

bool sim_get_debug_flag (sim_t *sim, int debug_flag);

/*
 * Breakpoints: a bounded, ordered list of entries kept in the simulator
 * (see SIM_BP_MAX).  bank SIM_BP_ANY_BANK (-1) is a wildcard matching
 * whichever bank is effective at the address; 0..3 select an actual
 * bank.  The bank that is currently mapped at a page comes from
 * sim_effective_rom_bank() (Nut active_bank register, Woodstock ACT bank
 * selection, 0 elsewhere).  A master enable gates
 * matching; it defaults to on so the historical set-and-go behavior of
 * sim_set_breakpoint() is unchanged.
 */
#define SIM_BP_MAX      100
#define SIM_BP_ANY_BANK (-1)

typedef struct
{
  addr_t address;
  int bank;      // SIM_BP_ANY_BANK or 0..3
  bool enabled;
} sim_breakpoint_t;

/* Historical API: any-bank breakpoint at a 16-bit ROM address. */
void sim_set_breakpoint (sim_t  *sim,
			 addr_t address);

/* Clears every entry (all banks) at the address. */
void sim_clear_breakpoint (sim_t  *sim,
			   addr_t address);

/* Bank-aware management; several entries may share one address. */
void sim_set_breakpoint_bank   (sim_t *sim, addr_t address, int bank);
/* Removes exactly one entry: the wildcard entry for SIM_BP_ANY_BANK,
 * otherwise the (address,bank) entry. */
void sim_clear_breakpoint_bank (sim_t *sim, addr_t address, int bank);
int  sim_breakpoint_count      (sim_t *sim);
bool sim_breakpoint_get        (sim_t *sim, int index, addr_t *address,
				int *bank, bool *enabled);
void sim_breakpoint_set_enabled (sim_t *sim, int index, bool enabled);

/* Master enable (debugger "enable breakpoints" switch). */
bool sim_breakpoints_enabled (sim_t *sim);
void sim_breakpoints_enable  (sim_t *sim, bool enabled);

/* The bank currently mapped at the address's ROM page. */
bank_t sim_effective_rom_bank (sim_t *sim, addr_t address);
/* The program counter the debugger shows (the CPU's "pc" register, or its
   own hook); false when there is none. */
bool sim_current_pc (sim_t *sim, addr_t *pc);

/* True when the simulator's current PC (at a normal instruction
 * boundary) equals an enabled breakpoint whose bank matches the
 * effective bank at that address.  Used by sim_advance() and by
 * multi-step stop decisions. */
bool sim_breakpoint_matches_current (sim_t *sim);
/* Resume one stopped fetch before checking its breakpoint again. */
void sim_debug_resume (sim_t *sim);
/* Temporary execution goal independent of persistent entries and their master
 * switch. Any stop or reset cancels it. */
void sim_run_to (sim_t *sim, bank_t bank, addr_t address);
void sim_cancel_run_to (sim_t *sim);
void sim_cancel_machine_run_to (sim_t *sim);
uint64_t sim_debug_stop_count (sim_t *sim);

/*
 * Optional per-instruction observer, invoked by the architecture
 * execute_cycle() implementations at instruction boundaries; receives
 * the simulator and the registered reference.  Used by the native
 * trace module; NULL disables it.  The hook must not call back into
 * the simulator in ways that advance execution.
 */
void sim_set_instruction_hook (sim_t *sim,
			       void (*hook) (sim_t *, void *),
			       void *ref);

#endif // HAS_DEBUGGER


/*
 * The following functions all send messages from the simulator thread to the
 * GUI thread, but do not wait for a reply..
 */

void sim_send_display_update_to_gui (sim_t *sim);

void sim_send_chip_msg_to_gui (sim_t  *sim,
			       chip_t *chip,
			       void   *data);

void sim_set_debug_trace_msg_to_gui (sim_t *sim,
				     char *msg);


// instruction flow type returned by disassembler:

typedef enum
{
  flow_no_branch,
  flow_cond_branch,
  flow_uncond_branch,
  flow_uncond_branch_keycode,
  flow_uncond_branch_computed,
  flow_subroutine_call,  // conditional or unconditional
  flow_cond_subroutine_return,
  flow_subroutine_return,
  flow_bank_switch,
  flow_select_rom,  // used internally to disassembler
  flow_delayed_rom,  // used internally to disassembler
  MAX_FLOW_TYPE
} flow_type_t;

typedef struct
{
  bool has_target;
  bool ends_flow;
} flow_type_info_t;

extern flow_type_info_t flow_type_info [MAX_FLOW_TYPE];

typedef enum
{
  inst_normal,
  inst_woodstock_then_goto,
  inst_woodstock_selftest,
  inst_nut_long_branch,
  inst_nut_cxisa,
  inst_nut_ldi,
  inst_nut_selpf         // "smart" peripheral selected (NPIC, PIL)
} inst_state_t;


#define DIS_FLAG_LISTING (1 << 0)
#define DIS_FLAG_LABEL   (1 << 1)

bool sim_disassemble (sim_t        *sim,
		      uint32_t     flags,
		      // input and output:
		      bank_t       *bank,
		      addr_t       *addr,
		      inst_state_t *inst_state,
		      bool         *carry_known_clear,
		      addr_t       *delayed_select_mask,
		      addr_t       *delayed_select_addr,
		      // output:
		      flow_type_t  *flow_type,
		      bank_t       *target_bank,
		      addr_t       *target_addr,
		      char         *buf,
		      int          len);

bool sim_disassemble_runtime (sim_t        *sim,
			      uint32_t     flags,
			      bank_t       bank,
			      addr_t       addr,
			      inst_state_t inst_state,
			      bool         carry,
			      addr_t       delayed_select_mask,
			      addr_t       delayed_select_addr,
			      char         *buf,
			      int          len);

#ifdef NP_NATIVE
/* Whether something other than running the firmware has changed this calculator since the note was last
   cleared: a key pressed, a switch moved, a module, a register or memory written, a reset. */
bool sim_changed(const sim_t *sim);
void sim_set_changed(sim_t *sim, bool changed);
/* The last keys pressed, the oldest first, 32 at most; none after a reset or a restored state. */
int sim_keys_pressed(const sim_t *sim, const int **keys);
/* Single-owner native hosts advance the core explicitly; no GLib thread. */
void sim_advance(sim_t *sim, unsigned cycles);
bool sim_has_pse(sim_t *sim);
bool sim_in_pse(sim_t *sim);
/* True when the firmware is doing something that is
   always paced at 1x: a program PAUSE, or on the HP-41 a catalog that is
   showing its entries, BEEP or TONE. sim_has_realtime says whether the
   model has any such marker. */
bool sim_has_realtime(sim_t *sim);
bool sim_in_realtime(sim_t *sim);

/* Cricket (HP-01): pin the watch to a deterministic virtual clock
 * starting at the given seconds; time then advances only as
 * instructions execute.  Negative seconds restore the host clock.
 * Implemented in proc_cricket.c; harmless no-op elsewhere. */
void cricket_set_frozen_clock (sim_t *sim, double seconds);
/* Original MOD file page index retained on a loaded Nut page; -1 if absent. */
int sim_get_rom_page_origin(sim_t *sim, bank_t bank, uint8_t page);
bool sim_set_rom_page_origin(sim_t *sim, bank_t bank, uint8_t page, unsigned index);
/* The page a MOD page fixed at 04-07 takes in sim: its own, or the one its
   module is documented with for a calculator that already uses that page
   (Forth-41's second page, 05, goes to 07 on the HP-41CX; proc.c). title is
   the MOD header's Title (50 bytes). */
unsigned sim_fixed_page_target(sim_t *, const char *title, unsigned page);
#endif

// Set on the simulation owner thread before advancing execution.
void sim_set_chip_callback(chip_t *chip, chip_callback_fn_t *callback, void *ref);

#ifdef NP_NATIVE
/* Exact source-page access includes RAMBOX pages hidden under later modules. */
bool sim_module_page_info(sim_t *, plugin_module_t *, unsigned, unsigned *, unsigned *, bool *, bool *);
bool sim_module_page_read(sim_t *, plugin_module_t *, unsigned, unsigned, rom_word_t *);
bool sim_module_page_write(sim_t *, plugin_module_t *, unsigned, unsigned, rom_word_t *);
bool sim_module_page_write_enable(sim_t *, plugin_module_t *, unsigned, bool);
unsigned plugin_module_get_hardware(plugin_module_t *);
unsigned plugin_module_get_ram_blocks(plugin_module_t *);
#define SIM_HP41_RAM_BLOCKS 7
extern const addr_t sim_hp41_ram_block_base[SIM_HP41_RAM_BLOCKS];
extern const addr_t sim_hp41_ram_block_size[SIM_HP41_RAM_BLOCKS];
/* Blocks present in sim now. */
unsigned sim_hp41_ram_present(sim_t *);
/* Blocks a module with these MOD header counts and PartNumber takes in port
   (1-4, or -1), or 0 when it has no RAM or a block it needs is taken (see
   proc.c). */
unsigned sim_hp41_ram_blocks(unsigned mem, unsigned xmem, const char *part, int port, unsigned present);
/* The same under V41 R9O's and Nonpareil 0.15's count-based allocation. */
unsigned sim_hp41_ram_blocks_by_count(unsigned mem, unsigned xmem, unsigned present);
unsigned plugin_module_get_rambox_bank(plugin_module_t *);
bool plugin_module_set_rambox_bank(plugin_module_t *, unsigned);
void sim_rambox_reconfigure(sim_t *);
enum { SIM_WAND_MAX = 16 };
void sim_wand_reconfigure(sim_t *);
bool sim_wand_present(sim_t *);
bool sim_wand_scan(sim_t *, const uint8_t *bytes, size_t count);
void sim_remove_module_pages(sim_t *, plugin_module_t *);
bool sim_page_is_rambox(sim_t *, unsigned, unsigned);
void sim_set_page_bank_group(sim_t *, unsigned, unsigned, int);
#endif
