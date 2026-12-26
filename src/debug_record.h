/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Native single-threaded simulator. Include after proc.h. */
#ifndef NP_DEBUG_RECORD_H
#define NP_DEBUG_RECORD_H
enum { SIM_HISTORY_SIZE = 256, SIM_PROFILE_SLOTS = 65536 };
typedef enum { SIM_FLOW_NONE, SIM_FLOW_CALL, SIM_FLOW_RETURN, SIM_FLOW_STACK_EDIT } sim_flow;
enum { SIM_TIMER_INTERVAL=1, SIM_TIMER_ALARM=2, SIM_WATCH_ALARM=4, SIM_WATCH_WAKE=8 };
typedef struct {
  uint64_t cycle, rom_version;
  addr_t address;
  bank_t bank;
  rom_word_t words[2];
  unsigned cycles;
  const char *marker;
  sim_flow flow;
  addr_t destination;
  bank_t destination_bank;
} sim_history_entry;

typedef struct {
  addr_t address;
  bank_t bank;
  int port;
  uint64_t instructions, cycles;
} sim_profile_entry;

typedef struct { unsigned program, number; } sim_program_position;
typedef enum { SIM_PROGRAM_RUN, SIM_PROGRAM_INTO, SIM_PROGRAM_OVER,
               SIM_PROGRAM_OUT, SIM_PROGRAM_CURSOR } sim_program_command;
typedef struct {
  sim_history_entry history[SIM_HISTORY_SIZE], pending;
  unsigned next, count;
  sim_history_entry transfers[SIM_HISTORY_SIZE];
  unsigned transfer_next, transfer_count;
  unsigned event_mask, event_hits;
  bool event_pending;
  struct { unsigned program, number; bool enabled; } steps[SIM_BP_MAX];
  unsigned step_count;
  bool program_view, program_disabled, program_stopped, program_executing, skip_first_step;
  sim_program_position current_step, target_step, idle_pointer;
  sim_program_command program_command;
  bool follow_idle_pointer;
  bool step_prefix, single_dispatch, resume_sst;
  unsigned initial_depth;
  uint64_t fetch_cycle, command_cycle;
  /* While running these are baselines. At a stop they hold the duration. */
  bool program_timing;
  uint64_t program_us, program_cycles;
  const struct step_firmware *step_firmware;
  bool stepping_return;
  unsigned nested_calls;
  /* With a stack in memory (processor debug_stack_depth): the depth the
     step started from; a return below it ends the step. */
  bool frame_by_depth;
  uint32_t frame_depth;
  addr_t continuation;
  bank_t continuation_bank;
  const char *stop_reason;
  bool recording, profiling, profile_pending;
  sim_profile_entry *profile;
  int pending_port;
  char modules[5][64];
  uint64_t sleep_ticks, rom_version;
  unsigned profile_count;
  const char *profile_stop;
} sim_debug_record;

sim_debug_record *sim_record_open(sim_t *sim);
void sim_program_time_start(sim_t *sim);
void sim_program_time_stop(sim_t *sim);
void sim_program_time_read(sim_t *sim, uint64_t *us, uint64_t *cycles);
void sim_record_close(sim_t *sim);
bool sim_profile_start(sim_t *sim);
void sim_record_mark(sim_t *sim, const char *reason);
void sim_record_rom_changed(sim_t *sim, const char *reason);
void sim_record_fetch(sim_t *sim, bool first, bank_t bank, addr_t pc, rom_word_t word);
void sim_record_retire(sim_t *sim, addr_t destination);
bool sim_debug_set_pc(sim_t *sim, bank_t bank, addr_t pc);
bool sim_debug_live_target(sim_t *sim, addr_t *target);
void sim_debug_until_return(sim_t *sim, bank_t bank, addr_t continuation);
void sim_debug_event(sim_t *sim, unsigned event);
/* Stop a run for a reason the processor found (a write watch); the reason
   must outlive the stop. */
void sim_debug_stop(sim_t *sim, const char *reason);
unsigned sim_debug_user_step_limit(sim_t *sim);
sim_debug_record *sim_record_current(sim_t *sim);
bool sim_debug_user_step_set(sim_t *sim, unsigned number, bool add);
sim_debug_record *sim_program_open(sim_t *sim);
void sim_program_remove_module(sim_t *sim,plugin_module_t *module);
int sim_program_breakpoint(sim_t *sim, sim_program_position at);
bool sim_program_cycle(sim_t *sim, sim_program_position at);
uint64_t sim_program_storage_version(sim_t *sim);
sim_program_position sim_program_position_now(sim_t *sim);
sim_program_position sim_program_display_position(sim_t *sim);
bool sim_program_at_step(sim_t *sim);
bool sim_program_has_return(sim_t *sim);
bool sim_program_arm(sim_t *sim, sim_program_command command, sim_program_position target);
bool sim_program_observe(sim_t *sim, addr_t pc);
unsigned sim_debug_user_step_hit(sim_t *sim, addr_t pc);
#endif
